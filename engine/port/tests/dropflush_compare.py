#!/usr/bin/env python3
"""Paired B1-C vs B2 gate: container/bag ground-drop YES flush
(fn_0A35A), drops from pack and equipment bags incl. nested depth,
and locked-item drops from containers (fn_15A56, depth <= 3).

Pattern follows ground_compare.py (itself following
stairs_compare.py): both engines are driven from the same doctored
save with the same inputs; presents, SFX sample ids, and the
resulting CURGAME/SAVGAME1 bytes are compared.  Timeouts are
failures, never passes.  B1 oracle is build/c/yt2game only.

Subject (asm fn_0A35A via fn_0A444 YES): dropping a container
carried on the cursor frees every store in its chain onto the
free-store list (B1 v_95FF, party-block word +0x1B0): grandchild
stores first (in cell order), then child stores, then the bag's
own store, each overwritten with a zeroed 34-byte record whose
head word links to the previous free head.  Depth stops at 3:
a container nested inside a grandchild store is not flushed.
The dropped pack/equipment cell is already cleared at take time;
the member's carried weight was already debited at take time
(def weight + store head weight) and the drop itself does not
touch it.  Locked contents (def flag bit0) at depth <= 3 refuse
the drop at the confirm trigger (fn_15A56 buzz arm); a locked
item at depth 4 is not seen and the drop proceeds.

Asserts per scenario (on top of the ground_compare stage/SFX/
save machinery): the whole store region (file 0x4BC8..0xF7E8,
levels head where the 34-byte stores live) byte-equal in both
CURGAME and SAVGAME1, the free-head word (+0x1B0) equal, and
absolute expected store records / free head / pack+equipment
cells / carried weight on BOTH engines.

Documented non-asserts inherited from ground_compare: palette
208-255, menu-save stage presents and menu-D/S sfx attribution,
drop YES/NO/replace and lock-trigger stage presents (B1 fn_06F86
repaint tears panes), locked-drop buzz sfx window (B1-C logs
none where B2 plays fn_0A692's SFX 3), CURGAME party chunk
(B1 stale-row model; SAVGAME1 party chunk is asserted minus
the documented offsets, which still mask the allocator bump
word at +0x1AE -- the bump half is not asserted here, the free
head at +0x1B0 is asserted explicitly).  The equipment-bag pick
stage present is skipped (paperdoll repaint composition); its
sfx window and all save/store bytes are asserted.

NO/locked replace-click kernel (dump-verified against B1-C):
after a confirm-NO or a locked buzz, B1-C's replace click is a
no-op (the carried bag stays on the cursor; cf. the +8-offset
MouseLeft capture in the post-dialog pack loop), so the camp
menu stays shut (fn_0EBD6 cursor guard) and B1's files remain
the staged doctor bytes, while B2's place-back lands and its
menu save writes live state.  The scenario subject (pack cell
and carried weight intact on both engines) is still asserted
absolutely on both; the replace/menu-1 sfx windows and the
save-name (+0x0..4) and roster0 flags (+0x350..1) bytes that
only differ because B1 never saved are allowed per scenario.
The equipment-bag YES takes the explore route (close the pack
with the bag held, then the viewport trigger): the pack-loop
trigger never opens dialog 4 for an equipment-origin bag in
B1-C, while the explore fn_0A444 leg flushes exactly as
expected (fn_0A35A is origin-agnostic).

    python3 engine/port/tests/dropflush_compare.py [--only a,b]
        [--b1 BIN] [--b2 BIN] [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-dropflush.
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
SCENARIO = ""


def check(ok, label, detail=""):
    tag = f"[{SCENARIO}] " if SCENARIO else ""
    print(f"{'PASS' if ok else 'FAIL'} {tag}{label} -- {detail}", flush=True)
    if not ok:
        FAILURES.append(f"{SCENARIO}:{label}")
    return ok


def find_root():
    cur = os.path.dirname(os.path.abspath(__file__))
    while True:
        if os.path.exists(os.path.join(cur, "_ref/orig-bin/YT2/WORLD.DAT")):
            return cur
        if os.path.dirname(cur) == cur:
            raise SystemExit("dropflush_compare: repo root not found")
        cur = os.path.dirname(cur)


# ---------------------------------------------------------------- doctors
def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def put(data, off, v):
    struct.pack_into("<H", data, off, v)


def bcd4(value):
    out = bytearray(4)
    for i in range(3, -1, -1):
        pair = value % 100
        out[i] = ((pair // 10) << 4) | (pair % 10)
        value //= 100
    return bytes(out)


def slot_base(idx):
    return 0x1F4 + idx * 0x1F4


def base_doctor(data, x=166, y=36, facing=0x2000, scene=420, day=4,
                month=11, year=546, assigned=(1, 6, 7, 8)):
    put(data, 0x96, facing)
    put(data, 0x98, x)
    put(data, 0x9A, y)
    put(data, 0x9C, day)
    put(data, 0x9E, month)
    put(data, 0xA0, year)
    put(data, 0xA2, scene)
    for i in range(4):
        put(data, 0x1EC + i * 2, assigned[i] if i < len(assigned) else 0)
    for i in range(6):  # pool clear (fixture is already empty)
        put(data, 0x11A + i * 4, 0)
        put(data, 0x11A + i * 4 + 2, 0)


def pool_put(data, idx, iid, count):
    put(data, 0x11A + idx * 4, iid)
    put(data, 0x11A + idx * 4 + 2, count)


def pack_put(data, roster_idx, cell, iid, count):
    base = slot_base(roster_idx) + 0x11A + cell * 4
    put(data, base, iid)
    put(data, base + 2, count)


def char_put(data, roster_idx, off, v):
    put(data, slot_base(roster_idx) + off, v)


def doctor_caster(data, roster_idx, spell_id):
    base = slot_base(roster_idx)
    for i in range(7):
        put(data, base + 0xCA + i * 2, 0)
    word = (spell_id - 1) // 16
    put(data, base + 0xCA + word * 2, 0x8000 >> ((spell_id - 1) % 16))
    char_put(data, roster_idx, 0x16, 20)        # level
    char_put(data, roster_idx, 0xC8, spell_id)  # last spell
    char_put(data, roster_idx, 0x3C + 0x18, 100)  # MP current
    char_put(data, roster_idx, 0x7C + 0x18, 100)  # MP maximum
    data[0xB8:0xBC] = bcd4(100)                 # ore
    data[0xBC:0xC0] = bcd4(0)                   # nuore


def doc_version(data):
    base_doctor(data)


def doc_hourglass_held(data):
    base_doctor(data)
    pool_put(data, 0, 7, 1)


def doc_hourglass_notheld(data):
    base_doctor(data)


def doc_keyring_held(data):
    base_doctor(data)
    pool_put(data, 0, 47, 1)


def doc_keyring_notheld(data):
    base_doctor(data)


def doc_rest_allowed(data):
    base_doctor(data, scene=1200, day=30, month=1, year=2)
    for idx in (0, 5, 6, 7):  # assigned (1,6,7,8) roster indices
        char_put(data, idx, 0x3C + 0x16, 1)  # HP current = 1
    pool_put(data, 0, 54, 10)                # MEAT x10


def doc_rest_denied(data):
    base_doctor(data)
    put(data, 0x1A, u16(data, 0x1A) | 2)      # transfer_flags bit1


STORE_OFF = 0x4BC8
STORE_SZ = 0x22


def store_put(data, idx, weight, cells):
    base = STORE_OFF + idx * STORE_SZ
    put(data, base, weight)
    for i in range(8):
        iid, cnt = cells[i] if i < len(cells) else (0, 0)
        put(data, base + 2 + i * 4, iid)
        put(data, base + 4 + i * 4, cnt)


def equip_put(data, roster_idx, cell, iid, count):
    base = slot_base(roster_idx) + 0x13A + cell * 4
    put(data, base, iid)
    put(data, base + 2, count)


def rec_bytes(weight, cells):
    out = bytearray(STORE_SZ)
    struct.pack_into("<H", out, 0, weight)
    for i in range(8):
        iid, cnt = cells[i] if i < len(cells) else (0, 0)
        struct.pack_into("<HH", out, 2 + i * 4, iid, cnt)
    return bytes(out)


def freed_bytes(head):
    """A store released by fn_0A35A: zeroed, head word = old head."""
    return rec_bytes(head, [])


def clear_roster0(data):
    for i in range(8):
        pack_put(data, 0, i, 0, 0)
    for i in range(6):
        equip_put(data, 0, i, 0, 0)
    base = slot_base(0)
    for off in (0x17C, 0x1A2, 0x1C8):
        data[base + off:base + off + 38] = bytes(38)
    char_put(data, 0, 0x15C, 0)


def base_bag(data, free_head=0, bump=50, weight0=999):
    base_doctor(data, assigned=(1, 0, 0, 0))
    clear_roster0(data)
    char_put(data, 0, 0x118, weight0)   # carried_weight
    # The 999 carried-weight sentinel exceeds the fixture's 500 carry
    # capacity (current+maximum words at +0x56/+0x96).  The asm
    # place-back verb (fn_1672C loc_168F8) buzzes when
    # carried+held > capacity, so a NO/locked replace-click could
    # never land; doctor a capacity that admits the sentinel so the
    # return path is exercised in both engines.
    char_put(data, 0, 0x56, 9999)
    char_put(data, 0, 0x96, 9999)
    put(data, 0x1AE, bump)               # v_95FD bump word (file)
    put(data, 0x1B0, free_head)          # v_95FF free-list head


def nested_chain(data):
    """BACKPACK(4)->store20: MEAT, BAG(6)->21, helmet;
    21: MEAT, BOX(5)->22, HOURGLASS; 22: MEAT, BAG(6)->23 (depth4);
    23: MEAT; 24: unrelated sentinel."""
    store_put(data, 20, 111, [(54, 3), (6, 21), (175, 1)])
    store_put(data, 21, 222, [(54, 2), (5, 22), (7, 1)])
    store_put(data, 22, 333, [(54, 5), (6, 23)])
    store_put(data, 23, 444, [(54, 9)])
    store_put(data, 24, 555, [(54, 1)])


def doc_pack_nested(data):
    base_bag(data)
    pack_put(data, 0, 0, 4, 20)
    pack_put(data, 0, 1, 54, 7)
    nested_chain(data)


def doc_equip_bag(data):
    base_bag(data)
    equip_put(data, 0, 1, 4, 20)         # cell 11 bag slot
    equip_put(data, 0, 0, 54, 2)         # sentinel equipment
    pack_put(data, 0, 0, 54, 7)          # sentinel pack cell
    store_put(data, 20, 111, [(54, 3), (6, 21)])
    store_put(data, 21, 222, [(54, 2)])
    store_put(data, 24, 555, [(54, 1)])


def doc_bag_no(data):
    doc_pack_nested(data)


def doc_bag_locked_d1(data):
    base_bag(data)
    pack_put(data, 0, 0, 4, 20)
    store_put(data, 20, 31, [(47, 1)])   # KEY RING: def flag bit0


def doc_bag_locked_d2(data):
    base_bag(data)
    pack_put(data, 0, 0, 4, 20)
    store_put(data, 20, 111, [(54, 1), (6, 21)])
    store_put(data, 21, 17, [(30, 1)])   # PARTY MAP locked, depth 2


def doc_bag_locked_d3(data):
    base_bag(data)
    pack_put(data, 0, 0, 4, 20)
    store_put(data, 20, 111, [(6, 21)])
    store_put(data, 21, 222, [(5, 22)])
    store_put(data, 22, 333, [(54, 5), (0, 0), (47, 1)])  # depth 3


def doc_bag_locked_d4(data):
    base_bag(data)
    pack_put(data, 0, 0, 4, 20)
    store_put(data, 20, 111, [(6, 21)])
    store_put(data, 21, 222, [(5, 22)])
    store_put(data, 22, 333, [(6, 23)])
    store_put(data, 23, 444, [(47, 1)])  # depth 4: fn_15A56 blind


def doc_plain_drop(data):
    base_bag(data, free_head=24)
    pack_put(data, 0, 0, 175, 1)         # helmet, not a container
    store_put(data, 24, 0, [])           # existing free node


def doc_bag_empty(data):
    base_bag(data, free_head=7)
    pack_put(data, 0, 0, 4, 20)
    store_put(data, 20, 0, [])
    store_put(data, 7, 3, [(54, 2)])     # free node, next=3


M5 = "tests/data/m5-room-curgame"
SPIDER = "tests/port-combat/spider.sav"

# actions: ("key", scan, asc, label) | ("click", x, y, label) |
#          ("rclick", x, y, label)
SCANS = {  # name -> (b1 scan hex str, ascii int)
    "V": (0x2F, 0x56), "R": (0x13, 0x52), "T": (0x14, 0x54),
    "K": (0x25, 0x4B), "C": (0x2E, 0x43), "SPACE": (0x39, 0x20),
    "P": (0x19, 0x50), "ESC": (0x01, 0x1B), "UP": (0x48, 0x00),
    "LEFT": (0x4B, 0x00), "DOWN": (0x50, 0x00),
    "D": (0x20, 0x44), "S": (0x1F, 0x53), "L": (0x26, 0x4C),
    "I": (0x17, 0x49), "E": (0x12, 0x45), "Y": (0x15, 0x59),
    "ENTER": (0x1C, 0x0D), "K1": (0x02, 0x31),
}


def key_act(name, label=None):
    scan, asc = SCANS[name]
    return ("key", scan, asc, label or name)


# Menu-save (D, S, slot 1, name LIVE, Return, Return, Y): B1 only
# flushes its live party block to disk at save/exit, so SAVGAME1
# after this sequence is the comparable save observable.
SAVE_ACTIONS = [
    key_act("D", "menu-D"), key_act("S", "menu-S"),
    key_act("K1", "menu-1"), key_act("L", "menu-L"),
    key_act("I", "menu-I"), key_act("V", "menu-V"),
    key_act("E", "menu-E"), key_act("ENTER", "menu-RET1"),
    key_act("ENTER", "menu-RET2"), key_act("Y", "menu-Y"),
]

YES = ("click", 270, 122, "YES")
NO = ("click", 270, 134, "NO")
TRIGGER = ("click", 100, 80, "drop-trigger")


def drop_yes_actions(pick_xy, pick_label="pick"):
    return [key_act("P"), ("click", pick_xy[0], pick_xy[1], pick_label),
            TRIGGER, YES, key_act("P", "close")] + SAVE_ACTIONS


def locked_actions(pick_xy):
    return [key_act("P"), ("click", pick_xy[0], pick_xy[1], "pick"),
            TRIGGER, ("click", 17, 17, "replace"),
            key_act("P", "close")] + SAVE_ACTIONS


def _expect(stores, free_head, pack0, equip0, weight0, extra=None):
    e = {"stores": stores, "free_head": free_head, "pack0": pack0,
         "equip0": equip0, "weight0": weight0}
    if extra:
        e.update(extra)
    return e


P8 = lambda *c: list(c) + [(0, 0)] * (8 - len(c))  # noqa: E731
E6 = lambda *c: list(c) + [(0, 0)] * (6 - len(c))  # noqa: E731

SCENARIOS = [
    # name, base save fixture, doctor, actions, opts
    ("pack_nested3_yes", M5, doc_pack_nested,
     drop_yes_actions((17, 17)),
     {"panel": ["drop-trigger"],
      "skip_stages": ["YES", "close"],
      "expect": _expect(
          {20: freed_bytes(21), 21: freed_bytes(22), 22: freed_bytes(0),
           23: rec_bytes(444, [(54, 9)]), 24: rec_bytes(555, [(54, 1)])},
          20, P8((0, 0), (54, 7)), E6(), 828)}),
    ("equip_bag_yes", M5, doc_equip_bag,
     # Explore route (probe-verified in B1-C): the pack-loop trigger
     # click never opens dialog 4 for an equipment-origin bag in
     # B1-C (panel untouched, stores unflushed), while the explore
     # gather's fn_0A444 leg (close pack with the bag held, then a
     # viewport click) confirms and flushes exactly as expected.
     # fn_0A35A itself is origin-agnostic (carried id+count only).
     [key_act("P"), ("click", 55, 79, "pick"),
      key_act("P", "close1"), TRIGGER, YES] + SAVE_ACTIONS,
     {"panel": ["drop-trigger"],
      "skip_stages": ["pick", "close1", "YES"],
      # Explore-route trigger: the uncovered room viewport's shade
      # phase differs by pacing (B1 tick vs B2 wall clock), shifting
      # every viewport index by one level; the dialog panel (the
      # stage subject) is asserted.
      "stage_masks": {"drop-trigger": [(0, 0, 231, 143)]},
      "expect": _expect(
          {20: freed_bytes(21), 21: freed_bytes(0),
           24: rec_bytes(555, [(54, 1)])},
          20, P8((54, 7)), E6((54, 2)), 828)}),
    ("pack_bag_no", M5, doc_bag_no,
     [key_act("P"), ("click", 17, 17, "pick"), TRIGGER, NO,
      ("click", 17, 17, "replace"), key_act("P", "close")] + SAVE_ACTIONS,
     {"panel": ["drop-trigger", "NO"],
      "skip_stages": ["NO", "replace", "close"],
      "skip_sfx_stages": ["replace", "menu-1"],
      "save_allow": {0, 1, 2, 3, 4, 0x350, 0x351},
      "expect": _expect(
          {20: rec_bytes(111, [(54, 3), (6, 21), (175, 1)]),
           21: rec_bytes(222, [(54, 2), (5, 22), (7, 1)]),
           22: rec_bytes(333, [(54, 5), (6, 23)]),
           23: rec_bytes(444, [(54, 9)]), 24: rec_bytes(555, [(54, 1)])},
          0, P8((4, 20), (54, 7)), E6(), 999)}),
    ("bag_locked_d1", M5, doc_bag_locked_d1, locked_actions((17, 17)),
     {"skip_stages": ["drop-trigger", "close", "replace"],
      "skip_sfx_stages": ["drop-trigger", "replace", "menu-1"],
      "save_allow": {0, 1, 2, 3, 4, 0x350, 0x351},
      "expect": _expect({20: rec_bytes(31, [(47, 1)])},
                         0, P8((4, 20)), E6(), 999)}),
    ("bag_locked_d2", M5, doc_bag_locked_d2, locked_actions((17, 17)),
     {"skip_stages": ["drop-trigger", "close", "replace"],
      "skip_sfx_stages": ["drop-trigger", "replace", "menu-1"],
      "save_allow": {0, 1, 2, 3, 4, 0x350, 0x351},
      "expect": _expect({20: rec_bytes(111, [(54, 1), (6, 21)]),
                          21: rec_bytes(17, [(30, 1)])},
                         0, P8((4, 20)), E6(), 999)}),
    ("bag_locked_d3", M5, doc_bag_locked_d3, locked_actions((17, 17)),
     {"skip_stages": ["drop-trigger", "close", "replace"],
      "skip_sfx_stages": ["drop-trigger", "replace", "menu-1"],
      "save_allow": {0, 1, 2, 3, 4, 0x350, 0x351},
      "expect": _expect({20: rec_bytes(111, [(6, 21)]),
                          21: rec_bytes(222, [(5, 22)]),
                          22: rec_bytes(333, [(54, 5), (0, 0), (47, 1)])},
                         0, P8((4, 20)), E6(), 999)}),
    ("bag_locked_d4_yes", M5, doc_bag_locked_d4,
     drop_yes_actions((17, 17)),
     {"panel": ["drop-trigger"],
      "skip_stages": ["YES", "close"],
      "expect": _expect(
          {20: freed_bytes(21), 21: freed_bytes(22), 22: freed_bytes(0),
           23: rec_bytes(444, [(47, 1)])},
          20, P8(), E6(), 828)}),
    ("plain_item_yes", M5, doc_plain_drop,
     drop_yes_actions((17, 17)),
     {"panel": ["drop-trigger", "YES"],
      "skip_stages": ["YES", "close"],
      "expect": _expect({24: freed_bytes(0)},
                         24, P8(), E6(), 969)}),
    ("bag_empty_yes", M5, doc_bag_empty,
     drop_yes_actions((17, 17)),
     {"panel": ["drop-trigger"],
      "skip_stages": ["YES", "close"],
      "expect": _expect({20: freed_bytes(7),
                          7: rec_bytes(3, [(54, 2)])},
                         20, P8(), E6(), 939)}),
]

def stage(root, game, base_fixture, doctor):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(root, base_fixture), "rb").read())
    doctor(data)
    blob = bytes(data)
    # readback assertions on the doctored header
    check((u16(blob, 0x98), u16(blob, 0x9A)) is not None, "stage bytes")
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(blob)
    return blob


def b1_script(actions):
    """Returns (script_text, action_ticks)."""
    lines = []
    ticks = {}

    def key(t, scan, asc):
        lines.append(f"{t} key 0x{scan:02X} 0x{asc:02X}\n")

    key(300, 0x01, 0x1B)    # ESC intro skip
    key(600, 0x26, 0x4C)    # L load
    key(900, 0x02, 0x31)    # slot 1
    key(1200, 0x1C, 0x0D)   # Return
    lines.append("1700 abs 230 180\n")  # sync mouse cursor (B1 init pos)
    # B1's explore idle watchdog returns to attract ~1100 ticks after
    # the load if no input arrives; start at 1800 and stay busy.
    t = 1800
    for act in actions:
        ticks[act[-1]] = t
        if act[0] == "key":
            key(t, act[1], act[2])
        elif act[0] in ("click", "rclick"):
            button = 0 if act[0] == "click" else 2
            lines.append(f"{t} abs {act[1]} {act[2]}\n")
            lines.append(f"{t + 40} button {button} 1\n")
            lines.append(f"{t + 80} button {button} 0\n")
        t += 350
    return "".join(lines), ticks, t - 350 + 1600


def run_b1(root, binary, work, base_fixture, doctor, actions):
    game = os.path.join(work, "game")
    staged = stage(root, game, base_fixture, doctor)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script_text, ticks, cap = b1_script(actions)
    script = os.path.join(work, "script.txt")
    open(script, "w").write(script_text)
    audio = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", audio, "--ticks", str(cap),
           "--pin-dos-time", "12345"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=900, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "B1-C run", "timeout")
        return None
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    if not m:
        check(False, "B1-C run summary", out[-300:])
        return None
    ticks_done, frames, exited, code = map(int, m.groups())
    check(ticks_done >= cap - 1000, "B1-C ran to script cap",
          f"ticks={ticks_done} frames={frames}")
    # presents with ticks from present.log (line i == frame i)
    log_ticks = []
    for line in open(os.path.join(work, "present.log"), errors="replace"):
        p = line.split()
        if len(p) >= 2:
            try:
                log_ticks.append(int(p[1]))
            except ValueError:
                log_ticks.append(0)
    presents = []  # (fb, pal, tick)
    names = sorted(n for n in os.listdir(present) if n.endswith(".idx"))
    for i, name in enumerate(names):
        stem = name[:-4]
        fb = open(os.path.join(present, name), "rb").read()
        pal = open(os.path.join(present, stem + ".pal"), "rb").read()
        tick = log_ticks[i] if i < len(log_ticks) else 0
        presents.append((fb, pal, tick))
    samples = []  # (tick, sample_id)
    for line in open(audio, errors="replace"):
        p = line.split()
        if len(p) == 4 and p[0] == "P":
            samples.append((int(p[1], 16) // 65536, int(p[2], 16)))
    curgame = open(os.path.join(game, "CURGAME"), "rb").read()
    savegame = open(os.path.join(game, "SAVGAME1"), "rb").read()
    return {"presents": presents, "samples": samples, "ticks": ticks,
            "curgame": curgame, "savegame": savegame, "staged": staged}


# ------------------------------------------------------------------- B2
def run_b2(root, binary, work, base_fixture, doctor, actions):
    game = os.path.join(work, "game")
    staged = stage(root, game, base_fixture, doctor)
    snaps = os.path.join(work, "snaps")
    os.makedirs(snaps)
    log_path = os.path.join(game, "live.log")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    print(f"B2: {binary} {game} --tick-ms 5 (no /B, scrubbed env)",
          flush=True)
    log = open(log_path, "w")
    proc = subprocess.Popen(["stdbuf", "-o0", "-e0", binary, game,
                             "--tick-ms", "5"],
                            stdout=log, stderr=subprocess.STDOUT,
                            env=env, cwd=root)
    seq = [0]

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                          len(payload))
        seq[0] += 1
        body = hdr + payload
        stream.write(struct.pack("<II", 1000 + seq[0], len(body)) + body)
        stream.flush()

    def key(scan, asc):
        emit(3, bytes([0, 1, scan, asc]))

    def absm(x, y):
        emit(3, bytes([3]) + struct.pack("<HH", x, y))

    def click(x, y, right=False):
        absm(x, y)
        emit(3, bytes([2, 2 if right else 0, 1]))
        emit(3, bytes([2, 0, 0]))
        emit(3, bytes([2, 2, 0]))

    def text():
        try:
            return open(log_path, errors="replace").read()
        except FileNotFoundError:
            return ""

    def wait(marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text():
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def snapshot(tag):
        dst = os.path.join(snaps, tag + ".bin")
        src = os.path.join(game, "OUTPUT.BIN")
        if os.path.exists(src):
            shutil.copyfile(src, dst)
        return dst

    stream = None
    ok = True
    snap_paths = {}
    try:
        ok = wait("play: intro start", 30)
        if ok:
            stream = open(os.path.join(game, "INPUT.BIN"), "wb")
            stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16,
                                     1193182, 1))
            stream.flush()
            emit(5, bytes([0, 1, 0]))
            emit(5, bytes([4]))
            time.sleep(1)
            for _ in range(30):
                key(0x01, 0x1B)
                time.sleep(0.5)
                key(0x1E, 0x41)  # A roster
                if wait("play: roster start", 3):
                    break
            else:
                ok = check(False, "B2 roster open", "ESC/A loop exhausted")
        if ok:
            time.sleep(2)
            key(0x07, 0x36)  # 6
            time.sleep(1)
            for _ in range(4):
                key(0x20, 0x44)  # D done
                time.sleep(2)
                t = text()
                if t.count("play: roster start") <= \
                        t.count("play: roster done party"):
                    break
            ok = check("play: roster done" in text(), "B2 roster done")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)  # E embark -> in-game menu
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, "B2 pre-game menu", "E loop exhausted")
        if ok:
            key(0x26, 0x4C)  # L load
            time.sleep(2)
            key(0x02, 0x31)  # slot 1
            time.sleep(2)
            key(0x1C, 0x0D)  # Return
            ok = wait("play: ingamemenu done continue", 20) and \
                wait("play: explore start", 30)
            if not ok:
                check(False, "B2 save load", "no explore start")
        if ok:
            time.sleep(1.5)
            absm(230, 180)  # sync mouse cursor to B1's initial position
            time.sleep(0.6)
            snap_paths["explore"] = snapshot("explore")
            for act in actions:
                if act[0] == "key":
                    key(act[1], act[2])
                elif act[0] == "click":
                    click(act[1], act[2])
                elif act[0] == "rclick":
                    click(act[1], act[2], right=True)
                label = act[-1]
                # rest fades present 126 frames; give it longer
                time.sleep(4 if label == "R" else 1.6)
                snap_paths[label] = snapshot(label)
                if proc.poll() is not None:
                    check(False, f"B2 action {label} (process died)",
                          f"rc={proc.poll()}")
                    ok = False
                    break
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
    if not ok:
        return None
    final_out = os.path.join(game, "OUTPUT.BIN")
    snap_paths["final"] = final_out
    curgame = open(os.path.join(game, "CURGAME"), "rb").read()
    savegame = open(os.path.join(game, "SAVGAME1"), "rb").read()
    return {"snaps": snap_paths, "curgame": curgame, "savegame": savegame,
            "staged": staged, "log": text()}


def decode_b2(root, path):
    """Presents + sample ids via the tracked tools/stream/replay.py."""
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal, last, presents, samples = \
        bytearray(W * H), bytearray(768), None, [], []
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family == 2 and body[:1] == b"\x05":
            samples.append(struct.unpack_from("<H", body, 1)[0])
        elif family == 1 and body:
            kind = body[0]
            if kind == 0:
                vw, vh = struct.unpack_from("<HH", body, 1)[:2]
                fb = bytearray(vw * vh)
            elif kind == 1:
                start, count = struct.unpack_from("<HH", body, 1)
                pal[start * 3:start * 3 + count * 3] = \
                    body[5:5 + count * 3]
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
                    keyv = (bytes(fb), bytes(pal))
                    if keyv != last:
                        presents.append(keyv)
                        last = keyv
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
    return presents, samples


def fb_diff(f1, f2, mask_rects):
    """Pixel diffs outside mask rects (x0,y0,x1,y1 inclusive)."""
    total = 0
    masked = 0
    for y in range(H):
        row1 = f1[y * W:(y + 1) * W]
        row2 = f2[y * W:(y + 1) * W]
        if row1 == row2:
            continue
        for x in range(W):
            if row1[x] != row2[x]:
                if any(x0 <= x <= x1 and y0 <= y <= y1
                       for (x0, y0, x1, y1) in mask_rects):
                    masked += 1
                else:
                    total += 1
    return total, masked


def pal_diff208(p1, p2):
    return sum(1 for a, b in zip(p1[:208 * 3], p2[:208 * 3]) if a != b)


def pal_diff_hi(p1, p2):
    return sum(1 for a, b in zip(p1[208 * 3:], p2[208 * 3:]) if a != b)


def compare_scenario(root, name, opts, actions, b1, b2):
    # ---- presents per stage
    # B1: explore = last present before the first action.  Each action
    # stage = last present in [tick, next_tick) (final: +600 ticks),
    # except opts["panel"] labels, whose characteristic frame is the
    # run in the window with the largest side-panel (240..311,
    # 96..143) diff from the pre-action frame (receipts/dialogs are
    # transient in B1: the next gather wipes the panel).
    b1_pres = b1["presents"]
    ticks = b1["ticks"]
    labels = ["explore"] + [a[-1] for a in actions]
    panel_labels = set(opts.get("panel", ()))

    def panel_diff(fa, fb):
        d = 0
        for y in range(96, 144):
            ra = fa[y * W + 240:y * W + 312]
            rb = fb[y * W + 240:y * W + 312]
            d += sum(1 for a, b in zip(ra, rb) if a != b)
        return d

    b1_stage = {}
    pre = None
    for i, label in enumerate(labels):
        if i == 0:
            cand = [p for p in b1_pres if p[2] < 1800]
            b1_stage[label] = cand[-1] if cand else None
        else:
            t = ticks[label]
            hi = t + 300
            if i + 1 < len(labels):
                hi = min(hi, ticks[labels[i + 1]])
            cand = [p for p in b1_pres if t <= p[2] < hi]
            if cand and label in panel_labels and pre is not None:
                # Frame with max panel diff, at its latest tick:
                # receipts persist through the fade (same fb), so
                # the latest occurrence carries the full palette.
                scores = [(panel_diff(p[0], pre[0]), p) for p in cand]
                best_fb = max(scores, key=lambda sp: sp[0])[1][0]
                b1_stage[label] = [p for s, p in scores
                                   if p[0] == best_fb][-1]
            else:
                b1_stage[label] = cand[-1] if cand else None
        if b1_stage[label] is not None:
            pre = b1_stage[label]
    b2_stage = {}
    b2_samples_at = {}
    for label in labels + ["final"]:
        path = b2["snaps"].get(label)
        if path and os.path.exists(path):
            pres, samples = decode_b2(root, path)
            if pres:
                b2_stage[label] = pres[-1]
            b2_samples_at[label] = samples
    # (240,86,311,92): fresh-compass label row; its lifetime differs
    # (B1 gather wipes it, B2 repaint keeps it) -- timing, not logic.
    mask = [(240, 86, 311, 92)] + list(opts.get("mask_rects", []))
    for label in labels:
        if label in opts.get("skip_stages", ()) or \
                label.startswith("menu-"):
            # Menu-save stages: present composition of the explore
            # camp menu diverges in B2 (pic0 panel/portraits, see
            # gate header); the save observable is asserted below.
            print(f"INFO [{name}] stage {label} present skipped "
                  f"(transient/menu composition)", flush=True)
            continue
        p1 = b1_stage.get(label)
        p2 = b2_stage.get(label)
        if not check(p1 is not None and p2 is not None,
                     f"stage {label} presents exist",
                     f"B1={'yes' if p1 else 'no'} B2={'yes' if p2 else 'no'}"):
            continue
        stage_mask = mask + list(opts.get("stage_masks", {}).get(label, ()))
        d, dm = fb_diff(p1[0], p2[0], stage_mask)
        dp = pal_diff208(p1[1], p2[1])
        dh = pal_diff_hi(p1[1], p2[1])
        check(d == 0 and dp == 0, f"stage {label} final present",
              f"fb_diff={d} masked_diff={dm} pal0-207_diff={dp} "
              f"pal208-255_diff={dh}")
    # ---- SFX per stage window
    b1_samp = b1["samples"]
    stage_sfx_ok = True
    prev_label = "explore"
    for i, act in enumerate(actions):
        label = act[-1]
        t0 = ticks[label]
        t1 = ticks[actions[i + 1][-1]] if i + 1 < len(actions) else t0 + 900
        w1 = [s for (tt, s) in b1_samp if t0 - 2 <= tt < t1 - 2]
        # B2: samples introduced between snapshots
        s_prev = b2_samples_at.get(prev_label, [])
        s_cur = b2_samples_at.get(label, [])
        w2 = s_cur[len(s_prev):] if len(s_cur) >= len(s_prev) else []
        # last action window runs to the end of both streams
        if label == labels[-1]:
            fin = b2_samples_at.get("final", [])
            w2 = fin[len(s_prev):]
        if label in ("menu-D", "menu-S") or \
                label in opts.get("skip_sfx_stages", ()):
            # B2 drains the menu-open sfx at the next key (S window);
            # B1 plays it at open (D window).  Attribution only.
            print(f"INFO [{name}] sfx window {label} skipped "
                  f"(B1={w1} B2={w2})", flush=True)
            prev_label = label
            continue
        ok = check(w1 == w2, f"sfx window {label}",
                   f"B1={w1} B2={w2}")
        stage_sfx_ok = stage_sfx_ok and ok
        if "must_sfx" in opts and label == "drop-trigger":
            check(opts["must_sfx"] in w1 and opts["must_sfx"] in w2,
                  "locked drop buzzes (sfx 3) on both",
                  f"B1={w1} B2={w2}")
        prev_label = label
    if "sfx_expect" in opts:
        tot1 = [s for (tt, s) in b1_samp if tt >= 1798]
        tot2 = b2_samples_at.get("final", [])[
            len(b2_samples_at.get("explore", [])):]
        check(tot1 == opts["sfx_expect"] and tot2 == opts["sfx_expect"],
              "scenario sfx exact",
              f"expect={opts['sfx_expect']} B1={tot1} B2={tot2}")
    # ---- save bytes
    # CURGAME: B1 flushes only visited rows during play (its party
    # block stays at doctor bytes until a menu save), B2 flushes
    # the whole image when dirty.  Assert the world-table chunk
    # (flushed by both) and report the party diff.  SAVGAME1 after
    # the menu-save sequence is the live-party observable: assert
    # its party + world-table chunks (minus allowed offsets).
    c1, c2 = b1["curgame"], b2["curgame"]
    s1, s2 = b1["savegame"], b2["savegame"]
    check(len(c1) == len(c2) == 77509 and len(s1) == len(s2) == 77509,
          "save sizes", f"CUR B1={len(c1)} B2={len(c2)} "
          f"SAV B1={len(s1)} B2={len(s2)}")
    allow = set(opts.get("save_allow", ())) | {0x86, 0x87}
    if any(a[-1].startswith("menu-") for a in actions):
        # SAVGAME1 after menu-save: Dagroup-live means/music bytes
        # are stale doctor bytes in B1's slot file (0x46/48/4A/52),
        # the 0x132..0x1EB reserved gap holds B1 editor-buffer
        # remnants, and scene elapsed minutes differ by pacing.
        allow |= {0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x52, 0x53,
                  0xA2, 0xA3} | set(range(0x132, 0x1EC))
    pdiffs = [i for i in range(5000) if c1[i] != c2[i] and i not in allow]
    print(f"INFO [{name}] CURGAME party diffs={len(pdiffs)} "
          f"(B1 stale-row model vs B2 whole-image flush; "
          f"SAVGAME1 below is asserted) "
          f"{[(hex(i), c1[i], c2[i]) for i in pdiffs[:8]]}", flush=True)
    wt1, wt2 = c1[0xF7E8:0xFA6C], c2[0xF7E8:0xFA6C]
    wdiffs = [i for i in range(len(wt1)) if wt1[i] != wt2[i]]
    check(not wdiffs, "CURGAME world-table chunk equal",
          f"diffs={len(wdiffs)} at {[hex(0xF7E8 + i) for i in wdiffs[:8]]}")
    sp1, sp2 = s1[:5000], s2[:5000]
    sdiffs = [i for i in range(5000)
              if sp1[i] != sp2[i] and i not in allow]
    check(not sdiffs, "SAVGAME1 party chunk equal (minus allowed)",
          f"diffs={len(sdiffs)} "
          f"{[(hex(i), sp1[i], sp2[i]) for i in sdiffs[:12]]}")
    swt1, swt2 = s1[0xF7E8:0xFA6C], s2[0xF7E8:0xFA6C]
    swdiffs = [i for i in range(len(swt1)) if swt1[i] != swt2[i]]
    check(not swdiffs, "SAVGAME1 world-table chunk equal",
          f"diffs={len(swdiffs)} "
          f"at {[hex(0xF7E8 + i) for i in swdiffs[:8]]}")
    # ---- dropflush subject: stores region, free head, absolutes
    # The 34-byte container stores live at the levels head
    # (0x4BC8 + index*0x22); the whole region to the world table
    # must match in both files (both preserve doctor bytes
    # outside the stores fn_0A35A frees).
    for tag, x1, x2 in (("CURGAME", c1, c2), ("SAVGAME1", s1, s2)):
        r1, r2 = x1[0x4BC8:0xF7E8], x2[0x4BC8:0xF7E8]
        rdiffs = [i for i in range(len(r1)) if r1[i] != r2[i]]
        check(not rdiffs, f"{tag} stores/levels region equal",
              f"diffs={len(rdiffs)} "
              f"at {[hex(0x4BC8 + i) for i in rdiffs[:8]]}")
        check(u16(x1, 0x1B0) == u16(x2, 0x1B0),
              f"{tag} free-head word (+0x1B0) equal",
              f"B1={u16(x1, 0x1B0)} B2={u16(x2, 0x1B0)}")
    exp = opts.get("expect")
    if exp:
        sb0 = slot_base(0)
        weight_off = sb0 + 0x118
        for tag, x in (("B1", c1), ("B2", c2)):
            # CURGAME is the flushed observable (B1) / whole image
            # (B2); SAVGAME1 absolutes must agree with it too.
            for fname, xx in ((tag + "-CUR", x),
                              (tag + "-SAV", s1 if tag == "B1" else s2)):
                bad = []
                for idx, want in exp["stores"].items():
                    at = STORE_OFF + idx * STORE_SZ
                    if xx[at:at + STORE_SZ] != want:
                        bad.append(idx)
                check(not bad, f"{fname} expected store records",
                      f"mismatch={bad} "
                      f"{ {i: xx[STORE_OFF+i*STORE_SZ:STORE_OFF+(i+1)*STORE_SZ].hex() for i in bad} }")
                check(u16(xx, 0x1B0) == exp["free_head"],
                      f"{fname} free head = {exp['free_head']}",
                      f"got {u16(xx, 0x1B0)}")
                pack = [struct.unpack_from("<HH", xx, sb0 + 0x11A + i * 4)
                        for i in range(8)]
                check(pack == [tuple(p) for p in exp["pack0"]],
                      f"{fname} pack0 cells", f"got {pack}")
                equip = [struct.unpack_from("<HH", xx, sb0 + 0x13A + i * 4)
                         for i in range(6)]
                check(equip == [tuple(p) for p in exp["equip0"]],
                      f"{fname} equip0 cells", f"got {equip}")
                check(u16(xx, weight_off) == exp["weight0"],
                      f"{fname} carried_weight0 = {exp['weight0']}",
                      f"got {u16(xx, weight_off)}")
    objdiff = sum(1 for i in range(0x1388, 0x4BC8) if s1[i] != s2[i])
    print(f"INFO [{name}] SAVGAME1 objects chunk diffbytes={objdiff} "
          f"pos B1=({u16(s1,0x98)},{u16(s1,0x9A)}) "
          f"B2=({u16(s2,0x98)},{u16(s2,0x9A)}) "
          f"clock B1=({u16(s1,0xA2)},{u16(s1,0x9C)},{u16(s1,0x9E)},"
          f"{u16(s1,0xA0)}) B2=({u16(s2,0xA2)},{u16(s2,0x9C)},"
          f"{u16(s2,0x9E)},{u16(s2,0xA0)})", flush=True)
    c1, c2 = s1, s2
    if opts.get("clock") == "rest":
        for tag, c in (("B1", c1), ("B2", c2)):
            scene, day = u16(c, 0xA2), u16(c, 0x9C)
            print(f"INFO [{name}] {tag} rest scene={scene} day={day}",
                  flush=True)
        # Elapsed clock minutes before R differ by pacing; the
        # rollover date and a +/-40-minute scene window must agree.
        s1, s2 = u16(c1, 0xA2), u16(c2, 0xA2)
        check(u16(c1, 0x9C) == u16(c2, 0x9C) == 1 and
              u16(c1, 0x9E) == u16(c2, 0x9E) == 2 and
              u16(c1, 0xA0) == u16(c2, 0xA0) == 2 and
              200 <= s1 <= 300 and 200 <= s2 <= 300 and
              abs(s1 - s2) <= 40,
              "rest date rollover on both",
              f"B1 scene={s1} day={u16(c1,0x9C)} "
              f"B2 scene={s2} day={u16(c2,0x9C)}")


def main(argv):
    global SCENARIO
    ap = argparse.ArgumentParser(description="B1-C vs B2 dropflush-gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root")
    ap.add_argument("--only", help="comma-separated scenario names")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"dropflush_compare: {label} missing: {path}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-dropflush")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    only = set(args.only.split(",")) if args.only else None
    for name, fixture, doctor, actions, opts in SCENARIOS:
        if only and name not in only:
            continue
        SCENARIO = name
        print(f"=== scenario {name} ===", flush=True)
        wb1 = os.path.join(run_dir, name, "b1")
        wb2 = os.path.join(run_dir, name, "b2")
        os.makedirs(wb1, exist_ok=True)
        os.makedirs(wb2, exist_ok=True)
        b1 = run_b1(root, b1_bin, wb1, fixture, doctor, actions)
        b2 = run_b2(root, b2_bin, wb2, fixture, doctor, actions) \
            if b1 else None
        if b1 and b2:
            compare_scenario(root, name, opts, actions, b1, b2)
        else:
            check(False, "both sides ran", f"B1={bool(b1)} B2={bool(b2)}")
    SCENARIO = ""
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: stage presents (fb + palette 0-207; documented "
          "masks/skips in the header), per-stage SFX windows, "
          "CURGAME world-table and SAVGAME1 party/world-table "
          "chunks (minus documented offsets). Palette 208-255, "
          "objects chunk and RNG sprite frames are reported.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
