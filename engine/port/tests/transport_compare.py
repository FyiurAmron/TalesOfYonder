#!/usr/bin/env python3
"""Paired executable-B1 vs B2 transport gate (m8-gap).

Oracle: B1-C `yt2game` from the main tree's build/c (symlinked into the
scratch worktree as build/c).  Candidate: B2 `yt2p-play` over the folder
link (INPUT.BIN/OUTPUT.BIN), following stairs_compare.py / tests/sshot.

Both sides get the same doctored save (tests/data/m5-room-curgame patched
per scenario), load slot 1 the vanilla way (B1: ESC/L/1/Return scripted
keys; B2: roster assign, E to the pre-game menu, L/1/Return), then receive
the same abstract inputs (keys, clicks, typed passwords).  Settled
presents are compared per step (full framebuffer for the ride-grid
modal, UI regions elsewhere -- the 3D viewport animates), and the save
written through the in-game menu (S) is compared field by field:
position/facing, transfer_flags, music, day/month/year, quest-flag
words, per-ride transport counters, timer equip counts and lit-item
slots, assigned list, and visited bits at the involved cells.

Scenarios: ride-link modal open/ESC, ride travel to a destination grid
cell, spent-ride and day/night scene-gate silence, plain transfers in
each shipped flag class (0x8000, 0x0000, 0x1000), password transfers
(correct, wrong, ESC-cancel, already-known, the 0x3000 class),
message-only password door, the Blank-Key password-door item use, and
the day-change transport reset (incl. stop-at-first-empty).  The
destination table has no 0x4000 (timer/toll) entries in shipped data
(verified against the B1 DGROUP D46D dump), so the toll scenario presets
a lit timer item + equip count and asserts neither side consumes it on
an 0x8000 transfer.

    python3 engine/port/tests/transport_compare.py [--only NAME]...
                                                   [--b1 BIN] [--b2 BIN]
                                                   [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-transport.
Timeouts and link misses are failures, never passes.  B1 mouse clicks
follow the tests/sshot calibration (home, move x-1/y-8, 3-tick press);
PHASE below holds per-scenario tick offsets for single-press clicks
whose first edge must land (destination pick, quick-slot right-click).
"""

import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200
FAILURES = []

# Save offsets (engine/port/src/party.c, yt2/savefile.h).
O_EXPLORE_FLAGS = 0x20
O_TF = 0x1A
O_FACING = 0x96
O_X, O_Y = 0x98, 0x9A
O_DAY, O_MON, O_YEAR, O_SCENE = 0x9C, 0x9E, 0xA0, 0xA2
O_MUSIC = 0x52
O_HDR54 = 0x54
O_MEAN_NAV = 0x48
O_QUEST = 0xD2
O_POOL = 0x11A
O_ASSIGNED = 0x1EC
SLOT_BASE, SLOT_SIZE = 0x1F4, 0x1F4
O_ICON_SEL, O_TRANSPORT = 0xB4, 0xB6
O_PACK = 0x11A
O_EQUIP_COUNTS = (0x26, 0x2A, 0x2C)
OBJECTS_OFF, OBJECT_SIZE = 0x1388, 0x64

SCAN = {c: s for c, s in zip(
    "1234567890-", range(0x02, 0x0D))}
SCAN.update(dict(zip("QWERTYUIOP", range(0x10, 0x1A))))
SCAN.update(dict(zip("ASDFGHJKL", range(0x1E, 0x27))))
SCAN.update(dict(zip("ZXCVBNM", range(0x2C, 0x33))))
SCAN[" "] = 0x39
ESC = (0x01, 0x1B)
RET = (0x1C, 0x0D)
SPACE = (0x39, 0x20)
KEY1 = (0x02, 0x31)

# UI regions (tests/sshot/compare.py).
SIDE = (240, 86, 73, 71)
STRIP = (0, 144, 232, 56)
QUICK = (240, 8, 73, 56)
VERBS = (239, 67, 73, 16)
UI = [SIDE, STRIP, QUICK, VERBS]

PHASE = {}  # scenario:step -> tick offset for single-press B1 clicks

# The B1 guest mouse lands at move+(8,8) after the home clamp, so
# the 8px modal grid cell for dest (167,36) (screen x124-131) is
# hit from the B1 abstract aim (120,76) while B2 aims at the cell
# centre (128,76).  Wide strip/row boxes forgive the offset; the
# destination grid does not.
CLICK_B1XY = {("ride-travel", "travel"): (120, 76)}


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
            raise SystemExit("transport_compare: repo root not found")
        cur = os.path.dirname(cur)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def slot_off(slot):  # 1-based roster slot
    return SLOT_BASE + (slot - 1) * SLOT_SIZE


def visited(data, x, y):
    byte = data[OBJECTS_OFF + y * OBJECT_SIZE + x // 8]
    return bool(byte & (0x80 >> (x % 8)))


def set_visited(data, x, y):
    off = OBJECTS_OFF + y * OBJECT_SIZE + x // 8
    data[off] |= 0x80 >> (x % 8)


def stage(root, game, mods):
    """Copy game files and a doctored save; assert the readback."""
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(
        root, "tests/data/m5-room-curgame"), "rb").read())

    def put(off, v):
        struct.pack_into("<H", data, off, v)

    if "facing" in mods:
        put(O_FACING, mods["facing"])
    if "x" in mods:
        put(O_X, mods["x"])
    if "y" in mods:
        put(O_Y, mods["y"])
    if "scene" in mods:
        put(O_SCENE, mods["scene"])
    if "date" in mods:
        put(O_DAY, mods["date"][0]); put(O_MON, mods["date"][1])
        put(O_YEAR, mods["date"][2])
    if "tf" in mods:
        put(O_TF, mods["tf"])
    if "mean_nav" in mods:
        put(O_MEAN_NAV, mods["mean_nav"])
    if "explore_flags_or" in mods:
        put(O_EXPLORE_FLAGS, u16(data, O_EXPLORE_FLAGS) |
            mods["explore_flags_or"])
    if "equip_counts" in mods:
        for off, v in zip(O_EQUIP_COUNTS, mods["equip_counts"]):
            put(off, v)
    if "assigned" in mods:
        for i, v in enumerate(mods["assigned"]):
            put(O_ASSIGNED + i * 2, v)
    for word, bits in mods.get("quest_set", {}).items():
        put(O_QUEST + word * 2, u16(data, O_QUEST + word * 2) | bits)
    for slot, rides in mods.get("icon_sel", {}).items():
        put(slot_off(slot) + O_ICON_SEL, rides)
    for slot, counters in mods.get("transport", {}).items():
        for i, v in enumerate(counters):
            put(slot_off(slot) + O_TRANSPORT + i * 2, v)
    for i, (iid, cnt) in enumerate(mods.get("pool", [])):
        put(O_POOL + i * 4, iid); put(O_POOL + i * 4 + 2, cnt)
    for slot, items in mods.get("pack", {}).items():
        for i, (iid, cnt) in enumerate(items):
            put(slot_off(slot) + O_PACK + i * 4, iid)
            put(slot_off(slot) + O_PACK + i * 4 + 2, cnt)
    for (x, y) in mods.get("visited", []):
        set_visited(data, x, y)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    # Readback the doctored fields both sides will load.
    ok = True
    for key, off in (("facing", O_FACING), ("x", O_X), ("y", O_Y),
                     ("scene", O_SCENE), ("tf", O_TF)):
        if key in mods:
            ok = ok and u16(data, off) == mods[key]
    if "assigned" in mods:
        ok = ok and [u16(data, O_ASSIGNED + i * 2) for i in range(4)] == \
            list(mods["assigned"])
    if "visited" in mods:
        ok = ok and all(visited(data, x, y) for x, y in mods["visited"])
    check(ok, f"stage readback {os.path.basename(game)}",
          f"x={u16(data, O_X)} y={u16(data, O_Y)} scene={u16(data, O_SCENE)}")


def save_fields(path):
    data = open(path, "rb").read()
    out = {
        "x": u16(data, O_X), "y": u16(data, O_Y),
        "facing": u16(data, O_FACING), "tf": u16(data, O_TF),
        "music": u16(data, O_MUSIC), "hdr54": u16(data, O_HDR54),
        "explore_flags": u16(data, O_EXPLORE_FLAGS),
        "day": u16(data, O_DAY),
        "month": u16(data, O_MON), "year": u16(data, O_YEAR),
        "scene": u16(data, O_SCENE),
        "quest": [u16(data, O_QUEST + i * 2) for i in range(32)],
        "assigned": [u16(data, O_ASSIGNED + i * 2) for i in range(4)],
        "equip_counts": [u16(data, o) for o in O_EQUIP_COUNTS],
        "pool": [(u16(data, O_POOL + i * 4), u16(data, O_POOL + i * 4 + 2))
                 for i in range(6)],
        "transport": {},
        "pack1": [(u16(data, slot_off(1) + O_PACK + i * 4),
                   u16(data, slot_off(1) + O_PACK + i * 4 + 2))
                  for i in range(8)],
    }
    for slot in (1, 6, 7, 8, 9):
        out["transport"][slot] = [
            u16(data, slot_off(slot) + O_TRANSPORT + i * 2) for i in range(4)]
    out["_visited"] = lambda x, y: visited(data, x, y)
    out["_raw"] = data
    return out


# ---------------------------------------------------------------- scenarios
# Abstract steps: (name, ops, compare) where compare is
#   "full" -- whole framebuffer must match
#   "ui"   -- UI regions must match (viewport animates)
#   "same" -- must equal this side's previous step in UI regions
#             (silent input; also cross-endpoint compared as "ui")
# ops: ("key", scan, asc) | ("click", x, y, btn, count)
#      ("type", text)     | ("keyseq", (scan,asc), ...)
def ride_open_steps(last="ride-esc"):
    return [
        ("stats", [("key",) + KEY1], "ui"),
        ("transports", [("click", 53, 173, 0, 6)], "ui"),
        ("modal", [("click", 270, 104, 0, 3)], "full"),
    ]


SCENARIOS = {
    "ride-esc": {
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "mean_nav": 0x60,
                 "icon_sel": {1: 0x8000}},
        "steps": ride_open_steps() + [("esc", [("key",) + ESC], "ui")],
        "expect": {"x": 166, "y": 36, "transport1": [0, 0, 0, 0]},
    },
    "ride-travel": {
        # mean_nav 0x60 -> 27x17 grid at (12,8), base (153,28);
        # click (128,76) picks cell (15,9) -> dest (167,36),
        # doctored visited (the +x neighbour is the open cell the
        # west-facing probe does not mark on load).
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "mean_nav": 0x60,
                 "icon_sel": {1: 0x8000}, "visited": [(167, 36)]},
        "steps": ride_open_steps() + [
            ("travel", [("click", 128, 76, 0, 1)], "ui")],
        "expect": {"x": 167, "y": 36, "transport1": [1, 0, 0, 0],
                   "visited": [(167, 36), (167, 35), (167, 37)]},
    },
    "ride-exhausted": {
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 0x200,
                 "assigned": (1, 6, 7, 8), "mean_nav": 0x60,
                 "icon_sel": {1: 0xC000},
                 "transport": {1: [0, 2, 0, 0]}},
        "steps": [
            ("stats", [("key",) + KEY1], "ui"),
            ("transports", [("click", 53, 173, 0, 6)], "ui"),
            ("spent", [("click", 270, 110, 0, 3)], "same"),
        ],
        "expect": {"x": 166, "y": 36, "transport1": [0, 2, 0, 0]},
    },
    "ride-scene-gates": {
        # icon 0x3000: row2=rug (day-only), row3=dragon (night-only);
        # scene 0x200 is day: dragon silent, rug opens.
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 0x200,
                 "assigned": (1, 6, 7, 8), "mean_nav": 0x60,
                 "icon_sel": {1: 0x3000}},
        "steps": [
            ("stats", [("key",) + KEY1], "ui"),
            ("transports", [("click", 53, 173, 0, 6)], "ui"),
            ("dragon-day", [("click", 270, 110, 0, 3)], "same"),
            ("modal", [("click", 270, 104, 0, 3)], "full"),
            ("esc", [("key",) + ESC], "ui"),
        ],
        "expect": {"x": 166, "y": 36, "transport1": [0, 0, 0, 0]},
    },
    "transfer-plain8000": {
        # id1 at (48,84) -> (659,46) facing N, tf low3 := 4.
        # Lit torch (id 9) + equip count preset: no toll on this leg.
        "mods": {"x": 48, "y": 84, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 0x2007,
                 "equip_counts": (1, 0, 0), "pack": {1: [(9, 5000)]}},
        "steps": [("search", [("key",) + SPACE], "ui")],
        "expect": {"x": 659, "y": 46, "facing": 0x8000, "tf": 0x2004,
                   "music": 0, "equip_counts": [1, 0, 0], "pack1_0": 9,
                   "visited": [(659, 46), (48, 84)]},
    },
    "transfer-flag0": {
        # id4 at (63,82) -> (580,25) facing S, music 12, tf low3 := 0.
        "mods": {"x": 63, "y": 82, "facing": 0x8000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 0x2007},
        "steps": [("search", [("key",) + SPACE], "ui")],
        "expect": {"x": 580, "y": 25, "facing": 0x4000, "tf": 0x2000,
                   "music": 12, "hdr54": 19},
    },
    "transfer-flag1000": {
        # id45 at (246,113) -> (307,113) facing N, music 10, tf low3 := 1.
        "mods": {"x": 246, "y": 113, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 0x2007},
        "steps": [("search", [("key",) + SPACE], "ui")],
        "expect": {"x": 307, "y": 113, "facing": 0x8000, "tf": 0x2001,
                   "music": 0},
    },
    "transfer-password-ok": {
        # id2 at (51,76) -> (678,30); ALEXANDER sets bank7 bit1.
        "mods": {"x": 51, "y": 76, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7},
        "steps": [
            ("prompt", [("key",) + SPACE], "ui"),
            ("typed", [("type", "ALEXANDER")], "ui"),
            ("after", [("key",) + RET], "ui"),
        ],
        "expect": {"x": 678, "y": 30, "facing": 0x8000, "tf": 4,
                   "music": 0, "quest": {7: 0x0002}},
    },
    "transfer-password-wrong": {
        "mods": {"x": 51, "y": 76, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7},
        "steps": [
            ("prompt", [("key",) + SPACE], "ui"),
            ("typed", [("type", "WRONGPASS")], "ui"),
            ("after", [("key",) + RET], "ui"),
        ],
        "expect": {"x": 51, "y": 76, "tf": 7, "quest7_bit1": 0},
    },
    "transfer-password-cancel": {
        "mods": {"x": 51, "y": 76, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7},
        "steps": [
            ("prompt", [("key",) + SPACE], "ui"),
            ("typed", [("type", "ALEX")], "ui"),
            ("after", [("key",) + ESC], "ui"),
        ],
        "expect": {"x": 51, "y": 76, "tf": 7, "quest7_bit1": 0},
    },
    "transfer-password-flag1000": {
        # id10 at (102,42) -> (318,35) facing W; OPPOSITION sets
        # bank0 bit13 (0x4000); flags 0x3000 -> tf low3 := 1.
        "mods": {"x": 102, "y": 42, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7},
        "steps": [
            ("prompt", [("key",) + SPACE], "ui"),
            ("typed", [("type", "OPPOSITION")], "ui"),
            ("after", [("key",) + RET], "ui"),
        ],
        "expect": {"x": 318, "y": 35, "facing": 0x2000, "tf": 1,
                   "music": 0, "quest": {0: 0x4000}},
    },
    "transfer-password-known": {
        # id2 with bank7 bit1 preset: SEARCH travels with no prompt.
        "mods": {"x": 51, "y": 76, "facing": 0x4000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7,
                 "quest_set": {7: 0x0002}},
        "steps": [("search", [("key",) + SPACE], "ui")],
        "expect": {"x": 678, "y": 30, "tf": 4, "quest": {7: 0x0002}},
    },
    "transfer-message-only": {
        # id170 at (163,40): message-only gate paints LOCKED.
        "mods": {"x": 163, "y": 40, "facing": 0x1000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 7},
        "steps": [("search", [("key",) + SPACE], "ui")],
        "expect": {"x": 163, "y": 40, "tf": 7, "quest3_bit12": 0},
    },
    "password-door-item": {
        # Blank Key 578 in pool slot 1; quick right-click -> target
        # wait; viewport click at the (164,40) facing-west dest-170
        # entry sets bank3 bit12, paints UNLOCKED.
        "mods": {"x": 164, "y": 40, "facing": 0x2000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 0,
                 "explore_flags_or": 0x1000, "pool": [(578, 1)]},
        "steps": [
            ("target", [("click", 256, 35, 2, 1)], "ui"),
            ("after", [("click", 100, 80, 0, 1)], "ui"),
        ],
        "expect": {"x": 164, "y": 40, "quest": {3: 0x1000}},
    },
    "day-reset": {
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 0x5A0,
                 "date": (30, 12, 5), "assigned": (1, 6, 7, 8),
                 "transport": {1: [1, 1, 2, 3], 6: [1, 0, 1, 0],
                               7: [0, 2, 0, 1], 8: [1, 1, 1, 1],
                               9: [2, 2, 2, 2]}},
        "steps": [("idle", [], "ui")],
        "expect": {"date": (1, 1, 6), "transport1": [0, 0, 0, 0],
                   "transport6": [0, 0, 0, 0], "transport7": [0, 0, 0, 0],
                   "transport8": [0, 0, 0, 0], "transport9": [2, 2, 2, 2],
                   "scene_lt": 0x5A1},
    },
    "day-reset-stop": {
        # fn_19593 stops at the first empty assigned slot: slots 7/8
        # keep their counters.
        "mods": {"x": 166, "y": 36, "facing": 0x2000, "scene": 0x5A0,
                 "date": (30, 12, 5), "assigned": (1, 0, 7, 8),
                 "transport": {1: [1, 2, 3, 4], 7: [1, 1, 0, 0],
                               8: [0, 0, 2, 2]}},
        "steps": [("idle", [], "ui")],
        "expect": {"date": (1, 1, 6), "transport1": [0, 0, 0, 0],
                   "transport7": [1, 1, 0, 0], "transport8": [0, 0, 2, 2],
                   "scene_lt": 0x5A1},
    },
}

STEP_TICKS = 1000
LOAD_TICKS = [(300, ESC), (600, (0x26, 0x4C)), (900, (0x02, 0x31)),
              (1200, RET)]
SAVE_TAIL = [("key", 0x20, 0x44), ("key", 0x1F, 0x53), ("key", 0x02, 0x31),
             ("key",) + RET, ("key",) + RET, ("key",) + ESC]


def b1_events_for_step(base, ops, phase):
    """Expand abstract ops to (tick, line) input-script events."""
    events = []
    t = base + 80
    for op in ops:
        if op[0] == "key":
            events.append((t, f"key 0x{op[1]:02X} 0x{op[2]:02X}\n"))
            t += 60
        elif op[0] == "type":
            for ch in op[1]:
                events.append((t, f"key 0x{SCAN[ch]:02X} 0x{ord(ch):02X}\n"))
                t += 45
        elif op[0] == "click":
            _, x, y, btn, count = op
            for n in range(count):
                press = t + 30 + n * 60 + phase
                events.append((t + n * 60 + phase, "move -400 -250\n"))
                events.append((t + 10 + n * 60 + phase,
                               f"move {x - 1} {y - 8}\n"))
                events.append((press, f"button {btn} 1\n"))
                events.append((press + 3, f"button {btn} 0\n"))
            events.append((t + count * 60 + phase, "move -400 -250\n"))
            t += count * 60 + 120
        else:
            raise ValueError(op)
    return events


def run_b1(root, binary, work, scen_name, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen["mods"])
    present = os.path.join(work, "present")
    os.makedirs(present)
    events = [(tick, f"key 0x{scan:02X} 0x{asc:02X}\n")
              for tick, (scan, asc) in LOAD_TICKS]
    # Park the guest mouse (its boot rest position (230,180) would
    # sit in the strip compare; B2 parks at (1,8) before snapshots).
    events.append((1400, "move -400 -250\n"))
    bounds = [("explore", 1500)]
    base = 2000
    for step_name, ops, _cmp in scen["steps"]:
        phase = PHASE.get(f"{scen_name}:{step_name}", 0)
        if (scen_name, step_name) in CLICK_B1XY:
            bx, by = CLICK_B1XY[(scen_name, step_name)]
            ops = [("click", bx, by, op[3], op[4]) if op[0] == "click"
                   else op for op in ops]
        events += b1_events_for_step(base, ops, phase)
        bounds.append((step_name, base))
        base += STEP_TICKS
    # In-game menu save tail: D S 1 Return Return ESC (sshot stage A).
    save_base = base + 400
    t = save_base
    for op in SAVE_TAIL:
        events.append((t, f"key 0x{op[1]:02X} 0x{op[2]:02X}\n"
                       if op[0] == "key" else op[1]))
        t += 180
    total_ticks = t + 900
    events.sort(key=lambda e: e[0])
    script = os.path.join(work, "script.txt")
    open(script, "w").write("".join(f"{tick} {line}"
                                     for tick, line in events))
    log_path = os.path.join(work, "present.log")
    cmd = [binary, "--game", game, "--link", "--no-sound",
           "--pin-dos-time", "0x1234", "--input-script", script,
           "--present-dir", present, "--present-log", log_path,
           "--ticks", str(total_ticks)]
    print(f"B1[{scen_name}]: ticks={total_ticks}", flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=300, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, f"B1 {scen_name} run", "timeout")
        return {}
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None and int(m.group(1)) >= total_ticks - 5,
          f"B1 {scen_name} run completes", out.strip()[-120:])
    by_tick = []
    for line in open(log_path):
        parts = line.split()
        if len(parts) >= 2:
            by_tick.append((int(parts[1]), int(parts[0])))
    by_tick.sort()
    starts = [t for _, t in bounds] + [save_base]
    settled = {}
    for i, (name, btick) in enumerate(bounds):
        window = [f for tk, f in by_tick if btick < tk < starts[i + 1]]
        if not window:
            check(False, f"B1 {scen_name} step {name} settled frame",
                  "no present in window")
            continue
        frame = window[-1]
        idx = open(os.path.join(present, f"frame_{frame:05d}.idx"), "rb").read()
        pal = open(os.path.join(present, f"frame_{frame:05d}.pal"), "rb").read()
        settled[name] = (idx, pal)
    return settled


def decode_b2_snapshot(root, path):
    """Last present (fb, pal) of a B2 OUTPUT.BIN snapshot."""
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal, last = bytearray(W * H), bytearray(768), None
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family == 1 and body:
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
                        continue
                    rows = b"".join(r[:w] for r in rows)
                for r in range(h):
                    fb[(y + r) * vw + x:(y + r) * vw + x + w] = \
                        rows[r * w:(r + 1) * w]
            elif kind == 3:
                if (vw, vh) == (W, H):
                    last = (bytes(fb), bytes(pal))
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
    return last


def run_b2(root, binary, work, scen_name, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen["mods"])
    log_path = os.path.join(game, "live.log")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    log = open(log_path, "w")
    proc = subprocess.Popen(["stdbuf", "-o0", "-e0", binary, game,
                             "--tick-ms", "5"],
                            stdout=log, stderr=subprocess.STDOUT,
                            env=env, cwd=root)
    seq = [0]
    stream = None
    settled = {}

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

    def wait(marker, timeout, since=0):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text()[since:]:
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def snap(name):
        emit(3, bytes([3]) + struct.pack("<HH", 1, 8))
        time.sleep(0.5)
        path = os.path.join(game, f"snap-{name}.bin")
        shutil.copyfile(os.path.join(game, "OUTPUT.BIN"), path)
        settled[name] = decode_b2_snapshot(root, path)

    def click(x, y, btn=0, count=1):
        # B1 needs click trains (sshot calibration); B2 is
        # deterministic -- a second press would toggle strip pages
        # and re-fire modal-open clicks.  Exactly one press.
        for _ in range(1):
            emit(3, bytes([3]) + struct.pack("<HH", x, y))
            time.sleep(0.4)
            emit(3, bytes([2, btn, 1]))
            time.sleep(0.01)
            emit(3, bytes([2, btn, 0]))
            time.sleep(0.4)

    ok = True
    try:
        ok = wait("play: intro start", 30)
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0])); emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):
            key(0x01, 0x1B); time.sleep(0.4); key(0x1E, 0x41)
            if wait("play: roster start", 3):
                break
        else:
            ok = check(False, f"B2 {scen_name} roster open", "ESC/A loop")
        if ok:
            time.sleep(1.5)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
                key(scan, asc); time.sleep(0.8)
            for _ in range(4):
                key(0x20, 0x44); time.sleep(1.5)
                if text().count("play: roster start") <= \
                        text().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text(),
                       f"B2 {scen_name} roster assigned", "party 6 7 8 0")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, f"B2 {scen_name} pre-game menu", "E loop")
        if ok:
            key(0x26, 0x4C); time.sleep(1.5)
            key(0x02, 0x31); time.sleep(1.5)
            key(0x1C, 0x0D)
            ok = wait("play: ingamemenu done continue", 20) and \
                wait("play: explore start", 30)
            check(ok, f"B2 {scen_name} load+explore", f"ok={ok}")
        if ok:
            time.sleep(1.5)
            snap("explore")
            for step_name, ops, _cmp in scen["steps"]:
                if step_name == "idle":
                    time.sleep(4)
                for op in ops:
                    if op[0] == "key":
                        key(op[1], op[2]); time.sleep(0.5)
                    elif op[0] == "type":
                        for ch in op[1]:
                            key(SCAN[ch], ord(ch)); time.sleep(0.15)
                    elif op[0] == "click":
                        click(op[1], op[2], op[3], op[4])
                    else:
                        raise ValueError(op)
                time.sleep(1.2)
                snap(step_name)
            # Menu save: D S 1 Return Return, then ESC back to explore.
            mark = len(text())
            key(0x20, 0x44)
            ok = wait("play: ingamemenu start", 15, mark)
            check(ok, f"B2 {scen_name} save menu open", f"ok={ok}")
            if ok:
                time.sleep(1)
                key(0x1F, 0x53); time.sleep(1)
                key(0x02, 0x31); time.sleep(1)
                key(0x1C, 0x0D); time.sleep(1.5)
                key(0x1C, 0x0D); time.sleep(1.5)
                key(0x01, 0x1B); time.sleep(1.5)
    except (BrokenPipeError, OSError) as exc:
        check(False, f"B2 {scen_name} run", f"io error {exc}")
        ok = False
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
    return settled if ok else {}


def region_diff(a, b, rect, exclude=()):
    x0, y0, w, h = rect
    total = 0
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            if any(ex0 <= x < ex0 + ew and ey0 <= y < ey0 + eh
                   for ex0, ey0, ew, eh in exclude):
                continue
            if a[y * W + x] != b[y * W + x]:
                total += 1
    return total


# Per-scenario masked rects (documented known paint-layer gaps that
# are not transport behaviour).  The quick-access pane in
# password-door-item was masked here while B2's embark gather ran
# before panel_paint registration (chapter logo instead of the
# fn_1755C quick frame/icons, 1505 px); with registration before
# embark and the fn_19E12 mode-1 shade-mapped panel blits it now
# compares unmasked -- see quickpane_compare.py, which also covers
# the lore-quick explore baseline and the formal panel.
MASK_RECTS = {}


LINK_FULL = {("transfer-plain8000", "search"), ("transfer-flag0", "search"),
             ("transfer-flag1000", "search"),
             ("transfer-password-known", "search"),
             ("ride-esc", "esc"), ("ride-travel", "travel"),
             ("ride-scene-gates", "esc")}


def compare_step(scen_name, step_name, mode, prev_b1, prev_b2, b1, b2):
    if b1 is None or b2 is None:
        check(False, f"{scen_name}:{step_name} presents exist",
              f"B1={b1 is not None} B2={b2 is not None}")
        return
    fb1, pal1 = b1
    fb2, pal2 = b2
    exclude = MASK_RECTS.get(scen_name, ())
    if mode == "full":
        # The mouse sprite/position is device state (B1 parks at
        # (0,0) with cursor pic 15 in the modal; B2 parks at (1,8)
        # with the arrow), so the top-left cursor box is masked.
        # Palette entries 208-255 are the sky/water animation range
        # (scene-tick drift, cf. stairs gate); 0-207 must match.
        def in_mask(x, y):
            return x < 20 and y < 28

        d = sum(1 for y in range(H) for x in range(W)
                if not in_mask(x, y) and fb1[y * W + x] != fb2[y * W + x])
        dp = sum(1 for a, b in zip(pal1[:208 * 3], pal2[:208 * 3])
                 if a != b)
        check(d == 0 and dp == 0, f"{scen_name}:{step_name} full present+pal",
              f"fb_diff={d} (cursor box masked) pal0-207_diff={dp}")
    elif mode == "same":
        d1 = sum(region_diff(fb1, prev_b1[0], r) for r in UI) \
            if prev_b1 else -1
        d2 = sum(region_diff(fb2, prev_b2[0], r) for r in UI) \
            if prev_b2 else -1
        check(d1 == 0, f"{scen_name}:{step_name} B1 silent (link)",
              f"ui_diff_vs_prev={d1}")
        check(d2 == 0, f"{scen_name}:{step_name} B2 silent",
              f"ui_diff_vs_prev={d2}")
        d = sum(region_diff(fb1, fb2, r, exclude) for r in UI)
        check(d == 0, f"{scen_name}:{step_name} UI equal", f"ui_diff={d}")
    else:  # ui
        d = sum(region_diff(fb1, fb2, r, exclude) for r in UI)
        check(d == 0, f"{scen_name}:{step_name} UI equal", f"ui_diff={d}")
    # Link check: non-silent steps must change this side's UI/full.
    # Idle day-reset steps carry no input by design (the save fields
    # are the assertion there).
    if mode in ("full", "ui") and step_name != "idle":
        rects = [(0, 0, W, H)] if mode == "full" else UI
        for side, prev, cur in (("B1", prev_b1, b1), ("B2", prev_b2, b2)):
            if prev is None:
                continue
            d = sum(region_diff(cur[0], prev[0], r) for r in rects)
            if d == 0 and (scen_name, step_name) in LINK_FULL:
                # A plain transfer may leave every UI region identical
                # (same compass/clock); the scene change is the link.
                d = sum(1 for a, b in zip(cur[0], prev[0]) if a != b)
            check(d > 0, f"{scen_name}:{step_name} {side} link landed",
                  f"diff_vs_prev={d}")


def compare_save(scen_name, scen, f1, f2):
    def both(label, getter):
        v1, v2 = getter(f1), getter(f2)
        check(v1 == v2, f"{scen_name} save {label} B1==B2",
              f"B1={v1} B2={v2}")
        return v1

    both("x", lambda f: f["x"]); both("y", lambda f: f["y"])
    both("facing", lambda f: f["facing"]); both("tf", lambda f: f["tf"])
    both("music", lambda f: f["music"])
    both("hdr54", lambda f: f["hdr54"])
    both("explore_flags", lambda f: f["explore_flags"])
    both("date", lambda f: (f["day"], f["month"], f["year"]))
    both("assigned", lambda f: f["assigned"])
    both("equip_counts", lambda f: f["equip_counts"])
    both("pool", lambda f: f["pool"])
    both("quest", lambda f: f["quest"])
    for slot in (1, 6, 7, 8, 9):
        both(f"transport slot{slot}",
             lambda f, s=slot: f["transport"][s])
    # Pack ids only: the lit-timer count burns with wall/guest time.
    both("pack1 ids", lambda f: [i for i, _c in f["pack1"]])
    s1, s2 = f1["scene"], f2["scene"]
    if "scene_lt" in scen["expect"]:
        check(0 < s1 < scen["expect"]["scene_lt"] and
              0 < s2 < scen["expect"]["scene_lt"],
              f"{scen_name} save scene wrapped+advanced small",
              f"B1 scene={s1} B2 scene={s2}")
    check(s1 != 0x5A0 and s2 != 0x5A0, f"{scen_name} save scene moved",
          f"B1={s1} B2={s2}")
    # Expected values (both sides must land the scenario outcome).
    exp = scen["expect"]
    for side, f in (("B1", f1), ("B2", f2)):
        if "x" in exp:
            check(f["x"] == exp["x"] and f["y"] == exp["y"],
                  f"{scen_name} save {side} pos==expect",
                  f"pos=({f['x']},{f['y']}) want=({exp['x']},{exp['y']})")
        if "facing" in exp:
            check(f["facing"] == exp["facing"],
                  f"{scen_name} save {side} facing==expect",
                  f"{f['facing']:#x} want {exp['facing']:#x}")
        if "tf" in exp:
            check(f["tf"] == exp["tf"], f"{scen_name} save {side} tf==expect",
                  f"{f['tf']:#x} want {exp['tf']:#x}")
        if "music" in exp:
            check(f["music"] == exp["music"],
                  f"{scen_name} save {side} music==expect",
                  f"{f['music']} want {exp['music']}")
        if "date" in exp:
            got = (f["day"], f["month"], f["year"])
            check(got == exp["date"], f"{scen_name} save {side} date==expect",
                  f"{got} want {exp['date']}")
        for word, bits in exp.get("quest", {}).items():
            check(f["quest"][word] & bits == bits,
                  f"{scen_name} save {side} quest[{word}]&{bits:#x}",
                  f"word={f['quest'][word]:#x}")
        for key, bit in (("quest7_bit1", (7, 0x0002)),
                         ("quest3_bit12", (3, 0x1000))):
            if key in exp:
                check(bool(f["quest"][bit[0]] & bit[1]) == bool(exp[key]),
                      f"{scen_name} save {side} {key}",
                      f"word={f['quest'][bit[0]]:#x}")
        for slot in (1, 6, 7, 8, 9):
            key = f"transport{slot}"
            if key in exp:
                check(f["transport"][slot] == exp[key],
                      f"{scen_name} save {side} {key}==expect",
                      f"{f['transport'][slot]} want {exp[key]}")
        if "equip_counts" in exp:
            check(f["equip_counts"] == exp["equip_counts"],
                  f"{scen_name} save {side} equip_counts==expect",
                  f"{f['equip_counts']} want {exp['equip_counts']}")
        if "hdr54" in exp:
            check(f["hdr54"] == exp["hdr54"],
                  f"{scen_name} save {side} hdr54==expect",
                  f"{f['hdr54']} want {exp['hdr54']}")
        if "pack1_0" in exp:
            check(f["pack1"][0][0] == exp["pack1_0"] and f["pack1"][0][1] > 0,
                  f"{scen_name} save {side} pack1[0] lit (no toll)",
                  f"{f['pack1'][0]} want id {exp['pack1_0']}")
        for (vx, vy) in exp.get("visited", []):
            check(f["_visited"](vx, vy),
                  f"{scen_name} save {side} visited({vx},{vy})",
                  "bit clear")
    raw1, raw2 = f1["_raw"], f2["_raw"]
    if len(raw1) == len(raw2):
        diffs = [i for i in range(len(raw1)) if raw1[i] != raw2[i]]
        print(f"  save bytes: {len(diffs)} differing bytes "
              f"(scene/timer/visited timing drift; named fields above "
              f"are asserted). first offsets: "
              f"{[hex(i) for i in diffs[:12]]}", flush=True)


def run_scenario(root, b1_bin, b2_bin, work_root, name):
    scen = SCENARIOS[name]
    work = os.path.join(work_root, name)
    os.makedirs(work)
    print(f"=== {name} ===", flush=True)
    b1 = run_b1(root, b1_bin, os.path.join(work, "b1"), name, scen)
    b2 = run_b2(root, b2_bin, os.path.join(work, "b2"), name, scen)
    prev1 = prev2 = None
    # Baseline explore present first.
    compare_step(name, "explore", "ui", None, None,
                 b1.get("explore"), b2.get("explore"))
    prev1, prev2 = b1.get("explore"), b2.get("explore")
    for step_name, _ops, mode in scen["steps"]:
        compare_step(name, step_name, mode, prev1, prev2,
                     b1.get(step_name), b2.get(step_name))
        prev1 = b1.get(step_name, prev1)
        prev2 = b2.get(step_name, prev2)
    for side in ("b1", "b2"):
        path = os.path.join(work, side, "game", "SAVGAME1")
        if not os.path.exists(path) or \
                open(path, "rb").read() == \
                open(os.path.join(root, "tests/data/m5-room-curgame"),
                     "rb").read():
            check(False, f"{name} {side} SAVGAME1 written by menu save",
                  f"{path} unchanged/missing")
            return
    f1 = save_fields(os.path.join(work, "b1", "game", "SAVGAME1"))
    f2 = save_fields(os.path.join(work, "b2", "game", "SAVGAME1"))
    compare_save(name, scen, f1, f2)


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 transport gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-transport)")
    ap.add_argument("--only", action="append",
                    help="scenario name (repeatable; default all)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"transport_compare: {label} missing: {path}")
    names = args.only or list(SCENARIOS)
    for name in names:
        if name not in SCENARIOS:
            raise SystemExit(f"transport_compare: unknown scenario {name}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-transport")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    print(f"B1 oracle: {b1_bin}\nB2 candidate: {b2_bin}", flush=True)
    for name in names:
        run_scenario(root, b1_bin, b2_bin, run_dir, name)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: settled presents (full fb+pal for the ride modal, UI "
          "regions elsewhere), menu-save fields (pos/facing/tf/music/"
          "date/quest/transport counters/equip counts/pool/pack/"
          "assigned/visited). Scene clock value is bounded, not "
          "compared (asynchronous). No shipped destination carries "
          "the 0x4000 timer/toll leg (DGROUP D46D verified), so that "
          "leg is covered only by the no-toll preset assertion.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
