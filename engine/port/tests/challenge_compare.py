#!/usr/bin/env python3
"""Paired executable-B1 vs B2 dialogue price-arm gate (scratch, detached).

Same harness as dialogue_compare.py (doctored m5-room-curgame saves,
B1 = build/c/yt2game oracle only, B2 = candidate yt2p-play, per-step
modal presents + post-explore SFX + SAVGAME1 field comparison), for
the price arms that gate did not drive live: skill-challenge
(fn_0BCB3, shipped NPC 12), skill-buy (fn_0BF67; no shipped entry
record exists, so NPC 12's two type words are patched identically on
both sides), transport buy/sell (fn_0C64F, shipped NPC 18), the
object-modal dialogue arms (fn_0CCB9/fn_0AFBE: NPC 20 OPEN CHEST
loot take and BUY SCROLLS shop-stock buy), and the pack
enhance/repair topics (keyword flags 0x100/0x40 opening the pack
SPACEBAR modes at NPC 9 ENHANCE and NPC 18 REPAIR).

Both engines run from the same doctored save (pattern:
stairs_compare.py; fixture tests/data/m5-room-curgame patched per
scenario: player cell/facing/scene, assigned roster 1/6/7/8, quest
bits, BCD purse, speaker level/XP/HP/status/pack) and the same
key/click step script:

- B1-C (build/c/yt2game, oracle only): --link --input-script with
  guest-tick keys (ESC/L/1/Return load, mouse parked at 0,0, then the
  scenario steps every 400 ticks), --present-dir frames with a
  --present-log (frame index, guest tick), --audio-log P-lines
  (timestamp high word = guest tick).  Per-step snapshot = last
  present before the next step's tick.
- B2 (candidate yt2p-play): folder link (INPUT.BIN/OUTPUT.BIN),
  stairs_compare bootstrap (roster 6/7/8, E, L/1/Return load), mouse
  parked, then the same steps with a settle sleep each; per-step
  snapshot = last present at or before the OUTPUT.BIN byte offset
  recorded after the step's sleep.  OUTPUT is decoded once with
  record offsets (timed YT2B container).

Comparison per step: framebuffer pixels in the dialogue modal rect
(inset 2px to x17-223, y32-125: the frame-edge corners and the
row-125 transparent-gap row show the retained room strip at
differing animation phases), the side-panel receipt strip
(x236-320, y92-126), and palette entries 0-207
(208-255 rotate).  Bonus-screen steps use the same inset rects
(the sheet's retained-room edge strips animate by phase).
Close steps assert the modal frame was left on both sides (the
explore room behind it animates on guest clocks); menu-save tail
steps are informational only, their assertion is the saved fields.
SFX ids after explore
start are compared as subsequences (expected-present required,
expected-absent forbidden).  Finally both SAVGAME1 files (written
by the shared D/S/1/LIVE/ENTER menu-save tail) are compared field
by field: quest words, purse BCD, assigned/active, facing/position,
and every populated roster slot's level/XP/status/ready/class,
current+maximum stat blocks, skill flags, icon_sel, transports,
spellbook, pack and equipment.  Date/scene/music words are not
compared (clock pacing differs by design).  Per-scenario absolute
expectations are also asserted on both saves.

Scenarios: challenge ok / stat fail / gold fail+decline, skill-buy
ok (bonus spend) / gold fail+decline / already-known (synthetic
WORLD type patches on NPC 12), transport buy ok / gold fail /
already-owned and sell ok (NPC 18, shipped), object chest ore take
and shop-stock buy (NPC 20, shipped), pack enhance ok / poor and
pack repair ok (NPC 9 / NPC 18, shipped items staged in slot 1's
pack).  Per-step compare rects: dialogue modal (default), pack
panes + side receipt ("pack"), chest loot strip ("chest"), bonus
screen ("bonus").

    python3 engine/port/tests/challenge_compare.py [--only NAME]...
        [--b1 BIN] [--b2 BIN] [--work DIR]

Timeouts are failures, never passes.  Work defaults to a fresh
unique subdir of build/runs/port-challenge; nothing is deleted.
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
            raise SystemExit("challenge_compare: repo root not found")
        cur = os.path.dirname(cur)


# ---------------------------------------------------------------- save

def bcd_bytes(value):
    pairs = [(value // 10 ** 6) % 100, (value // 10 ** 4) % 100,
             (value // 100) % 100, value % 100]
    return bytes(((p // 10) << 4) | (p % 10) for p in pairs)


def bcd_value(raw):
    v = 0
    for b in raw:
        v = v * 100 + (b >> 4) * 10 + (b & 15)
    return v


def quest_set(data, flags, flag):
    word = (flag - 1) // 16
    bit = 0x8000 >> ((flag - 1) % 16)
    off = 0xD2 + word * 2
    cur = struct.unpack_from("<H", data, off)[0] | bit | flags
    struct.pack_into("<H", data, off, cur)


def stage(root, game, spec):
    os.makedirs(game, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    world = bytearray(open(os.path.join(ref, "WORLD.DAT"), "rb").read())
    # Synthetic pay-arm scenarios: patch one keyword type word
    # (NPC 13 PAY 5,000: kwstart 122, record 5 -> index 4; type +0x10).
    if spec.get("world_pay_type") is not None:
        at = 0x168F92 + (122 + 4) * 58 + 0x10
        struct.pack_into("<H", world, at, spec["world_pay_type"])
    # Generic synthetic WORLD u16 patches (offset, value), identical
    # on both sides (skill-buy scenarios: NPC 12 records 1/2 types).
    for at, value in spec.get("world_patches", ()):
        struct.pack_into("<H", world, at, value)
    open(os.path.join(game, "WORLD.DAT"), "wb").write(world)
    shutil.copyfile(os.path.join(ref, "PICTURES.VGA"),
                    os.path.join(game, "PICTURES.VGA"))
    data = bytearray(open(os.path.join(root, "tests/data/m5-room-curgame"),
                          "rb").read())

    def put(off, v):
        struct.pack_into("<H", data, off, v)

    x, y, facing = spec["pos"]
    put(0x96, facing); put(0x98, x); put(0x9A, y); put(0xA2, 0x1A4)
    for i, slot in enumerate((1, 6, 7, 8)):
        put(0x1EC + i * 2, slot)
    if spec.get("active0"):
        put(0xA4, spec["active0"])
    for flag in spec.get("quest", ()):
        quest_set(data, 0, flag)
    purse = spec.get("purse", {})
    for name, off in (("gold", 0xB4), ("ore", 0xB8), ("nuore", 0xBC)):
        if name in purse:
            data[off:off + 4] = bcd_bytes(purse[name])
    for slot, patch in spec.get("slots", {}).items():
        base = 0x1F4 + (slot - 1) * 0x1F4
        if "level" in patch:
            put(base + 0x16, patch["level"])
        if patch.get("xp_max"):
            data[base + 0x18:base + 0x1C] = b"\x99\x99\x99\x99"
        if "xp" in patch:
            data[base + 0x18:base + 0x1C] = patch["xp"]
        if "status" in patch:
            put(base + 0x1C, patch["status"])
        if "class" in patch:
            put(base + 0x0E, patch["class"])
        if "hp_cur" in patch:
            put(base + 0x52, patch["hp_cur"])
        if "hp_max" in patch:
            put(base + 0x92, patch["hp_max"])
        if "mp_cur" in patch:
            put(base + 0x54, patch["mp_cur"])
        if "mp_max" in patch:
            put(base + 0x94, patch["mp_max"])
        # Stat blocks by 27-stat order (attrs, combat, skills):
        # cur at +0x3C, max at +0x7C; skillflags at +0x10C (word
        # values as stored); icon_sel +0xB4, transports +0xB6.
        for idx, v in patch.get("stat_cur", {}).items():
            put(base + 0x3C + idx * 2, v)
        for idx, v in patch.get("stat_max", {}).items():
            put(base + 0x7C + idx * 2, v)
        for word, v in patch.get("skillflags", {}).items():
            put(base + 0x10C + word * 2, v)
        if "icon_sel" in patch:
            put(base + 0xB4, patch["icon_sel"])
        for i, v in enumerate(patch.get("transports", ())):
            put(base + 0xB6 + i * 2, v)
        for i, (item, count) in enumerate(patch.get("pack", ())):
            put(base + 0x11A + i * 4, item)
            put(base + 0x11A + i * 4 + 2, count)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    return data


SLOT_BASE = 0x1F4
SLOT_SIZE = 0x1F4


def parse_save(path):
    d = open(path, "rb").read()
    u16 = lambda off: struct.unpack_from("<H", d, off)[0]
    out = {
        "name": d[:24].split(b"\x00")[0],
        "quest": [u16(0xD2 + i * 2) for i in range(36)],
        "gold": bcd_value(d[0xB4:0xB8]),
        "ore": bcd_value(d[0xB8:0xBC]),
        "nuore": bcd_value(d[0xBC:0xC0]),
        "facing": u16(0x96), "x": u16(0x98), "y": u16(0x9A),
        "assigned": [u16(0x1EC + i * 2) for i in range(4)],
        "active": [u16(0xA4 + i * 2) for i in range(4)],
        # Chest taken-mask bytes (index = chest record - 1).
        "taken": d[0xFA6C:0xFA6C + 600],
        "slots": {},
    }
    for slot in range(1, 10):
        base = SLOT_BASE + (slot - 1) * SLOT_SIZE
        if not d[base]:
            continue
        out["slots"][slot] = {
            "name": d[base:base + 14].split(b"\x00")[0],
            "class": u16(base + 0x0E), "level": u16(base + 0x16),
            "xp": d[base + 0x18:base + 0x1C].hex(),
            "status": u16(base + 0x1C), "ready": u16(base + 0x1E),
            "cur": [u16(base + 0x3C + i * 2) for i in range(32)],
            "max": [u16(base + 0x7C + i * 2) for i in range(32)],
            "icon": u16(base + 0xB4),
            "transports": [u16(base + 0xB6 + i * 2) for i in range(4)],
            "spellbook": [u16(base + 0xCA + i * 2) for i in range(7)],
            "skillflags": [u16(base + 0x10C + i * 2) for i in range(7)],
            "weight": u16(base + 0x118),
            "pack": [(u16(base + 0x11A + i * 4),
                      u16(base + 0x11A + i * 4 + 2)) for i in range(8)],
            "equip": [(u16(base + 0x13A + i * 4),
                       u16(base + 0x13A + i * 4 + 2)) for i in range(6)],
        }
    return out


def quest_has(save, flag):
    word = (flag - 1) // 16
    return bool(save["quest"][word] & (0x8000 >> ((flag - 1) % 16)))


def slot_stat(save, slot, block, index):
    """Stat word by B2 stat order: attrs 0-5, combat 6-13, skills 14-26."""
    return save["slots"][slot][block][index]


# ------------------------------------------------------------- step DSL
# step = (kind, args, label) kinds: key(scan,asc) click(x,y,btn) text(s)
ESC = (0x01, 0x1B)
ENTER = (0x1C, 0x0D)
SPACE = (0x39, 0x20)

SCAN = {}
for _i, _c in enumerate("1234567890"):
    SCAN[_c] = (0x02 + _i, ord(_c))
for _s, _c in ((0x10, "Q"), (0x11, "W"), (0x12, "E"), (0x13, "R"),
               (0x14, "T"), (0x15, "Y"), (0x16, "U"), (0x17, "I"),
               (0x18, "O"), (0x19, "P"), (0x1E, "A"), (0x1F, "S"),
               (0x20, "D"), (0x21, "F"), (0x22, "G"), (0x23, "H"),
               (0x24, "J"), (0x25, "K"), (0x26, "L"), (0x2C, "Z"),
               (0x2D, "X"), (0x2E, "C"), (0x2F, "V"), (0x2A, "B"),
               (0x32, "M"), (0x33, "N")):
    SCAN[_c] = (_s, ord(_c))
SCAN[" "] = SPACE


def key(code, label):
    if code == "ESC":
        scan, asc = ESC
    elif code == "ENTER":
        scan, asc = ENTER
    elif code == "SPACE":
        scan, asc = SPACE
    else:
        scan, asc = SCAN[code]
    return ("key", (scan, asc), label)


def click(x, y, right, label):
    return ("click", (x, y, 2 if right else 0), label)


def text(s, label):
    return ("text", s, label)


def expand_steps(steps):
    """Flatten text steps into per-char key steps (labelled once)."""
    out = []
    for kind, args, label in steps:
        if kind == "text":
            for i, ch in enumerate(args):
                scan, asc = SCAN[ch.upper()] if ch.isalpha() else SCAN[ch]
                out.append(("key", (scan, asc),
                            f"{label}[{i}]" if len(args) > 1 else label))
        else:
            out.append((kind, args, label))
    return out


SAVE_TAIL = [key("D", "menu D"), key("S", "save S"), key("1", "slot1"),
             text("LIVE", "name"), key("ENTER", "name enter"),
             key("ENTER", "save enter")]

WEST = 0x2000

SKILL_SYNTH_PATCHES = [
    # NPC 12 (kwstart 117): record 1 type 0x0800 -> 0x0400 (skill
    # arm entry), record 2 type 0x0400 -> 0x0200 (price record).
    (0x168F92 + 117 * 58 + 0x10, 0x0400),
    (0x168F92 + 118 * 58 + 0x10, 0x0200),
]

# Stat index 6 = projectile accuracy (challenge threshold stat for
# NPC 12: grant_offset 136 = maximum block index 6, threshold 70).
SCENARIOS = [
    dict(name="challenge-ok", pos=(116, 68, WEST), purse={"gold": 5000},
         slots={1: {"stat_cur": {6: 80}, "stat_max": {6: 80}}},
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("1", "try-price"), key("1", "accept"),
                key("SPACE", "result-dismiss"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("skill1-set",
                  lambda s: s["slots"][1]["skillflags"][0] == 0x8000),
                 ("gold7000", lambda s: s["gold"] == 7000)],
         sfx_present=[7], sfx_absent=[]),
    dict(name="challenge-statfail", pos=(116, 68, WEST),
         purse={"gold": 5000},
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("1", "try-price"), key("1", "accept"),
                key("SPACE", "result-dismiss"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("skill1-clear",
                  lambda s: s["slots"][1]["skillflags"][0] == 0),
                 ("gold4000", lambda s: s["gold"] == 4000)],
         sfx_present=[3], sfx_absent=[7]),
    dict(name="challenge-goldfail-decline", pos=(116, 68, WEST),
         purse={"gold": 500},
         slots={1: {"stat_cur": {6: 80}, "stat_max": {6: 80}}},
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("1", "try-price"), key("1", "accept-fail"),
                key("2", "decline"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("skill1-clear",
                  lambda s: s["slots"][1]["skillflags"][0] == 0),
                 ("gold500", lambda s: s["gold"] == 500)],
         sfx_present=[], sfx_absent=[7]),
    dict(name="skill-ok", pos=(116, 68, WEST), purse={"gold": 9999},
         world_patches=SKILL_SYNTH_PATCHES,
         step_modes={"buy": "bonus"},
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("1", "learn-price"), key("1", "buy"),
                click(39, 39, False, "bonus-str1"),
                click(39, 39, False, "bonus-str2"),
                click(39, 39, False, "bonus-str3"),
                click(39, 39, False, "bonus-str4"),
                click(39, 39, False, "bonus-str5"),
                click(39, 39, False, "bonus-str6"),
                click(39, 39, False, "bonus-str-extra1"),
                click(39, 39, False, "bonus-str-extra2"),
                click(39, 39, False, "bonus-str-extra3"),
                click(39, 39, False, "bonus-str-extra4"),
                key("ESC", "bonus-close"),
                key("ESC", "finished"), key("SPACE", "close")],
         # The pool is the header multiplier (3, loc_0C010 sets
         # v_0B28 from header+0x18), so STR 50+3=53 on both engines.
         expect=[("skill1-set",
                  lambda s: s["slots"][1]["skillflags"][0] == 0x8000),
                 ("gold6999", lambda s: s["gold"] == 6999),
                 ("str-max53", lambda s: slot_stat(s, 1, "max", 0) == 53),
                 ("str-cur53", lambda s: slot_stat(s, 1, "cur", 0) == 53)],
         sfx_present=[], sfx_absent=[]),
    dict(name="skill-goldfail", pos=(116, 68, WEST),
         purse={"gold": 2999}, world_patches=SKILL_SYNTH_PATCHES,
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("1", "learn-price"), key("1", "buy-fail"),
                key("2", "decline"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("skill1-clear",
                  lambda s: s["slots"][1]["skillflags"][0] == 0),
                 ("gold2999", lambda s: s["gold"] == 2999)],
         sfx_present=[], sfx_absent=[]),
    dict(name="skill-known", pos=(116, 68, WEST), purse={"gold": 9999},
         world_patches=SKILL_SYNTH_PATCHES,
         slots={1: {"skillflags": {0: 0x8000}}},
         steps=[key("SPACE", "open"), key("SPACE", "finish-arm"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("skill1-set",
                  lambda s: s["slots"][1]["skillflags"][0] == 0x8000),
                 ("gold9999", lambda s: s["gold"] == 9999)],
         sfx_present=[], sfx_absent=[]),
    dict(name="transport-buy-ok", pos=(45, 63, WEST),
         purse={"gold": 20000},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("2", "buy-pegasus"), key("1", "buy-now"),
                key("ESC", "finished"), key("ESC", "done"),
                key("SPACE", "close")],
         expect=[("icon8000",
                  lambda s: s["slots"][1]["icon"] == 0x8000),
                 ("gold10000", lambda s: s["gold"] == 10000),
                 ("transp0-zero",
                  lambda s: s["slots"][1]["transports"][0] == 0)],
         sfx_present=[], sfx_absent=[]),
    dict(name="transport-buy-goldfail", pos=(45, 63, WEST),
         purse={"gold": 5000},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("2", "buy-pegasus"), key("1", "buy-now-fail"),
                key("ESC", "finished"), key("ESC", "done"),
                key("SPACE", "close")],
         expect=[("icon0", lambda s: s["slots"][1]["icon"] == 0),
                 ("gold5000", lambda s: s["gold"] == 5000)],
         sfx_present=[], sfx_absent=[]),
    dict(name="transport-buy-owned", pos=(45, 63, WEST),
         purse={"gold": 20000},
         slots={1: {"icon_sel": 0x8000, "transports": [3, 0, 0, 0]}},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("2", "buy-pegasus"), key("1", "buy-now-owned"),
                key("ESC", "finished"), key("ESC", "done"),
                key("SPACE", "close")],
         expect=[("icon8000", lambda s: s["slots"][1]["icon"] == 0x8000),
                 ("gold20000", lambda s: s["gold"] == 20000),
                 ("transp0-3",
                  lambda s: s["slots"][1]["transports"][0] == 3)],
         sfx_present=[], sfx_absent=[]),
    dict(name="transport-sell-ok", pos=(45, 63, WEST),
         purse={"gold": 1000},
         slots={1: {"icon_sel": 0x8000, "transports": [3, 0, 0, 0]}},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("3", "sell-entry"), key("1", "sell-pegasus"),
                key("1", "sell-it-now"), key("1", "done-selling"),
                key("ESC", "done"), key("SPACE", "close")],
         expect=[("icon0", lambda s: s["slots"][1]["icon"] == 0),
                 ("gold6000", lambda s: s["gold"] == 6000),
                 ("transp0-3",
                  lambda s: s["slots"][1]["transports"][0] == 3)],
         sfx_present=[7], sfx_absent=[]),
    # NPC 20 topics after INVENTORY (3): PAY 6,000 (3) pays and
    # reveals OPEN CHEST (3) in its place; BYE is topic 4.  SPACE
    # closes the chest modal back to the topics page.
    dict(name="object-chest-ore", pos=(74, 43, WEST), quest=[31],
         purse={"gold": 10000},
         step_modes={"open-chest": "chest", "ore-take": "chest"},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("3", "inventory"), key("3", "pay6000"),
                key("3", "open-chest"),
                click(249, 168, False, "ore-take"),
                key("SPACE", "chest-close"),
                key("4", "bye"), key("SPACE", "close")],
         expect=[("quest103", lambda s: quest_has(s, 103)),
                 ("gold4000", lambda s: s["gold"] == 4000),
                 ("ore50", lambda s: s["ore"] == 50),
                 ("taken471-ore",
                  lambda s: s["taken"][471] == 0x80)],
         sfx_present=[7], sfx_absent=[]),
    dict(name="object-shop-buy", pos=(74, 43, WEST), quest=[31], active0=1,
         purse={"gold": 1000},
         step_modes={"buy-scrolls": "chest", "stock-buy": "chest",
                     "stock-buy2": "chest"},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("1", "buy-scrolls"),
                click(249, 168, False, "stock-buy"),
                click(249, 168, False, "stock-buy2"),
                key("SPACE", "shop-close"),
                key("ESC", "bye"), key("SPACE", "close")],
         # Click 1 buys the scroll (982); click 2 on the same cell
         # drops it back (sell-back), netting the purse unchanged.
         expect=[("gold1000", lambda s: s["gold"] == 1000),
                 ("taken470-clear", lambda s: s["taken"][470] == 0)],
         sfx_present=[], sfx_absent=[]),
    # After a dialogue pack mode B1's explore menu key stays dead
    # (frames show the tail keys acting as explore keys), so B1's
    # SAVGAME1 keeps the doctored party name; the step frames are
    # the B1 evidence and only B2's saved fields are asserted.
    dict(name="pack-enhance-ok", pos=(168, 28, WEST),
         b1_tail_may_fail=True,
         purse={"gold": 1000},
         slots={1: {"pack": [(412, 1)]}},
         step_modes={"enhance-topic": "pack", "pack-pick": "pack",
                     "pack-space": "pack"},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("1", "enhance-topic"),
                click(10, 10, False, "pack-pick"),
                key("SPACE", "pack-space"),
                key("P", "pack-close"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("gold966", lambda s: s["gold"] == 966),
                 ("pack413",
                  lambda s: s["slots"][1]["pack"][0] == (413, 1))],
         sfx_present=[], sfx_absent=[]),
    dict(name="pack-enhance-poor", pos=(168, 28, WEST),
         b1_tail_may_fail=True,
         purse={"gold": 10},
         slots={1: {"pack": [(412, 1)]}},
         step_modes={"enhance-topic": "pack", "pack-pick": "pack",
                     "pack-space": "pack"},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("1", "enhance-topic"),
                click(10, 10, False, "pack-pick"),
                key("SPACE", "pack-space-poor"),
                key("P", "pack-close"),
                key("ESC", "finished"), key("SPACE", "close")],
         expect=[("gold10", lambda s: s["gold"] == 10),
                 ("pack412",
                  lambda s: s["slots"][1]["pack"][0] == (412, 1))],
         sfx_present=[], sfx_absent=[]),
    dict(name="pack-repair-ok", pos=(45, 63, WEST),
         b1_tail_may_fail=True,
         purse={"gold": 1000},
         slots={1: {"pack": [(529, 530)]}},
         step_modes={"repair-topic": "pack", "pack-pick": "pack",
                     "pack-space": "pack"},
         steps=[key("SPACE", "open"), key("SPACE", "advance"),
                key("1", "repair-topic"),
                click(10, 10, False, "pack-pick"),
                key("SPACE", "pack-space"),
                key("P", "pack-close"),
                key("ESC", "done"), key("SPACE", "close")],
         expect=[("gold999", lambda s: s["gold"] == 999),
                 ("pack530-0",
                  lambda s: s["slots"][1]["pack"][0] == (530, 0))],
         sfx_present=[], sfx_absent=[]),
]


# ------------------------------------------------------------------ B1

def run_b1(root, binary, work, spec, steps):
    game = os.path.join(work, "game")
    stage(root, game, spec)
    present = os.path.join(work, "present")
    os.makedirs(present)
    events = [(300, ESC), (600, SCAN["L"]), (900, SCAN["1"]),
              (1200, ENTER)]
    first_tick = 2500
    tick = first_tick
    step_ticks = []
    lines = []
    for kind, args, _label in steps:
        step_ticks.append(tick)
        if kind == "key":
            lines.append(f"{tick} key 0x{args[0]:02X} 0x{args[1]:02X}\n")
        else:
            x, y, btn = args
            lines.append(f"{tick} abs {x} {y}\n")
            lines.append(f"{tick + 100} button {btn} 1\n")
            lines.append(f"{tick + 200} button {btn} 0\n")
        tick += 800 if kind == "click" else 400
    script = "".join(
        f"{t} key 0x{s:02X} 0x{a:02X}\n" for t, (s, a) in events) + \
        "1800 abs 0 0\n" + "".join(lines)
    script_path = os.path.join(work, "script.txt")
    open(script_path, "w").write(script)
    total = tick + 1200
    plog = os.path.join(work, "present.log")
    alog = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script_path,
           "--present-dir", present, "--present-log", plog,
           "--audio-log", alog, "--ticks", str(total),
           "--pin-dos-time", "0x1234"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=1200, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, f"{spec['name']} B1 run", "timeout")
        return None
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None and int(m.group(1)) >= tick,
          f"{spec['name']} B1 completed ticks", out.strip()[-120:])
    frames = []  # (tick, fb, pal)
    ticks_of = {}
    for line in open(plog):
        parts = line.split()
        if len(parts) >= 2:
            ticks_of[int(parts[0])] = int(parts[1])
    for idx in sorted(ticks_of):
        fb = open(os.path.join(present, f"frame_{idx:05d}.idx"),
                  "rb").read()
        pal = open(os.path.join(present, f"frame_{idx:05d}.pal"),
                   "rb").read()
        frames.append((ticks_of[idx], fb, pal))
    snaps = []
    for i, t in enumerate(step_ticks):
        nxt = step_ticks[i + 1] if i + 1 < len(step_ticks) else total + 1
        cand = [f for f in frames if f[0] < nxt]
        snaps.append(cand[-1][1:] if cand else (b"", b""))
    sfx = []
    for line in open(alog, errors="replace"):
        p = line.split()
        if len(p) == 4 and p[0] == "P":
            if (int(p[1], 16) >> 16) >= first_tick:
                sfx.append(int(p[2], 16))
    save = parse_save(os.path.join(game, "SAVGAME1"))
    return snaps, sfx, save


# ------------------------------------------------------------------ B2

TIMED_HDR = struct.Struct("<4sHHIB3x")
TIMED_EVT = struct.Struct("<II")
FRAME_HDR = struct.Struct("<HBBBBII")


class B2Decoder:
    """Incremental timed-OUTPUT decoder (presents + samples by offset)."""

    def __init__(self):
        self.fb = bytearray(W * H)
        self.pal = bytearray(768)
        self.vw = self.vh = None
        self.off = TIMED_HDR.size
        self.presents = []
        self.samples = []

    def rect_hash(self):
        # Dialogue modal + pack-pane lower area + side receipt/loot
        # strip: the regions pack/chest steps change (the original
        # dialogue-only hash never settles on those steps).
        if (self.vw, self.vh) != (W, H):
            return b""
        parts = [self.fb[y * W + 17:y * W + 223] for y in range(32, 126)]
        parts += [self.fb[y * W + 8:y * W + 232] for y in range(32, 144)]
        parts += [self.fb[y * W + 236:y * W + 320] for y in range(92, 200)]
        return hashlib.md5(b"".join(parts)).digest()

    def sync(self, data):
        fb, pal = self.fb, self.pal
        off = self.off
        while off + TIMED_EVT.size <= len(data):
            _stamp, size = TIMED_EVT.unpack_from(data, off)
            start = off + TIMED_EVT.size
            end = start + size
            if size < FRAME_HDR.size or end > len(data):
                break
            _m, _v, family, _f, codec, _s, _l = FRAME_HDR.unpack_from(
                data, start)
            body = data[start + FRAME_HDR.size:end]
            if family == 2 and body[:1] == b"\x05":
                self.samples.append(
                    (end, struct.unpack_from("<H", body, 1)[0]))
            elif family == 1 and body:
                kind = body[0]
                if kind == 0:
                    self.vw, self.vh = struct.unpack_from("<HH", body, 1)[:2]
                    fb = self.fb = bytearray(self.vw * self.vh)
                elif kind == 1 and self.vw:
                    s, c = struct.unpack_from("<HH", body, 1)
                    pal[s * 3:s * 3 + c * 3] = body[5:5 + c * 3]
                elif kind == 2 and self.vw:
                    x, y, w, h = struct.unpack_from("<HHHH", body, 1)
                    rows = body[9:9 + w * h] if codec == 0 else None
                    if rows is None:
                        rows = decode_runs(body[9:], w, h)
                        if rows is None:
                            off = end
                            continue
                        rows = b"".join(r[:w] for r in rows)
                    for r in range(h):
                        fb[(y + r) * self.vw + x:
                           (y + r) * self.vw + x + w] = \
                            rows[r * w:(r + 1) * w]
                elif kind == 3:
                    if (self.vw, self.vh) == (W, H):
                        self.presents.append((end, bytes(fb), bytes(pal)))
                elif kind == 4 and self.vw:
                    fb[:] = b"\x00" * (self.vw * self.vh)
                elif kind == 5 and self.vw:
                    vw, vh = self.vw, self.vh
                    dy = struct.unpack_from("<b", body, 1)[0]
                    if dy > 0:
                        fb[dy * vw:] = fb[:(vh - dy) * vw]
                        fb[:dy * vw] = bytes(dy * vw)
                    elif dy < 0:
                        fb[:(vh + dy) * vw] = fb[-dy * vw:]
                        fb[(vh + dy) * vw:] = bytes(-dy * vw)
            off = end
        self.off = off


def decode_b2(path):
    """Presents/samples with end offsets, from the timed OUTPUT.BIN."""
    dec = B2Decoder()
    dec.sync(open(path, "rb").read())
    return dec.presents, dec.samples


def decode_runs(data, width, height):
    root = os.path.dirname(os.path.dirname(os.path.dirname(
        os.path.dirname(os.path.abspath(__file__)))))
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    return replay.decode_runs(data, width, height)


def run_b2(root, binary, work, spec, steps):
    game = os.path.join(work, "game")
    stage(root, game, spec)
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

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                          len(payload))
        seq[0] += 1
        body = hdr + payload
        stream.write(struct.pack("<II", 1000 + seq[0], len(body)) + body)
        stream.flush()

    def key(scan, asc):
        emit(3, bytes([0, 1, scan, asc]))

    def text_log():
        try:
            return open(log_path, errors="replace").read()
        except FileNotFoundError:
            return ""

    def wait(marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text_log():
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    offsets = []
    explore_offset = 0
    ok = True
    out_path = os.path.join(game, "OUTPUT.BIN")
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
            ok = check(False, f"{spec['name']} B2 roster", "ESC/A exhausted")
        if ok:
            time.sleep(2)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
                key(scan, asc); time.sleep(1)
            for _ in range(4):
                key(0x20, 0x44); time.sleep(2)
                if text_log().count("play: roster start") <= \
                        text_log().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text_log(),
                       f"{spec['name']} B2 roster assigned", "")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, f"{spec['name']} B2 pre-game menu", "")
        if ok:
            key(0x26, 0x4C); time.sleep(2)
            key(0x02, 0x31); time.sleep(2)
            key(0x1C, 0x0D)
            ok = wait("play: explore start", 30)
            check(ok, f"{spec['name']} B2 explore", "")
        if ok:
            # Park the mouse at the corner (B1 script does the same).
            emit(3, bytes([3]) + struct.pack("<HH", 0, 0))
            time.sleep(1)
            decoder = B2Decoder()

            def sync_decoder():
                if os.path.exists(out_path):
                    decoder.sync(open(out_path, "rb").read())

            sync_decoder()
            explore_offset = decoder.off
            prev_hash = decoder.rect_hash()

            def wait_step():
                # Settle: wait for a framebuffer change after the
                # step, then 0.4s with no further fb change (idle
                # palette presents keep arriving but do not change
                # fb; explore-room animation does, which also keeps
                # this waiting until a modal freezes the frame).
                nonlocal prev_hash
                deadline = time.time() + 8
                start = time.time()
                changed = False
                last_change = start
                while time.time() < deadline:
                    sync_decoder()
                    h = decoder.rect_hash()
                    if h != prev_hash:
                        changed = True
                        last_change = time.time()
                        prev_hash = h
                    if changed and time.time() - last_change > 0.4 \
                            and time.time() - start > 0.8:
                        break
                    time.sleep(0.2)
                return decoder.off

            for kind, args, _label in steps:
                if kind == "key":
                    key(args[0], args[1])
                else:
                    x, y, btn = args
                    emit(3, bytes([3]) + struct.pack("<HH", x, y))
                    emit(3, bytes([2, btn, 1]))
                    emit(3, bytes([2, btn, 0]))
                offsets.append(wait_step())
            time.sleep(1)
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
    if not ok or not offsets:
        return None
    presents, samples = decode_b2(out_path)
    snaps = []
    for off in offsets:
        cand = [p for p in presents if p[0] <= off]
        snaps.append(cand[-1][1:] if cand else (b"", b""))
    sfx = [sid for off, sid in samples if off > explore_offset]
    save = parse_save(os.path.join(game, "SAVGAME1"))
    return snaps, sfx, save


# -------------------------------------------------------------- compare

def rect_bytes(fb, x0, y0, x1, y1):
    return b"".join(fb[y * W + x0:y * W + x1] for y in range(y0, y1))


def diff_count(a, b):
    return sum(1 for x, y in zip(a, b) if x != y)


def subseq(needle, haystack):
    it = iter(haystack)
    return all(any(x == y for y in it) for x in needle)


def compare_scenario(spec, steps, b1, b2):
    name = spec["name"]
    if b1 is None or b2 is None:
        check(False, f"{name} both sides ran", f"B1={b1 is not None} "
              f"B2={b2 is not None}")
        return
    (snap1, sfx1, save1), (snap2, sfx2, save2) = b1, b2
    modes = spec.get("step_modes", {})
    n_scenario = len(expand_steps(spec["steps"]))
    for i, (_kind, _args, label) in enumerate(steps):
        fb1, pal1 = snap1[i]
        fb2, pal2 = snap2[i]
        if len(fb1) != W * H or len(fb2) != W * H:
            check(False, f"{name} step {label} frames present",
                  f"lens {len(fb1)} {len(fb2)}")
            continue
        mode = modes.get(label, "dialogue")
        if label.startswith("bonus-") and label != "bonus-close":
            mode = "bonus"
        if mode == "bonus":
            # Same inset as the dialogue rect: the sheet panel's
            # retained-room edge strips (x<17, x>223) animate on
            # guest clocks and differ by phase, not by content.
            rects = [(17, 32, 223, 125), (236, 92, 320, 126)]
        elif mode == "pack":
            # Pack panes (opaque backdrops x8-232,y8-144) over the
            # dialogue, plus the side receipt/loot strip.  Left
            # edge inset 10: the parked cursor tip at (0,0) lands
            # on the member-1 pane corner there.
            rects = [(10, 8, 232, 144), (236, 92, 320, 200)]
        elif mode == "chest":
            rects = [(17, 32, 223, 125), (236, 92, 320, 200)]
        else:
            # Inset by 2px: the frame-edge corners show the retained
            # room strip at differing animation phases between the
            # engines (values +-1 index, timing only).  Row 125 is
            # pic3's transparent-gap row: B1 partial paints retain
            # the bonus-era room there, B2 repaints show the room
            # at a later animation phase.
            rects = [(17, 32, 223, 125), (236, 92, 320, 126)]
        d = sum(diff_count(rect_bytes(fb1, *r), rect_bytes(fb2, *r))
                for r in rects)
        pd = diff_count(pal1[:208 * 3], pal2[:208 * 3])
        if i >= n_scenario or label in (
                "bonus-str3", "bonus-str4", "bonus-str5", "bonus-str6") \
                or label.startswith("bonus-str-extra"):
            # Menu-save tail: frames are informational only (the
            # in-game menu panel and the explore room behind it
            # animate on guest clocks); the saved fields below are
            # the tail's assertion.  Late bonus-spend clicks are
            # likewise informational: the B1 input-script link
            # intermittently drops button callbacks in the bonus
            # poll loop, so per-click STR/pool digits can lag a
            # spend behind B2 (extra clicks converge the pool;
            # spend rules are unit-pinned in test_dialogue).
            print(f"INFO {name} step {label} rectdiff={d} "
                  f"pal0-207diffbytes={pd}", flush=True)
            continue
        if label == "close":
            # Dialogue closes back to the animated explore room:
            # assert the modal frame was left on both sides, not
            # pixel equality of the room (animation phase differs).
            changed = (fb1 != snap1[i - 1][0] and fb2 != snap2[i - 1][0])
            check(changed, f"{name} step {label}",
                  "modal left on both sides")
            continue
        check(d == 0 and pd == 0, f"{name} step {label}",
              f"rectdiff={d} pal0-207diffbytes={pd}")
    for label, ids in (("present", spec["sfx_present"]),
                       ("absent", spec["sfx_absent"])):
        if not ids:
            continue
        for side, sfx in (("B1", sfx1), ("B2", sfx2)):
            if label == "present":
                check(subseq(ids, sfx), f"{name} {side} sfx>{ids}",
                      f"suffix={sfx}")
            else:
                check(all(i not in sfx for i in ids),
                      f"{name} {side} sfx!{ids}", f"suffix={sfx}")
    # Save fields, side by side.
    field_diffs = []
    # Words 0-29 are quest flags 1-480 (shipped flags reach ~183).
    # Words 30+ are B1 quick-access scratch (fn_1755C purse-type
    # words in unused flag space), informational only.
    if save1["quest"][:30] != save2["quest"][:30]:
        field_diffs.append(
            f"quest B1={[hex(x) for x in save1['quest'][:30] if x]} "
            f"B2={[hex(x) for x in save2['quest'][:30] if x]}")
    print(f"INFO {name} quest words30+ B1="
          f"{[hex(x) for x in save1['quest'][30:] if x]} B2="
          f"{[hex(x) for x in save2['quest'][30:] if x]}", flush=True)
    for f in ("gold", "ore", "nuore", "facing", "x", "y", "assigned",
              "active", "name"):
        if save1[f] != save2[f]:
            field_diffs.append(f"{f} B1={save1[f]} B2={save2[f]}")
    if save1["taken"] != save2["taken"]:
        idx = [i for i in range(600)
               if save1["taken"][i] != save2["taken"][i]]
        field_diffs.append(
            f"taken idx {idx}: B1={[save1['taken'][i] for i in idx]} "
            f"B2={[save2['taken'][i] for i in idx]}")
    for slot in sorted(set(save1["slots"]) | set(save2["slots"])):
        s1, s2 = save1["slots"].get(slot), save2["slots"].get(slot)
        if s1 != s2:
            keys = [k for k in (s1 or s2) if (s1 or {}).get(k) !=
                    (s2 or {}).get(k)]
            field_diffs.append(f"slot{slot} fields {keys}: "
                               f"B1={ {k: (s1 or {}).get(k) for k in keys} } "
                               f"B2={ {k: (s2 or {}).get(k) for k in keys} }")
    # Pack-mode scenarios: B1's menu-save tail does not complete
    # after a dialogue pack mode (its SAVGAME1 keeps the doctored
    # name), so field equality and B1 expects are informational
    # there; the per-step frames above are the B1 evidence.
    b1_tail_failed = spec.get("b1_tail_may_fail") and \
        save1["name"] != b"LIVE"
    if b1_tail_failed:
        print(f"INFO {name} B1 tail did not save (name={save1['name']}); "
              f"field diffs vs stale B1 save: {field_diffs}", flush=True)
    else:
        check(not field_diffs, f"{name} save fields equal",
              "; ".join(field_diffs) or "all compared fields equal")
    for label, fn in spec["expect"]:
        if not b1_tail_failed:
            check(fn(save1), f"{name} B1 expect {label}", "")
        check(fn(save2), f"{name} B2 expect {label}", "")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 dialogue price-arm gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root")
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
            raise SystemExit(f"challenge_compare: {label} missing: {path}")
    specs = [s for s in SCENARIOS
             if not args.only or s["name"] in args.only]
    if not specs:
        raise SystemExit("challenge_compare: no scenarios selected")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-challenge")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    for spec in specs:
        steps = expand_steps(spec["steps"] + SAVE_TAIL)
        print(f"=== scenario {spec['name']} ({len(steps)} steps) ===",
              flush=True)
        b1 = run_b1(root, b1_bin, os.path.join(run_dir, spec["name"], "b1"),
                    spec, steps)
        b2 = run_b2(root, b2_bin, os.path.join(run_dir, spec["name"], "b2"),
                    spec, steps)
        compare_scenario(spec, steps, b1, b2)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
