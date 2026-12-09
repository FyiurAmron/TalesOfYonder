#!/usr/bin/env python3
"""Paired SAFE HAVEN + camp-food gate: native B1-C (build/c/yt2game)
vs B2 (yt2p-play), same doctored saves, same keys.

SAFE HAVEN (spell 32, cast live from the explore cast panel: C opens,
selection preset by last_spell, SPACE executes) runs fn_0E7B2 with
v_505E bit 2 set (loc_1CD3D): no eligibility check, no campfire paint,
FadeOut first, one +0x1E0 clock jump, then either the interrupted
receipt (formal bit 5064:1000 set: "8 HOURS PASS" / "YOUR REST IS" /
"INTERRUPTED", no heal) or the food heal ("8 HOURS PASS" /
"N FOOD EATEN").  Panel lines/digits/fade order are compared at the
fade-down -> panel -> fade-up checkpoints.

Camp food (R rest, fn_0CE82 + fn_179C4) is searched pool first, then
per assigned member in order: pack cells with container descent
interleaved (depth<=3), then the equipment[1] bag only.  Consume:
stackable rows decrement (no weight), other rows clear the whole
cell and subtract the def weight once (pack: the owner's carried
weight; container: also every ancestor store's header word).  All
shipped foods (ids 0x36..0x40) are non-stackable, so a stack feeds
once and clears whole.

Scenarios:
  safe          explore SAFE HAVEN, date rollover, pool food then
                pack food eaten (2), percent-50 heal, ore/MP costs.
  safe-transfer transfer bit 2 set: SAFE still runs (bit-2 path skips
                the camp eligibility check that denies R rest).
  safe-formal   SAFE HAVEN attempted in formal combat vs the WORKER
                ANT at (165,38): both sides must agree on the branch
                (fade+interrupted receipt, or dim-spell buzz) and on
                the following presents; on-disk snapshot unchanged.
  camp-pack     R rest, pool empty: loose pack foods in three
                members eaten whole-stack, carried weights drop.
  camp-bag      fit=1: bag at pack[0] (food 57x2) beats loose pack
                food in the next cell; store header + carried drop.
  camp-depth    fit=1: depth-3 food (55) eaten depth-first ahead of
                a depth-1 loose cell; all ancestor headers drop.
  camp-depth4   fit=1: food only at depth 4 is never reached
                (eaten=0, headers/carried unchanged).
  camp-equip    fit=1: equipment[1] bag food (55) eaten; the
                equipment[0] bag (54) is not searched by fn_0CE82.
  camp-interrupt R rest one cell east of the WORKER ANT spawn with
                pack food present: hourly monster turn interrupts,
                interrupted panel, formal tail, no food eaten.

Comparison: fade-down/panel/fade-up present checkpoints (campfire
run for camp, its absence for SAFE), side-panel text rect, final
palette entries 0-207, and the menu-saved SAVGAME2 fields (scene
within idle drift, date, ore/nuore, pool/pack/equipment cells,
store headers+cells, per-member status/HP/MP/carried weight).
Viewport pixels outside the panel are reported, not asserted.

    python3 engine/port/tests/safehaven_compare.py [--b1 BIN]
        [--b2 BIN] [--work DIR] [--only NAME] [--b1-only|--b2-only]
        [--dump]

Work defaults to a fresh unique subdir of build/runs/port-safehaven;
nothing is ever deleted.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200
FAILURES = []
SCENE_TOL = 80
STORE_OFFSET = 0x4BC8
STORE_SIZE = 0x22
SLOT = lambda r: 0x1F4 + (r - 1) * 0x1F4  # roster slot 1..9 base
CUR, MAX = 0x3C, 0x7C
HP, MP, STR = 0x16, 0x18, 0x00
ASSIGNED = (1, 6, 7, 8)
ZERO6 = [(0, 0)] * 6
ZERO8 = [(0, 0)] * 8


def cells(spec):
    out = [(0, 0)] * 8
    for i, c in spec.items():
        out[i] = c
    return out


def member(**kw):
    base = dict(status=None, hp=10, mp=7, maxhp=100, maxmp=50, weight=1000)
    base.update(kw)
    return base


# Unfit members carry status bit 0x1000 (in the 1C40 fit mask) ORed
# over the fixture word at stage time: B1's load re-derives the
# per-member bits (r7 0x20, r8 0x04), so expects are 0x1000/0x1020/
# 0x1004 for r6/r7/r8 respectively.
SCENARIOS = {
    "safe": dict(
        kind="safe", transfer=0,
        scene=0x500, day=30, month=12, year=5,
        pool=[(54, 3)] + [(0, 0)] * 5,
        members={
            1: member(hp=1, mp=70, maxmp=80, weight=1000),
            6: member(weight=1010, pack={0: (57, 2)}),
            7: member(weight=1020),
            8: member(mp=20, weight=1030)},
        expect=dict(scene=0x140, day=1, month=13, year=6,
                    ore=(0, 0, 0, 0x77), nuore=(0, 0, 0, 0x50),
                    pool=ZERO6,
                    members={
                        1: dict(hp=51, mp=75, status=0, weight=1000,
                                pack=ZERO8),
                        6: dict(hp=60, mp=32, status=0, weight=1000,
                                pack=ZERO8),
                        7: dict(hp=60, mp=32, status=0x20, weight=1020,
                                pack=ZERO8),
                        8: dict(hp=60, mp=45, status=0x4, weight=1030,
                                pack=ZERO8)},
                    stores={0: (0, ZERO8)})),
    "safe-transfer": dict(
        kind="safe", transfer=2,
        scene=0x500, day=30, month=12, year=5,
        pool=[(54, 3)] + [(0, 0)] * 5,
        members={
            1: member(hp=1, mp=70, maxmp=80, weight=1000),
            6: member(weight=1010, pack={0: (57, 2)}),
            7: member(weight=1020),
            8: member(mp=20, weight=1030)},
        expect="same-as-safe"),
    "safe-formal": dict(
        kind="safe-formal", x=166, y=38,
        scene=0x384, day=4, month=11, year=546, transfer=0,
        pool=[(54, 1)] * 4 + [(0, 0)] * 2,
        members={
            1: member(mp=70, maxmp=80, weight=1000),
            6: member(weight=1010), 7: member(weight=1020),
            8: member(weight=1030)},
        expect=None),
    "camp-pack": dict(
        kind="camp", scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(hp=1, mp=0, weight=1000),
            6: member(weight=1010, pack={0: (54, 3)}),
            7: member(weight=1020, pack={2: (57, 1)}),
            8: member(weight=1030, pack={1: (55, 5)})},
        expect=dict(scene=0x384, day=4, month=11, year=546,
                    ore=(0, 0, 0, 0), nuore=(0, 0, 0, 0), pool=ZERO6,
                    members={
                        1: dict(hp=76, mp=38, status=0, weight=1000,
                                pack=ZERO8),
                        6: dict(hp=85, mp=45, status=0, weight=1001,
                                pack=ZERO8),
                        7: dict(hp=85, mp=45, status=0x20, weight=1010,
                                pack=ZERO8),
                        8: dict(hp=85, mp=45, status=0x4, weight=1023,
                                pack=ZERO8)},
                    stores={0: (0, ZERO8)})),
    "camp-bag": dict(
        kind="camp", scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(hp=1, mp=0, weight=2000,
                      pack={0: (6, 7), 1: (58, 1)}),
            6: member(status=0x1000, weight=2010),
            7: member(status=0x1000, weight=2020),
            8: member(status=0x1000, weight=2030,
                      equip={1: (6, 8)})},
        stores={7: (500, {0: (57, 2), 1: (54, 1)}),
                8: (800, {0: (55, 1)})},
        expect=dict(scene=0x384, day=4, month=11, year=546,
                    ore=(0, 0, 0, 0), nuore=(0, 0, 0, 0), pool=ZERO6,
                    members={
                        1: dict(hp=100, mp=50, status=0, weight=1990,
                                pack=[(6, 7), (58, 1)] + [(0, 0)] * 6),
                        6: dict(hp=10, mp=7, status=0x1000, weight=2010,
                                pack=ZERO8),
                        7: dict(hp=10, mp=7, status=0x1020, weight=2020,
                                pack=ZERO8),
                        8: dict(hp=10, mp=7, status=0x1004, weight=2030,
                                pack=ZERO8)},
                    stores={0: (65516, ZERO8),
                            7: (490, [(0, 0), (54, 1)] + [(0, 0)] * 6),
                            8: (800, [(55, 1)] + [(0, 0)] * 7)})),
    "camp-depth": dict(
        kind="camp", scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(hp=1, mp=0, weight=2000, pack={0: (6, 10)}),
            6: member(status=0x1000, weight=2010),
            7: member(status=0x1000, weight=2020),
            8: member(status=0x1000, weight=2030)},
        stores={10: (1000, {0: (6, 11), 1: (54, 2)}),
                11: (1100, {0: (6, 12), 1: (57, 1)}),
                12: (1200, {0: (55, 3), 1: (58, 1)})},
        expect=dict(scene=0x384, day=4, month=11, year=546,
                    ore=(0, 0, 0, 0), nuore=(0, 0, 0, 0), pool=ZERO6,
                    members={
                        1: dict(hp=100, mp=50, status=0, weight=1993,
                                pack=[(6, 10)] + [(0, 0)] * 7),
                        6: dict(hp=10, mp=7, status=0x1000, weight=2010,
                                pack=ZERO8),
                        7: dict(hp=10, mp=7, status=0x1020, weight=2020,
                                pack=ZERO8),
                        8: dict(hp=10, mp=7, status=0x1004, weight=2030,
                                pack=ZERO8)},
                    stores={0: (0, ZERO8),
                            10: (993, [(6, 11), (54, 2)] + [(0, 0)] * 6),
                            11: (1093, [(6, 12), (57, 1)] + [(0, 0)] * 6),
                            12: (1193, [(0, 0), (58, 1)] + [(0, 0)] * 6)})),
    "camp-depth4": dict(
        kind="camp", scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(weight=2000, pack={0: (6, 20)}),
            6: member(status=0x1000, weight=2010),
            7: member(status=0x1000, weight=2020),
            8: member(status=0x1000, weight=2030)},
        stores={20: (2000, {0: (6, 21)}), 21: (2100, {0: (6, 22)}),
                22: (2200, {0: (6, 23)}), 23: (2300, {0: (55, 1)})},
        expect=dict(scene=0x384, day=4, month=11, year=546,
                    ore=(0, 0, 0, 0), nuore=(0, 0, 0, 0), pool=ZERO6,
                    members={
                        1: dict(hp=10, mp=7, status=0, weight=2000,
                                pack=[(6, 20)] + [(0, 0)] * 7),
                        6: dict(hp=10, mp=7, status=0x1000, weight=2010,
                                pack=ZERO8),
                        7: dict(hp=10, mp=7, status=0x1020, weight=2020,
                                pack=ZERO8),
                        8: dict(hp=10, mp=7, status=0x1004, weight=2030,
                                pack=ZERO8)},
                    stores={0: (0, ZERO8),
                            20: (2000, [(6, 21)] + [(0, 0)] * 7),
                            21: (2100, [(6, 22)] + [(0, 0)] * 7),
                            22: (2200, [(6, 23)] + [(0, 0)] * 7),
                            23: (2300, [(55, 1)] + [(0, 0)] * 7)})),
    "camp-equip": dict(
        kind="camp", scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(hp=1, mp=0, weight=2000,
                      equip={0: (6, 30), 1: (6, 31)}),
            6: member(status=0x1000, weight=2010),
            7: member(status=0x1000, weight=2020),
            8: member(status=0x1000, weight=2030)},
        stores={30: (3000, {0: (54, 1)}), 31: (3100, {0: (55, 2)})},
        expect=dict(scene=0x384, day=4, month=11, year=546,
                    ore=(0, 0, 0, 0), nuore=(0, 0, 0, 0), pool=ZERO6,
                    members={
                        1: dict(hp=100, mp=50, status=0, weight=1993,
                                pack=ZERO8),
                        6: dict(hp=10, mp=7, status=0x1000, weight=2010,
                                pack=ZERO8),
                        7: dict(hp=10, mp=7, status=0x1020, weight=2020,
                                pack=ZERO8),
                        8: dict(hp=10, mp=7, status=0x1004, weight=2030,
                                pack=ZERO8)},
                    stores={0: (65522, ZERO8),
                            30: (3000, [(54, 1)] + [(0, 0)] * 7),
                            31: (3093, ZERO8)})),
    "camp-interrupt": dict(
        kind="interrupt", x=166, y=38,
        scene=0x1A4, day=4, month=11, year=546, transfer=0,
        pool=ZERO6,
        members={
            1: member(hp=1, mp=0, weight=1000),
            6: member(weight=1010, pack={0: (54, 1)}),
            7: member(weight=1020),
            8: member(weight=1030)},
        expect=None),
}
SCENARIOS["safe-transfer"]["expect"] = SCENARIOS["safe"]["expect"]


def check(ok, label, detail=""):
    print(f"{'PASS' if ok else 'FAIL'} {label} -- {detail}", flush=True)
    if not ok:
        FAILURES.append(label)
    return ok


def find_root():
    cur = os.path.dirname(os.path.abspath(__file__))
    while True:
        if os.path.exists(os.path.join(cur, "_ref/orig-bin/YT2/WORLD.DAT")):
            return cur
        if os.path.dirname(cur) == cur:
            raise SystemExit("safehaven_compare: repo root not found")
        cur = os.path.dirname(cur)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def put(data, off, v):
    struct.pack_into("<H", data, off, v)


def stage(root, game, scen):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(root, "tests/data/m5-room-curgame"),
                          "rb").read())
    for i, slot in enumerate(ASSIGNED):
        put(data, 0x1EC + i * 2, slot)
    put(data, 0x1A, u16(data, 0x1A) | scen.get("transfer", 0))
    if "x" in scen:
        put(data, 0x98, scen["x"])
    if "y" in scen:
        put(data, 0x9A, scen["y"])
    put(data, 0x9C, scen["day"]); put(data, 0x9E, scen["month"])
    put(data, 0xA0, scen["year"]); put(data, 0xA2, scen["scene"])
    for i in range(6):
        put(data, 0x11A + i * 4, scen["pool"][i][0])
        put(data, 0x11A + i * 4 + 2, scen["pool"][i][1])
    if scen["kind"].startswith("safe"):
        data[0xB8:0xBC] = bytes([0, 0, 0, 0x99])   # ore 99 BCD
        data[0xBC:0xC0] = bytes([0, 0, 0, 0x50])   # nuore 50 BCD
    # zero the first 64 store records, then doctor the spec stores
    for idx in range(64):
        base = STORE_OFFSET + idx * STORE_SIZE
        data[base:base + STORE_SIZE] = bytes(STORE_SIZE)
    for idx, (hdr, spec_cells) in scen.get("stores", {}).items():
        base = STORE_OFFSET + idx * STORE_SIZE
        put(data, base, hdr)
        for i, (cid, cnt) in enumerate(cells(spec_cells)):
            put(data, base + 2 + i * 4, cid)
            put(data, base + 4 + i * 4, cnt)
    for r in ASSIGNED:
        base = SLOT(r)
        m = scen["members"][r]
        for i in range(8):   # pack
            put(data, base + 0x11A + i * 4, 0)
            put(data, base + 0x11A + i * 4 + 2, 0)
        for i in range(6):   # equipment
            put(data, base + 0x13A + i * 4, 0)
            put(data, base + 0x13A + i * 4 + 2, 0)
        for off in (0x17C, 0x1A2, 0x1C8):   # staged containers
            for j in range(19):
                put(data, base + off + j * 2, 0)
        for i in range(16):  # spellbook cleared
            put(data, base + 0xCA + i * 2, 0)
        put(data, base + 0xC8, 0)           # last spell
        if m.get("status") is not None:
            # OR with the fixture word: B1's load re-derives the
            # per-member status bits (0x20/0x04 on r7/r8), so doctor
            # on top of them instead of replacing.
            put(data, base + 0x1C, m["status"] | u16(data, base + 0x1C))
        put(data, base + CUR + HP, m["hp"]); put(data, base + CUR + MP, m["mp"])
        put(data, base + MAX + HP, m["maxhp"])
        put(data, base + MAX + MP, m["maxmp"])
        put(data, base + CUR + STR, 5); put(data, base + MAX + STR, 20)
        put(data, base + 0x118, m["weight"])   # carried weight
        for i, (cid, cnt) in m.get("pack", {}).items():
            put(data, base + 0x11A + i * 4, cid)
            put(data, base + 0x11A + i * 4 + 2, cnt)
        for i, (cid, cnt) in m.get("equip", {}).items():
            put(data, base + 0x13A + i * 4, cid)
            put(data, base + 0x13A + i * 4 + 2, cnt)
    if scen["kind"].startswith("safe"):
        base = SLOT(1)   # caster: SAFE HAVEN (32) known + preselected
        put(data, base + 0xCA + 2, 0x0001)  # word1, bit for id 32
        put(data, base + 0xC8, 32)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    return bytes(data)


def save_fields(path, store_indices):
    data = open(path, "rb").read()
    out = dict(scene=u16(data, 0xA2), day=u16(data, 0x9C),
               month=u16(data, 0x9E), year=u16(data, 0xA0),
               ore=tuple(data[0xB8:0xBC]), nuore=tuple(data[0xBC:0xC0]),
               pool=[(u16(data, 0x11A + i * 4), u16(data, 0x11A + i * 4 + 2))
                     for i in range(6)],
               members={}, stores={})
    for r in ASSIGNED:
        b = SLOT(r)
        out["members"][r] = dict(
            status=u16(data, b + 0x1C), hp=u16(data, b + CUR + HP),
            mp=u16(data, b + CUR + MP), maxhp=u16(data, b + MAX + HP),
            maxmp=u16(data, b + MAX + MP), str=u16(data, b + CUR + STR),
            maxstr=u16(data, b + MAX + STR), weight=u16(data, b + 0x118),
            pack=[(u16(data, b + 0x11A + i * 4),
                   u16(data, b + 0x11A + i * 4 + 2)) for i in range(8)],
            equip=[(u16(data, b + 0x13A + i * 4),
                    u16(data, b + 0x13A + i * 4 + 2)) for i in range(6)])
    for idx in store_indices:
        base = STORE_OFFSET + idx * STORE_SIZE
        out["stores"][idx] = (
            u16(data, base),
            [(u16(data, base + 2 + i * 4), u16(data, base + 4 + i * 4))
             for i in range(8)])
    return out


def store_indices(scen):
    return sorted(set(scen.get("stores", {})) | {0})


# --- B1 side -------------------------------------------------------------
KEYS_BASE = [(300, "0x01", "0x1B"), (600, "0x26", "0x4C"),
             (900, "0x02", "0x31"), (1200, "0x1C", "0x0D")]
KEY_C = (2600, "0x2E", "0x43")
KEY_SPACE_SAFE = (3400, "0x39", "0x20")
KEY_R = (2600, "0x13", "0x52")
KEY_LEFT = (2600, "0x4B", "0x00")
KEY_C_FORMAL = (3400, "0x2E", "0x43")
KEY_SPACE_FORMAL = (4200, "0x39", "0x20")
MENU_SAVE = [(4400, "0x20", "0x44"), (4700, "0x1F", "0x53"),
             (5000, "0x03", "0x32"), (5300, "0x2E", "0x43"),
             (5600, "0x1E", "0x41"), (5900, "0x32", "0x4D"),
             (6200, "0x19", "0x50"), (6500, "0x1C", "0x0D"),
             (6800, "0x15", "0x59")]
MENU_SAVE_CAMP = [(t - 800, s, a) for t, s, a in MENU_SAVE]
MENU_FORMAL = [(3600, "0x20", "0x44"), (3900, "0x1F", "0x53"),
               (4200, "0x01", "0x1B")]


def b1_keys(scen):
    keys = list(KEYS_BASE)
    if scen["kind"] == "safe":
        keys += [KEY_C, KEY_SPACE_SAFE] + MENU_SAVE
    elif scen["kind"] == "safe-formal":
        keys += [KEY_LEFT, KEY_C_FORMAL, KEY_SPACE_FORMAL]
    elif scen["kind"] == "interrupt":
        keys += [KEY_R] + MENU_FORMAL
    else:
        keys += [KEY_R] + MENU_SAVE_CAMP
    return keys


def run_b1(root, binary, work, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script = os.path.join(work, "script.txt")
    open(script, "w").write("".join(f"{t} key {s} {a}\n"
                                    for t, s, a in b1_keys(scen)))
    audio = os.path.join(work, "audio.log")
    ticks = "9500" if scen["kind"] == "safe-formal" else "7800"
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", audio, "--ticks", ticks,
           "--pin-dos-time", "3600"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=300, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "B1-C run", f"{scen['kind']} timeout")
        return [], [], [], game
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None, "B1-C run summary", out.strip()[-120:])
    presents = []
    for name in sorted(os.listdir(present)):
        if name.endswith(".idx"):
            stem = name[:-4]
            presents.append((open(os.path.join(present, name), "rb").read(),
                             open(os.path.join(present, stem + ".pal"),
                                  "rb").read()))
    ticks_list = []
    logp = os.path.join(work, "present.log")
    if os.path.exists(logp):
        for line in open(logp, errors="replace"):
            parts = line.split()
            if len(parts) >= 2:
                ticks_list.append(int(parts[1]))
    samples = []
    if os.path.exists(audio):
        samples = [int(p[2], 16) for p in
                   (l.split() for l in open(audio, errors="replace"))
                   if len(p) == 4 and p[0] == "P"]
    return presents, ticks_list, samples, game


# --- B2 side -------------------------------------------------------------
def run_b2(root, binary, work, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen)
    log_path = os.path.join(game, "live.log")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    print(f"B2: {binary} {game} --tick-ms 5 (scrubbed env)", flush=True)
    log = open(log_path, "w")
    proc = subprocess.Popen(["stdbuf", "-o0", "-e0", binary, game,
                             "--tick-ms", "5"],
                            stdout=log, stderr=subprocess.STDOUT, env=env,
                            cwd=root)
    seq = [0]
    stream = None
    marker = [None]
    fade_seen = [False]

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                          len(payload))
        seq[0] += 1
        body = hdr + payload
        stream.write(struct.pack("<II", 1000 + seq[0], len(body)) + body)
        stream.flush()

    def key(scan, asc):
        emit(3, bytes([0, 1, scan, asc]))

    def text():
        try:
            return open(log_path, errors="replace").read()
        except FileNotFoundError:
            return ""

    def wait(marker_txt, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker_txt in text():
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def wait_count(marker_txt, want, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if text().count(marker_txt) >= want:
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def out_size():
        p = os.path.join(game, "OUTPUT.BIN")
        return os.path.getsize(p) if os.path.exists(p) else 0

    def wait_fade_done(require_campfire, timeout=40):
        """Poll decoded OUTPUT until a fade-down run (past marker)
        is followed by a fade-up run ending lit."""
        template = campfire_template(root) if require_campfire else None
        end = time.time() + timeout
        while time.time() < end:
            if proc.poll() is not None:
                return False
            try:
                presents, _s = decode_b2(root, os.path.join(game,
                                                            "OUTPUT.BIN"))
            except Exception:
                presents = []
            runs = runs_of(presents)
            for i, r in enumerate(runs):
                if require_campfire and not has_campfire(r["fb"], template):
                    continue
                sums = [sum(p) for p in r["pals"]]
                if len(sums) >= 8 and sums[0] > 10000 and \
                        sums[-1] == 0 and r["markers"][0] > (marker[0] or 0):
                    for j in range(i + 1, min(i + 6, len(runs))):
                        if len(runs[j]["pals"]) >= 8 and \
                                sum(runs[j]["pals"][-1]) > 10000:
                            fade_seen[0] = True
                            return True
            time.sleep(0.4)
        return False

    ok = True
    try:
        ok = wait("play: intro start", 30)
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0])); emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):
            key(0x01, 0x1B); time.sleep(0.5); key(0x1E, 0x41)
            if wait("play: roster start", 3):
                break
        else:
            ok = check(False, "B2 roster open", "ESC/A loop exhausted")
        if ok:
            time.sleep(2)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
                key(scan, asc); time.sleep(1)
            for _ in range(4):
                key(0x20, 0x44); time.sleep(2)
                if text().count("play: roster start") <= \
                        text().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text(),
                       "B2 roster assigned", "expect party 6 7 8 0")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, "B2 pre-game menu", "E loop exhausted")
        if ok:
            key(0x26, 0x4C); time.sleep(2)
            key(0x02, 0x31); time.sleep(2)
            key(0x1C, 0x0D)
            ok = wait("play: ingamemenu done continue", 20) and \
                wait("play: explore start", 30)
        kind = scen["kind"]
        if ok and kind == "safe":
            time.sleep(1)
            key(0x2E, 0x43)   # C: cast panel (SAFE HAVEN preselected)
            time.sleep(2)
            marker[0] = out_size()
            key(0x39, 0x20)   # SPACE: execute
            ok = check(wait_fade_done(False), "B2 SAFE HAVEN settles", "")
        elif ok and kind == "safe-formal":
            key(0x4B, 0x00)   # LEFT onto the WORKER ANT cell
            time.sleep(3)
            key(0x2E, 0x43)   # C: cast panel (formal)
            time.sleep(2)
            marker[0] = out_size()
            key(0x39, 0x20)   # SPACE: attempt SAFE HAVEN
            fade_seen[0] = wait_fade_done(False, timeout=15)
            time.sleep(2)
        elif ok:
            marker[0] = out_size()
            key(0x13, 0x52)   # R: camp rest
            ok = check(wait_fade_done(True), "B2 camp settles",
                       f"kind={kind}")
        if ok and kind == "interrupt":
            menu0 = text().count("play: ingamemenu start")
            key(0x20, 0x44)   # D: formal menu (mask 0x5E, no SAVE)
            if wait_count("play: ingamemenu start", menu0 + 1, 20):
                key(0x1F, 0x53)
                time.sleep(1)
                key(0x01, 0x1B)
                wait_count("play: ingamemenu done continue",
                           text().count("play: ingamemenu done continue") + 1,
                           15)
            else:
                check(False, "B2 formal menu opens", "D timeout")
        elif ok and kind in ("safe", "camp"):
            menu0 = text().count("play: ingamemenu start")
            done0 = text().count("play: ingamemenu done continue")
            key(0x20, 0x44)   # D: explore menu
            if wait_count("play: ingamemenu start", menu0 + 1, 20):
                key(0x1F, 0x53); time.sleep(1)
                key(0x03, 0x32); time.sleep(1)
                for scan, asc in ((0x2E, 0x43), (0x1E, 0x41),
                                  (0x32, 0x4D), (0x19, 0x50)):
                    key(scan, asc); time.sleep(0.8)
                key(0x1C, 0x0D); time.sleep(1)
                key(0x15, 0x59)
                ok = check(wait_count("play: ingamemenu done continue",
                                      done0 + 1, 25),
                           "B2 menu save completes", "")
            else:
                ok = check(False, "B2 explore menu opens", "D timeout")
    finally:
        if stream:
            stream.close()
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        log.close()
    if not ok and scen["kind"] != "safe-formal":
        return [], [], [], game, marker[0], fade_seen[0]
    try:
        presents, samples = decode_b2(root, os.path.join(game, "OUTPUT.BIN"))
    except Exception:
        presents, samples = [], []
    return presents, samples, text().splitlines(), game, marker[0], \
        fade_seen[0]


def decode_b2(root, path):
    """Presents (fb, pal, end_offset) + sample ids from OUTPUT.BIN."""
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    data = open(path, "rb").read()
    fb, pal, last = bytearray(W * H), bytearray(768), None
    vw, vh = W, H
    presents, samples = [], []
    off = struct.calcsize("<4sHHIB3x") if data[:4] == b"YT2B" else 0
    hdr = struct.Struct("<HBBBBII")
    while off + 8 <= len(data):
        stamp, size = struct.unpack_from("<II", data, off) \
            if data[:4] == b"YT2B" else (0, 0)
        if data[:4] == b"YT2B":
            frame_at = off + 8
        else:
            frame_at = off
            size = hdr.size + struct.unpack_from("<I", data, off + 12)[0] \
                if off + hdr.size <= len(data) else 0
        if size < hdr.size or frame_at + size > len(data):
            break
        body0 = frame_at
        magic, _v, family, _f, codec, _s, length = hdr.unpack_from(data,
                                                                    body0)
        body = data[body0 + hdr.size:body0 + hdr.size + length]
        end = body0 + hdr.size + length
        if family == 2 and body[:1] == b"\x05":
            samples.append(struct.unpack_from("<H", body, 1)[0])
        elif family == 1 and body:
            kind = body[0]
            if kind == 0:
                vw, vh = struct.unpack_from("<HH", body, 1)[:2]
                fb = bytearray(vw * vh)
            elif kind == 1:
                start, count = struct.unpack_from("<HH", body, 1)
                pal[start * 3:start * 3 + count * 3] = body[5:5 + count * 3]
            elif kind == 2:
                x, y, w, h = struct.unpack_from("<HHHH", body, 1)
                rows = body[9:9 + w * h] if codec == 0 else None
                if rows is None:
                    rows = replay.decode_runs(body[9:], w, h)
                    if rows is None:
                        off = end
                        continue
                    rows = b"".join(r[:w] for r in rows)
                for r in range(h):
                    fb[(y + r) * vw + x:(y + r) * vw + x + w] = \
                        rows[r * w:(r + 1) * w]
            elif kind == 3:
                if (vw, vh) == (W, H):
                    key = (bytes(fb), bytes(pal))
                    if key != last:
                        presents.append((key[0], key[1], end))
                        last = key
            elif kind == 4:
                fb[:] = b"\x00" * (vw * vh)
            elif kind == 5:
                dy = struct.unpack_from("<b", body, 1)[0]
                if dy > 0:
                    fb[dy * vw:] = fb[:(vh - dy) * vw]
                    fb[:dy * vw] = bytes(dy * vw)
                elif dy < 0:
                    fb[:(vh + dy) * vw] = fb[-dy * vw:]
                    fb[(vh + dy) * vw:] = bytes(-dy * vw)
        off = end
    return presents, samples


# --- checkpoint extraction -------------------------------------------------
def campfire_template(root):
    shapes = [(318, 198, 23), (210, 105, 101), (140, 155, 215),
              (190, 110, 162), (224, 74, 18), (224, 62, 12),
              (56, 136, 55), (32, 32, 270), (16, 16, 510), (8, 8, 576)]
    off = sum(w * h * c for w, h, c in shapes[:8]) + 8 * 16 * 16
    data = open(os.path.join(root, "_ref/orig-bin/YT2/PICTURES.VGA"),
                "rb").read()
    pic = data[off:off + 256]
    return [(dx, dy, pic[dy * 16 + dx]) for dy in range(16)
            for dx in range(16) if pic[dy * 16 + dx] != 0xFF]


def has_campfire(fb, template):
    return all(fb[(67 + dy) * W + 277 + dx] == v for dx, dy, v in template)


def runs_of(presents):
    runs = []
    for fb, pal, marker in presents:
        h = hashlib.md5(fb).digest()
        if runs and runs[-1]["hash"] == h:
            runs[-1]["pals"].append(pal)
            runs[-1]["markers"].append(marker)
        else:
            runs.append({"hash": h, "fb": fb, "pals": [pal],
                         "markers": [marker]})
    return runs


def rect_diff(fb1, fb2, x0, y0, x1, y1):
    d = 0
    for y in range(y0, y1):
        row1 = fb1[y * W + x0:y * W + x1]
        row2 = fb2[y * W + x0:y * W + x1]
        d += sum(1 for a, b in zip(row1, row2) if a != b)
    return d


def pal_diff(p1, p2, first, count):
    n = first * 3
    return sum(1 for a, b in zip(p1[n:n + count * 3],
                                 p2[n:n + count * 3]) if a != b)


TEXT_RECT = (240, 96, 312, 156)
COMPASS_RECT = (241, 87, 313, 93)
CAMPFIRE_RECT = (277, 67, 293, 83)


def find_rest(runs, template, marker, expect_campfire):
    """(fade_down_idx, panel_idx, fadeup_idx): first run past marker
    whose palette descends to black (and carries the campfire iff
    expect_campfire), then the panel candidate after it (preferring
    the fade-up run)."""
    if marker is None:
        return None, None, None
    for i, r in enumerate(runs):
        m = r["markers"][0]
        if m is None or m <= marker:
            continue
        sums = [sum(p) for p in r["pals"]]
        # B1's presenter coalesces DAC steps (a fade-down can land
        # in as few as 7 presents), so the descent shape matters,
        # not a step count.
        if len(sums) < 4 or sums[0] <= 10000 or sums[-1] != 0:
            continue
        if has_campfire(r["fb"], template) != expect_campfire:
            continue
        cands = [j for j in range(i + 1, min(i + 6, len(runs)))
                 if rect_diff(runs[j]["fb"], r["fb"], *TEXT_RECT) > 50]
        fadeup = next((j for j in range(i + 1, min(i + 6, len(runs)))
                       if len(runs[j]["pals"]) >= 2 and
                       sum(runs[j]["pals"][0]) < 2000 and
                       sum(runs[j]["pals"][-1]) > 10000), None)
        panel = None
        if cands:
            panel = fadeup if fadeup in cands else cands[0]
        return i, panel, fadeup
    return None, None, None


def find_formal(runs, panel_idx):
    j = panel_idx + 1
    while j < len(runs):
        if rect_diff(runs[j]["fb"], runs[panel_idx]["fb"], *TEXT_RECT) > 20:
            break
        j += 1
    else:
        return None
    while j + 1 < len(runs) and \
            rect_diff(runs[j + 1]["fb"], runs[j]["fb"], *TEXT_RECT) > 20:
        j += 1
    return j


def dump_runs(label, runs, template):
    print(f"DUMP {label} runs={len(runs)}", flush=True)
    for i, r in enumerate(runs):
        sums = [sum(p) for p in r["pals"]]
        print(f"  run {i} pals={len(sums)} sum0={sums[0]} "
              f"sumN={sums[-1]} camp={has_campfire(r['fb'], template)} "
              f"text={hashlib.md5(r['fb'][96*W+240:156*W]).hexdigest()[:8]} "
              f"marker0={r['markers'][0]}", flush=True)


def dump_fields(label, fields):
    print(f"DUMP {label} fields=" +
          json.dumps(fields, default=str, sort_keys=True), flush=True)


# --- comparison -------------------------------------------------------------
def check_expect(label, name, fields, exp):
    if not exp:
        return
    check(fields["day"] == exp["day"] and fields["month"] == exp["month"]
          and fields["year"] == exp["year"],
          f"{name}: {label} date",
          f"{fields['day']}/{fields['month']}/{fields['year']} exp "
          f"{exp['day']}/{exp['month']}/{exp['year']}")
    check(abs(fields["scene"] - exp["scene"]) <= SCENE_TOL,
          f"{name}: {label} scene", f"scene={fields['scene']} "
          f"exp~{exp['scene']}")
    check(fields["ore"] == exp["ore"] and fields["nuore"] == exp["nuore"],
          f"{name}: {label} ore/nuore",
          f"ore={fields['ore']} nuore={fields['nuore']}")
    check(fields["pool"] == exp["pool"], f"{name}: {label} pool",
          f"{fields['pool']}")
    for r in ASSIGNED:
        m, e = fields["members"][r], exp["members"][r]
        ok = m["hp"] == e["hp"] and m["mp"] == e["mp"] and \
            m["status"] == e["status"] and m["weight"] == e["weight"] and \
            m["pack"] == e["pack"]
        if "equip" in e:
            ok = ok and m["equip"] == e["equip"]
        check(ok, f"{name}: {label} r{r} hp/mp/status/weight/pack",
              f"hp={m['hp']}(exp {e['hp']}) mp={m['mp']}(exp {e['mp']}) "
              f"st={m['status']:#x}(exp {e['status']:#x}) "
              f"w={m['weight']}(exp {e['weight']}) pack={m['pack']}")
    for idx, (hdr, cells_exp) in exp["stores"].items():
        got = fields["stores"].get(idx)
        check(got == (hdr, cells_exp), f"{name}: {label} store {idx}",
              f"got={got} exp={(hdr, cells_exp)}")


def check_cross(name, f1, f2):
    check(abs(f1["scene"] - f2["scene"]) <= SCENE_TOL,
          f"{name}: save scene B1==B2 within drift",
          f"B1={f1['scene']} B2={f2['scene']}")
    for fld in ("day", "month", "year", "ore", "nuore", "pool"):
        check(f1[fld] == f2[fld], f"{name}: save {fld} B1==B2",
              f"B1={f1[fld]} B2={f2[fld]}")
    for r in ASSIGNED:
        for fld in ("status", "hp", "mp", "weight", "pack", "equip"):
            check(f1["members"][r][fld] == f2["members"][r][fld],
                  f"{name}: save r{r} {fld} B1==B2",
                  f"B1={f1['members'][r][fld]} B2={f2['members'][r][fld]}")
    for idx in sorted(set(f1["stores"]) | set(f2["stores"])):
        check(f1["stores"].get(idx) == f2["stores"].get(idx),
              f"{name}: save store {idx} B1==B2",
              f"B1={f1['stores'].get(idx)} B2={f2['stores'].get(idx)}")


def snapshot_check(name, scen, game, label):
    path = os.path.join(game, "CURGAME")
    if not game or not os.path.exists(path):
        check(False, f"{name}: {label} CURGAME snapshot", str(path))
        return
    f = save_fields(path, store_indices(scen))
    ok = f["pool"] == scen["pool"] and \
        f["day"] == scen["day"] and f["month"] == scen["month"] and \
        f["year"] == scen["year"]
    for r in ASSIGNED:
        m = scen["members"][r]
        want_pack = cells(m.get("pack", {}))
        ok = ok and f["members"][r]["pack"] == want_pack and \
            f["members"][r]["weight"] == m["weight"] and \
            f["members"][r]["hp"] == m["hp"]
    check(ok, f"{name}: {label} on-disk snapshot untouched",
          f"pool={f['pool']} day={f['day']}/{f['month']}/{f['year']}")


def compare(name, scen, b1, b1_ticks, b1_samples, b1_game,
            b2, b2_samples, b2_log, b2_game, b2_marker, template,
            b2_only=False, b1_only=False, dump=False):
    kind = scen["kind"]
    idxs = store_indices(scen)
    r1 = runs_of([(fb, pal, b1_ticks[i] if i < len(b1_ticks) else None)
                  for i, (fb, pal) in enumerate(b1)]) \
        if b1 and not b2_only else []
    r2 = runs_of(b2) if b2 else []
    if dump:
        if r1:
            dump_runs("B1", r1, template)
        if r2:
            dump_runs("B2", r2, template)
    only = b1_only or b2_only

    def side_save(game, label):
        p = os.path.join(game, "SAVGAME2") if game else None
        if not p or not os.path.exists(p):
            check(False, f"{name}: {label} SAVGAME2 written", str(p))
            return None
        return save_fields(p, idxs)

    if kind == "safe-formal":
        c1, p1, _ = find_rest(r1, template, 4200, False) if r1 else \
            (None, None, None)
        c2, p2, _ = find_rest(r2, template, b2_marker, False) if r2 else \
            (None, None, None)
        if dump:
            print(f"DUMP formal branch B1 fade={c1}/{p1} B2 fade={c2}/{p2}",
                  flush=True)
        if not only:
            check((c1 is not None) == (c2 is not None),
                  f"{name}: formal branch agreement (fade/no-fade)",
                  f"B1={c1} B2={c2}")
        if c2 is not None and p2 is not None and p2 < len(r2):
            d = rect_diff(r1[p1]["fb"], r2[p2]["fb"], *TEXT_RECT) \
                if (r1 and p1 is not None and p1 < len(r1)) else None
            if d is not None:
                check(d == 0, f"{name}: interrupted panel text identical",
                      f"diff={d}px")
            check(sum(r2[p2]["pals"][-1]) > 10000,
                  f"{name}: B2 fade-up ends lit", "")
        elif c2 is None and r2:
            # dim-spell branch: cast panel survives; compare last
            # present's side panel against B1's
            if r1 and not only:
                d = rect_diff(r1[-1]["fb"], r2[-1]["fb"], *TEXT_RECT)
                print(f"  {name}: formal last-present side diff="
                      f"{d}px (reported)", flush=True)
        if not b1_only:
            snapshot_check(name, scen, b2_game, "B2")
        if not b2_only:
            snapshot_check(name, scen, b1_game, "B1")
        return

    expect_campfire = kind in ("camp", "interrupt")
    b1_marker = 2500 if kind in ("camp", "interrupt") else 3400
    c1, p1, f1up = find_rest(r1, template, b1_marker, expect_campfire) \
        if r1 else (None, None, None)
    c2, p2, f2up = find_rest(r2, template, b2_marker, expect_campfire) \
        if r2 else (None, None, None)
    check((b2_only or c1 is not None) and (b1_only or c2 is not None),
          f"{name}: fade-down run found",
          f"B1={c1} B2={c2} campfire={expect_campfire}")
    check((b1_only or p2 is not None) and (b2_only or p1 is not None),
          f"{name}: panel run found", f"B1={p1} B2={p2}")
    if c2 is not None:
        fade2 = r2[c2]
        sums2 = [sum(p) for p in fade2["pals"]]
        check(len(sums2) >= 8 and sums2[0] > 10000 and sums2[-1] == 0,
              f"{name}: B2 fade-down to black",
              f"pals={len(sums2)} sums={sums2[:3]}..{sums2[-2:]}")
        if expect_campfire:
            check(has_campfire(fade2["fb"], template),
                  f"{name}: B2 campfire in fade-down run", "")
        else:
            check(not has_campfire(fade2["fb"], template),
                  f"{name}: B2 no campfire in SAFE fade-down run", "")
        fadeup2 = r2[f2up] if f2up is not None else None
        check(fadeup2 is not None and sum(fadeup2["pals"][-1]) > 10000,
              f"{name}: B2 fade-up ends lit", "")
    if r1 and c1 is not None and c2 is not None:
        if expect_campfire:
            check(rect_diff(r1[c1]["fb"], r2[c2]["fb"], *CAMPFIRE_RECT) == 0,
                  f"{name}: campfire rect identical", "")
        else:
            check(not has_campfire(r1[c1]["fb"], template),
                  f"{name}: B1 no campfire in SAFE fade-down run", "")
        if p1 is not None and p1 < len(r1) and p2 is not None and \
                p2 < len(r2):
            check(p1 > c1 and p2 > c2, f"{name}: panel after fade-down",
                  f"B1 {c1}->{p1} B2 {c2}->{p2}")
            if kind == "interrupt":
                d = rect_diff(r1[p1]["fb"], r2[p2]["fb"], 246, 96, 312, 156)
                total = rect_diff(r1[p1]["fb"], r2[p2]["fb"], *TEXT_RECT)
                check(d == 0 and total <= 48,
                      f"{name}: interrupt panel text (digit tol)",
                      f"diff_ex_digit={d}px total={total}px")
                j1, j2 = find_formal(r1, p1), find_formal(r2, p2)
                check(j1 is not None and j2 is not None,
                      f"{name}: B1+B2 formal-entry tail runs",
                      f"B1={j1} B2={j2}")
                if j1 is not None and j2 is not None:
                    d = rect_diff(r1[j1]["fb"], r2[j2]["fb"], *TEXT_RECT)
                    check(d == 0, f"{name}: formal text rect identical",
                          f"diff={d}px")
            else:
                d = rect_diff(r1[p1]["fb"], r2[p2]["fb"], *TEXT_RECT)
                check(d == 0, f"{name}: panel text rect identical",
                      f"diff={d}px")
            d207 = pal_diff(r1[p1]["pals"][-1], r2[p2]["pals"][-1], 0, 208)
            check(d207 == 0, f"{name}: fade-up final palette 0-207",
                  f"diffbytes={d207}")
            vp = rect_diff(r1[p1]["fb"], r2[p2]["fb"], 0, 0, 240, 167)
            print(f"  {name}: panel viewport diff (reported)={vp}px",
                  flush=True)
    if kind == "interrupt":
        if not b1_only:
            snapshot_check(name, scen, b2_game, "B2")
        if not b2_only:
            snapshot_check(name, scen, b1_game, "B1")
        return

    f1 = side_save(b1_game, "B1") if not b2_only else None
    f2 = side_save(b2_game, "B2") if not b1_only else None
    if dump:
        if f1:
            dump_fields("B1", f1)
        if f2:
            dump_fields("B2", f2)
    if f1 is not None and f2 is not None:
        check_cross(name, f1, f2)
    exp = scen.get("expect")
    if isinstance(exp, dict):
        if f1 is not None:
            check_expect("B1", name, f1, exp)
        if f2 is not None:
            check_expect("B2", name, f2, exp)
    if kind == "camp" and not b1_only:
        check(1 in b2_samples or any("sfx 1" in ln for ln in (b2_log or [])),
              f"{name}: B2 campfire sfx 1",
              f"samples={b2_samples[:16]}")


def main(argv):
    ap = argparse.ArgumentParser(
        description="B1-C vs B2 SAFE HAVEN + camp-food gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default "
                                   "build/runs/port-safehaven)")
    ap.add_argument("--only", help="one scenario name")
    ap.add_argument("--b1-only", action="store_true",
                    help="B1 side only (+ dump)")
    ap.add_argument("--b2-only", action="store_true",
                    help="B2 side only, against B1-semantics expects")
    ap.add_argument("--dump", action="store_true",
                    help="print present-run and save-field dumps")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path, skip in (("B1-C", b1_bin, args.b2_only),
                              ("B2", b2_bin, args.b1_only)):
        if not skip and not os.path.exists(path):
            raise SystemExit(f"safehaven_compare: {label} binary missing: "
                             f"{path}")
    names = [args.only] if args.only else list(SCENARIOS)
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-safehaven")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    template = campfire_template(root)
    for name in names:
        scen = SCENARIOS[name]
        print(f"=== scenario {name} ===", flush=True)
        b1, b1_ticks, b1_samples, b1_game = ([], [], [], None)
        if not args.b2_only:
            b1, b1_ticks, b1_samples, b1_game = run_b1(
                root, b1_bin, os.path.join(run_dir, name, "b1"), scen)
        b2, b2_samples, b2_log, b2_game, b2_marker, _fs = ([], [], [], None,
                                                            None, False)
        if not args.b1_only:
            b2, b2_samples, b2_log, b2_game, b2_marker, _fs = run_b2(
                root, b2_bin, os.path.join(run_dir, name, "b2"), scen)
        compare(name, scen, b1, b1_ticks, b1_samples, b1_game,
                b2, b2_samples, b2_log, b2_game, b2_marker, template,
                b2_only=args.b2_only, b1_only=args.b1_only,
                dump=args.dump or args.b1_only or args.b2_only)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
