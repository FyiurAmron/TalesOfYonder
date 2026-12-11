#!/usr/bin/env python3
"""Paired executable-B1 vs B2 in-game menu save/load gate (scratch).

Oracle: B1-C `yt2game` from the main tree's build/c (symlink scratch
build/c).  Candidate: B2 `yt2p-play` over the folder link, following
stairs_compare.py / camp_compare.py / creation_compare.py patterns.

Both sides start from the identical staged folder state (no B1/B2
rebuild of the oracle; B1-C is the only oracle binary):

  CURGAME    doctored fixture image (overwritten at boot on both sides)
  SAVGAME1   "ALPHA"  camp-ready image: assigned 1/6/7/8, scene 0x1A4,
             day 4/11/546, pool food 54x1 x4, assigned members HP 1,
             packs cleared, sound_state word 0x8005 (probe: high byte
             clear + load fixup on bits)
  SAVGAME2   "BRAVO"  same camp-ready image (overwrite-keep target)
  SAVGAME3   25-byte name with no NUL (scan copy overruns into
             slot 4's digit byte, zeroing it on both engines)
  SAVGAME4   zero-length file (never probed: slot 4's digit is
             corrupted by the slot-3 overrun, scans/probes SAVGAME)
  SAVGAME5   absent (EMPTY paint; empty-name save target)
  SAVGAME6   "ZETA" at the plain-transfer cell (48,84) facing S,
             tf 0x2007, equip counts (1,0,0), slot1 pack torch 9x5000
             (transport_compare transfer-plain8000 recipe)

One master action timeline drives both engines:

  load slot1 -> camp R (full rest) -> save slot2 (overwrite, Enter
  keeps BRAVO) -> save slot3 (overwrite-editor key G, rename GAMMA)
  -> save slot4 (D+ELTA = DELTA through either prompt path; lands in
  the digit-less SAVGAME file) -> save slot5 (F+BS = empty name)
  -> load slot6 -> SPACE plain transfer -> save slot6
  (overwrite-editor X+RAY) -> load slot2 (chunk restore after
  camp+transport) -> save slot1 (overwrite, Enter keeps ALPHA).

Checkpoint bounds sit strictly between the key that enters the
state and the next key (creation_compare's settled-window rule):
the B1 pick is the last present in [bound, next key tick), the
B2 snap is taken at the same point in the key sequence.

Phases A-F snapshot SAVGAME1-6/CURGAME (plus the stray digit-less
SAVGAME) at each step.  B1 replays the script prefix per phase
(deterministic guest ticks, cap = phase end); B2 runs once and copies
the files at the phase boundaries.  File comparison is field-by-field
(header name bytes, sound_state, speed, music, facing/pos, tf,
assigned, pool, member HP/MP/status) plus per-chunk byte diffs and a
full-image diff outside documented volatile words: the clock words
(day/month/year/scene 0x9C..0xA4, scene rolls the date over), the
palette-rotation window it indexes (0x132..0x1EC, creation_compare),
the lit-torch pack counts (id 9 timers burn per elapsed tick, the
same pacing class as the clock), and cache entry 0 (0xFE05..0xFEA1:
B1's working cache spills a monster instance header plus a verbatim
WORLD template copy there when a monster is scanned in explore;
B2 regenerates monster data from WORLD and does not serialize the
working set).  CURGAME writeback
timing is asserted by the phase snapshots: load writes CURGAME (A),
camp alone does not flush it (B == A outside volatile), a menu save
writes CURGAME and the slot identically (C), transport flushes
visited to CURGAME only.

A separate boot probe stages a 24-byte SAVGAME5: B1's scan fatals
("Problem with a SAVED GAME file.", code 11) after truncating
CURGAME; B2 must mirror exit 11 + empty CURGAME.

Presents at menu checkpoints: settled frame per checkpoint (B1
present-log window, B2 OUTPUT.BIN snapshot copy).  Pre-game and the
first load list compare exact outside the portrait band (rows
147-196: B1 reaches them from the boot CURGAME party, B2 via the
template roster, so the painted portraits are route records, not
menu paint); explore-menu screens sit over the live room frame, so
they use the creation gate's +-1 tolerance as a bound (measured
exact after the window fix); explore checkpoints compare the
transport UI regions.

--stop-after PHASE runs B1 phases up to PHASE and stops the B2 driver
at the same boundary (debug aid; the default is the full gate).

    python3 engine/port/tests/saveload_compare.py [--b1 BIN] [--b2 BIN]
        [--work DIR] [--stop-after PHASE]

Work defaults to a fresh unique subdir of build/runs/port-saveload;
nothing is ever deleted.  Timeouts are failures, never passes.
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
SAVE_SIZE = 77509

# Save offsets (engine/port/src/party.c, yt2/savefile.h).
O_TF = 0x1A
O_FACING = 0x96
O_X, O_Y = 0x98, 0x9A
O_DAY, O_MON, O_YEAR, O_SCENE = 0x9C, 0x9E, 0xA0, 0xA2
O_MUSIC = 0x52
O_SOUND = 0x86
O_SPEED = 0x88
O_POOL = 0x11A
O_ASSIGNED = 0x1EC
SLOT_BASE, SLOT_SIZE = 0x1F4, 0x1F4
CUR_MARK = 0x3C
HP, MP = 0x16, 0x18
STATUS = 0x1C
PACK = 0x11A
ASSIGNED = (1, 6, 7, 8)

CHUNKS = [
    ("party", 0x00000, 0x1388),
    ("objects", 0x01388, 0x3840),
    ("levels", 0x04BC8, 0xAC20),
    ("world_table", 0x0F7E8, 0x284),
    ("world_index", 0x0FA6C, 0x260),
    ("world_map", 0x0FCCC, 0x139),
    ("cache", 0x0FE05, 0x30C0),
]

# Documented volatile words (creation_compare): the clock words
# (day/month/year/scene 0x9C..0xA4, scene rolls the date over) and
# the palette-rotation window indexed by scene (0x132..0x1EC).  All
# follow elapsed explore ticks, which differ by pacing (guest ticks
# vs wall ticks).  Lit-torch pack counts (id 9) burn per elapsed
# timer tick the same way and are excluded per-file in
# compare_files.  Cache entry 0 (12480 bytes / 80 entries of 156 =
# 50-byte instance header + 106-byte WORLD monster template) is
# B1 working-set spill, excluded as a range; the other 79 entries
# stay byte-compared.
VOLATILE = [(0x9C, 0xA4), (0x132, 0x1EC)]
CACHE_HEAD = (0xFE05, 0xFE05 + 0x9C)


def is_volatile(off):
    return any(a <= off < b for a, b in VOLATILE)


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
            raise SystemExit("saveload_compare: repo root not found")
        cur = os.path.dirname(cur)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def put(data, off, v):
    struct.pack_into("<H", data, off, v)


def slot_base(r):
    return SLOT_BASE + (r - 1) * SLOT_SIZE


def visited(data, x, y):
    byte = data[0x1388 + y * 0x64 + x // 8]
    return bool(byte & (0x80 >> (x % 8)))


def base_camp_image(root):
    """m5 fixture doctored into the camp-ready slot1/slot2 image."""
    data = bytearray(open(os.path.join(
        root, "tests/data/m5-room-curgame"), "rb").read())
    for i, slot in enumerate(ASSIGNED):
        put(data, O_ASSIGNED + i * 2, slot)
    put(data, O_DAY, 4); put(data, O_MON, 11); put(data, O_YEAR, 546)
    put(data, O_SCENE, 0x1A4)
    put(data, O_SOUND, 0x8005)
    put(data, O_SPEED, 5)
    put(data, O_TF, u16(data, O_TF) & ~7)
    for i in range(6):
        put(data, O_POOL + i * 4, 54 if i < 4 else 0)
        put(data, O_POOL + i * 4 + 2, 1 if i < 4 else 0)
    for r in ASSIGNED:
        base = slot_base(r)
        for i in range(8):
            put(data, base + PACK + i * 4, 0)
            put(data, base + PACK + i * 4 + 2, 0)
        put(data, base + CUR_MARK + HP, 1)
        put(data, base + CUR_MARK + MP, 0)
    return data


def header25(name):
    raw = name if isinstance(name, bytes) else name.encode()
    if len(raw) == 25:
        return raw
    return (raw + b"\x00").ljust(25, b".")


SLOT3_NAME = b"OLD3LONGNAME25CHARSXXXXXX"  # exactly 25, no NUL
assert len(SLOT3_NAME) == 25


def stage(root, game):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))

    img1 = base_camp_image(root)
    img1[0:25] = header25("ALPHA")
    open(os.path.join(game, "SAVGAME1"), "wb").write(img1)

    img2 = base_camp_image(root)
    img2[0:25] = header25("BRAVO")
    open(os.path.join(game, "SAVGAME2"), "wb").write(img2)

    img3 = base_camp_image(root)
    img3[0:25] = SLOT3_NAME
    open(os.path.join(game, "SAVGAME3"), "wb").write(img3)

    open(os.path.join(game, "SAVGAME4"), "wb").write(b"")
    # SAVGAME5 absent: EMPTY paint, empty-name editor save target.

    img6 = base_camp_image(root)
    img6[0:25] = header25("ZETA")
    put(img6, O_X, 48); put(img6, O_Y, 84); put(img6, O_FACING, 0x4000)
    put(img6, O_TF, 0x2007)
    put(img6, O_SCENE, 420)
    for off, v in ((0x26, 1), (0x2A, 0), (0x2C, 0)):
        put(img6, off, v)
    # slot1 pack torch lit, as in transfer-plain8000
    b1 = slot_base(1)
    for i in range(8):
        put(img6, b1 + PACK + i * 4, 0)
        put(img6, b1 + PACK + i * 4 + 2, 0)
    put(img6, b1 + PACK, 9); put(img6, b1 + PACK + 2, 5000)
    open(os.path.join(game, "SAVGAME6"), "wb").write(img6)

    img0 = base_camp_image(root)
    img0[0:25] = header25("BOOTCUR")
    open(os.path.join(game, "CURGAME"), "wb").write(img0)

    # Staged readback: both engines must boot/scan exactly this state.
    ok = (u16(img1, O_SOUND) == 0x8005 and u16(img1, O_X) == 166 and
          u16(img6, O_X) == 48 and u16(img6, O_TF) == 0x2007 and
          [u16(img1, O_ASSIGNED + i * 2) for i in range(4)] == list(ASSIGNED))
    check(ok, "stage readback",
          f"slot1 sound={u16(img1, O_SOUND):04X} x={u16(img1, O_X)} "
          f"slot6 x={u16(img6, O_X)} tf={u16(img6, O_TF):04X}")


# ---------------------------------------------------------------- timeline
# (tick, scan, ascii) B1 script events.  Keys 300 ticks apart (camp gate
# spacing); editor chars likewise.  Bounds mark checkpoint windows.

ESC = (0x01, 0x1B)
RET = (0x1C, 0x0D)
BS = (0x0E, 0x08)
SCAN = {"1": 0x02, "2": 0x03, "3": 0x04, "4": 0x05, "5": 0x06, "6": 0x07,
        "A": 0x1E, "B": 0x30, "C": 0x2E, "D": 0x20, "E": 0x12, "F": 0x21,
        "G": 0x22, "H": 0x23, "I": 0x17, "J": 0x24, "K": 0x25, "L": 0x26,
        "M": 0x32, "N": 0x31, "O": 0x18, "P": 0x19, "Q": 0x10, "R": 0x13,
        "S": 0x1F, "T": 0x14, "U": 0x16, "V": 0x2F, "W": 0x11, "X": 0x2D,
        "Y": 0x15, "Z": 0x2C, "SPACE": 0x39}


def k(ch):
    if ch == "ESC":
        return ESC
    if ch == "RET":
        return RET
    if ch == "BS":
        return BS
    if ch == "SPACE":
        return (0x39, 0x20)
    return (SCAN[ch], ord(ch))


# Master timeline: (tick, action) where action is ("key", ch) or
# ("bound", checkpoint_name).  Phase end ticks snapshot the files.
TIMELINE = [
    (300, "key", "ESC"),
    (350, "bound", "pregame"),
    (600, "key", "L"),
    (750, "bound", "load-list"),
    (900, "key", "1"),
    (1200, "key", "RET"),
    (1600, "bound", "explore1"),
    (2400, "key", "R"),                    # camp
    (3400, "bound", "camp-explore"),
    (3800, "key", "D"),
    (4100, "key", "S"),
    (4250, "bound", "save-list2"),
    (4400, "key", "2"),
    (4550, "bound", "overwrite2"),
    (4700, "key", "RET"),
    (4850, "bound", "confirm2"),
    (5000, "key", "Y"),
    (5400, "bound", "explore-save2"),
    (5700, "key", "D"),
    (6000, "key", "S"),
    (6150, "bound", "save-list3"),
    (6300, "key", "3"),
    (6600, "key", "G"),
    (6900, "key", "A"),
    (7200, "key", "M"),
    (7500, "key", "M"),
    (7800, "key", "A"),
    (7950, "bound", "editor3"),
    (8100, "key", "RET"),
    (8250, "bound", "confirm3"),
    (8400, "key", "Y"),
    (8700, "bound", "explore-save3"),
    (9000, "key", "D"),
    (9300, "key", "S"),
    (9450, "bound", "save-list4"),
    (9600, "key", "4"),
    (9900, "key", "D"),
    (10200, "key", "E"),
    (10500, "key", "L"),
    (10800, "key", "T"),
    (11100, "key", "A"),
    (11250, "bound", "editor4"),
    (11400, "key", "RET"),
    (11550, "bound", "confirm4"),
    (11700, "key", "Y"),
    (12000, "bound", "explore-save4"),
    (12300, "key", "D"),
    (12600, "key", "S"),
    (12750, "bound", "save-list5"),
    (12900, "key", "5"),
    (13200, "key", "F"),
    (13500, "key", "BS"),
    (13650, "bound", "editor5"),
    (13800, "key", "RET"),
    (13950, "bound", "confirm5"),
    (14100, "key", "Y"),
    (14400, "bound", "explore-save5"),
    (14700, "key", "D"),
    (15000, "key", "L"),
    (15150, "bound", "load-list6"),
    (15300, "key", "6"),
    (15450, "bound", "confirm6-load"),
    (15600, "key", "RET"),
    (16200, "bound", "explore6"),
    (16500, "key", "SPACE"),               # plain transfer
    (17500, "bound", "transport-explore"),
    (17800, "key", "D"),
    (18100, "key", "S"),
    (18250, "bound", "save-list6"),
    (18400, "key", "6"),
    (18700, "key", "X"),
    (19000, "key", "R"),
    (19300, "key", "A"),
    (19600, "key", "Y"),
    (19750, "bound", "editor6"),
    (19900, "key", "RET"),
    (20050, "bound", "confirm6"),
    (20200, "key", "Y"),
    (20800, "bound", "explore-save6"),
    (21100, "key", "D"),
    (21400, "key", "L"),
    (21550, "bound", "load-list2"),
    (21700, "key", "2"),
    (21850, "bound", "confirm2-load"),
    (22000, "key", "RET"),
    (22900, "bound", "explore-restored"),
    (23200, "key", "D"),
    (23500, "key", "S"),
    (23650, "bound", "save-list1"),
    (23800, "key", "1"),
    (23950, "bound", "overwrite1"),
    (24100, "key", "RET"),
    (24250, "bound", "confirm1"),
    (24400, "key", "Y"),
    (24800, "bound", "explore-final"),
]

PHASES = [
    ("A-load1", 2100),
    ("B-camp", 3600),
    ("C-save2", 5500),
    ("D-saves345", 14500),
    ("E-transport", 20900),
    ("F-restore-save1", 25300),
]

# Checkpoint compare mode: exact-full, exact-noband (exact outside
# the portrait band), pm1-full (explore underlay), ui (explore UI).
CHECKPOINT_MODES = {
    "pregame": "exact-noband",
    "load-list": "exact-noband",
    "explore1": "ui",
    "camp-explore": "ui",
    "save-list2": "pm1",
    "overwrite2": "pm1",
    "confirm2": "pm1",
    "explore-save2": "ui",
    "save-list3": "pm1",
    "editor3": "pm1",
    "confirm3": "pm1",
    "explore-save3": "ui",
    "save-list4": "pm1",
    "editor4": "pm1",
    "confirm4": "pm1",
    "explore-save4": "ui",
    "save-list5": "pm1",
    "editor5": "pm1",
    "confirm5": "pm1",
    "explore-save5": "ui",
    "load-list6": "pm1",
    "confirm6-load": "pm1",
    "explore6": "ui",
    "transport-explore": "ui",
    "save-list6": "pm1",
    "editor6": "pm1",
    "confirm6": "pm1",
    "explore-save6": "ui",
    "load-list2": "pm1",
    "confirm2-load": "pm1",
    "explore-restored": "ui",
    "save-list1": "pm1",
    "overwrite1": "pm1",
    "confirm1": "pm1",
    "explore-final": "ui",
}

UI_RECTS = [(240, 86, 73, 71), (0, 144, 232, 56),
            (240, 8, 73, 56), (239, 67, 73, 16)]


# ---------------------------------------------------------------- B1 side

def run_b1_phase(root, binary, work, phase_name, cap):
    game = os.path.join(work, "game")
    stage(root, game)
    present = os.path.join(work, "present")
    os.makedirs(present)
    events = []
    bounds = []
    for tick, kind, val in TIMELINE:
        if tick > cap:
            continue
        if kind == "key":
            scan, asc = k(val)
            events.append((tick, f"{tick} key 0x{scan:02X} 0x{asc:02X}\n"))
        else:
            bounds.append((val, tick))
            # Park train like creation_compare (cursor out of the menu).
            for i in range(4):
                t = tick + i * 40
                events.append((t, f"{t} abs 1 8\n"))
    script_path = os.path.join(work, "script.txt")
    open(script_path, "w").write("".join(
        line for _t, line in sorted(events)))
    cmd = [binary, "--game", game, "--link", "--input-script", script_path,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", os.path.join(work, "audio.log"),
           "--ticks", str(cap), "--pin-dos-time", "3600"]
    print(f"B1[{phase_name}]: cap={cap}", flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=600, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, f"B1 {phase_name} run", "wall timeout")
        return {}, game
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    if not m:
        check(False, f"B1 {phase_name} summary", out[-200:])
        return {}, game
    ticks, frames, exited, code = map(int, m.groups())
    check(ticks == cap, f"B1 {phase_name} cap reached",
          f"ticks={ticks} frames={frames} exited={exited} code={code}")
    rows = []
    logp = os.path.join(work, "present.log")
    if os.path.exists(logp):
        for line in open(logp, errors="replace"):
            parts = line.split()
            if len(parts) >= 2:
                rows.append((int(parts[0]), int(parts[1])))
    settled = {}
    key_ticks = sorted(t for t, kind, _v in TIMELINE if kind == "key")
    for i, (name, at) in enumerate(bounds):
        # Settled frame: last present at/after the bound, before the
        # next key tick (creation_compare's rule).  Bounds sit
        # strictly between the entering key and the next key, so the
        # window holds exactly the intended state.
        nxt = min([t for t in key_ticks if t > at] + [cap])
        window = [fr for fr, tk in rows if at <= tk < nxt]
        if not window:
            check(False, f"B1 {phase_name} checkpoint {name}",
                  "no present in window")
            continue
        frame = window[-1]
        idxp = os.path.join(present, "frame_%05d.idx" % frame)
        pal = open(idxp[:-4] + ".pal", "rb").read()
        settled[name] = (open(idxp, "rb").read(), pal)
    return settled, game


# ---------------------------------------------------------------- B2 side

def decode_last_present(root, path):
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal, vw, vh, last = bytearray(W * H), bytearray(768), W, H, None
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


def snapshot_files(game, dest):
    os.makedirs(dest, exist_ok=True)
    for name in ["CURGAME", "SAVGAME"] + \
            [f"SAVGAME{i}" for i in range(1, 7)]:
        src = os.path.join(game, name)
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(dest, name))


# B2 abstract step list mirroring TIMELINE (same keys, log markers).
# Each: ("key", ch) | ("keywait", ch, "menu"|"done") | ("bound", name)
#       | ("phase", name) | ("sleep", seconds)
B2_STEPS = [
    ("bound", "pregame"),
    ("key", "L"),
    ("bound", "load-list"),
    ("key", "1"),
    ("keywait", "RET", "done"),
    ("bound", "explore1"),
    ("phase", "A-load1"),
    ("key", "R"),
    ("sleep", 5),
    ("bound", "camp-explore"),
    ("phase", "B-camp"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list2"),
    ("key", "2"),
    ("bound", "overwrite2"),
    ("key", "RET"),
    ("bound", "confirm2"),
    ("keywait", "Y", "done"),
    ("bound", "explore-save2"),
    ("phase", "C-save2"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list3"),
    ("key", "3"),
    ("key", "G"), ("key", "A"), ("key", "M"), ("key", "M"), ("key", "A"),
    ("bound", "editor3"),
    ("key", "RET"),
    ("bound", "confirm3"),
    ("keywait", "Y", "done"),
    ("bound", "explore-save3"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list4"),
    ("key", "4"),
    ("key", "D"), ("key", "E"), ("key", "L"), ("key", "T"), ("key", "A"),
    ("bound", "editor4"),
    ("key", "RET"),
    ("bound", "confirm4"),
    ("keywait", "Y", "done"),
    ("bound", "explore-save4"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list5"),
    ("key", "5"),
    ("key", "F"), ("key", "BS"),
    ("bound", "editor5"),
    ("key", "RET"),
    ("bound", "confirm5"),
    ("keywait", "Y", "done"),
    ("bound", "explore-save5"),
    ("phase", "D-saves345"),
    ("keywait", "D", "menu"),
    ("key", "L"),
    ("bound", "load-list6"),
    ("key", "6"),
    ("bound", "confirm6-load"),
    ("keywait", "RET", "done"),
    ("bound", "explore6"),
    ("key", "SPACE"),
    ("sleep", 4),
    ("bound", "transport-explore"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list6"),
    ("key", "6"),
    ("key", "X"), ("key", "R"), ("key", "A"), ("key", "Y"),
    ("bound", "editor6"),
    ("key", "RET"),
    ("bound", "confirm6"),
    ("keywait", "Y", "done"),
    ("bound", "explore-save6"),
    ("phase", "E-transport"),
    ("keywait", "D", "menu"),
    ("key", "L"),
    ("bound", "load-list2"),
    ("key", "2"),
    ("bound", "confirm2-load"),
    ("keywait", "RET", "done"),
    ("bound", "explore-restored"),
    ("keywait", "D", "menu"),
    ("key", "S"),
    ("bound", "save-list1"),
    ("key", "1"),
    ("bound", "overwrite1"),
    ("key", "RET"),
    ("bound", "confirm1"),
    ("keywait", "Y", "done"),
    ("bound", "explore-final"),
    ("phase", "F-restore-save1"),
]


def run_b2(root, binary, work, stop_after):
    game = os.path.join(work, "game")
    stage(root, game)
    log_path = os.path.join(game, "live.log")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    cmd = ["stdbuf", "-o0", "-e0", binary, game, "--tick-ms", "5"]
    print("B2:", " ".join(cmd), flush=True)
    log = open(log_path, "w")
    proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT,
                            env=env, cwd=root)
    seq = [0]
    settled = {}
    stream = None
    phases = {}
    snapdir = os.path.join(work, "phases")

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                          len(payload))
        seq[0] += 1
        body = hdr + payload
        stream.write(struct.pack("<II", 1000 + seq[0], len(body)) + body)
        stream.flush()

    def key(ch):
        scan, asc = k(ch)
        emit(3, bytes([0, 1, scan, asc]))

    def text():
        try:
            return open(log_path, errors="replace").read()
        except FileNotFoundError:
            return ""

    def wait_count(marker, count, timeout, stage_name):
        end = time.time() + timeout
        while time.time() < end:
            if text().count(marker) >= count:
                return True
            if proc.poll() is not None:
                break
            time.sleep(0.1)
        return check(False, f"B2 {stage_name}",
                     f"no {count}x {marker!r} (rc={proc.poll()})")

    def snap(name):
        emit(3, bytes([3]) + struct.pack("<HH", 1, 8))
        time.sleep(0.6)
        path = os.path.join(work, name + ".bin")
        shutil.copyfile(os.path.join(game, "OUTPUT.BIN"), path)
        got = decode_last_present(root, path)
        if got is None:
            check(False, f"B2 checkpoint {name}", "no 320x200 present")
        else:
            settled[name] = got

    ok = True
    try:
        ok = wait_count("play: intro start", 1, 30, "boot")
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0])); emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):
            key("ESC"); time.sleep(0.5); key("A")
            if wait_count("play: roster start", 1, 2, "roster open"):
                break
        else:
            ok = check(False, "B2 roster open", "ESC/A loop exhausted")
        if ok:
            time.sleep(2)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
                emit(3, bytes([0, 1, scan, asc])); time.sleep(1)
            for _ in range(4):
                key("D"); time.sleep(2)
                if text().count("play: roster start") <= \
                        text().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text(),
                       "B2 roster assigned", "expect party 6 7 8 0")
        if ok:
            ok = False
            for _ in range(3):
                key("E")
                if wait_count("play: ingamemenu start", 1, 25,
                              "pre-game menu"):
                    ok = True
                    break
            if not ok:
                check(False, "B2 pre-game menu", "E loop exhausted")
        # Master steps.  keywait arms its log-marker count before
        # sending the key, so a fast handler cannot be missed.
        for step in B2_STEPS:
            if not ok:
                break
            action, arg = step[0], step[1]
            if action == "key":
                key(arg); time.sleep(0.8 if arg not in ("RET", "Y")
                                     else 1.0)
            elif action == "keywait":
                marker = ("play: ingamemenu start" if step[2] == "menu"
                          else "play: ingamemenu done continue")
                target = text().count(marker) + 1
                key(arg)
                ok = wait_count(marker, target, 25, f"keywait {arg}")
                time.sleep(0.5)
            elif action == "sleep":
                time.sleep(arg)
            elif action == "bound":
                snap(arg)
            elif action == "phase":
                dest = os.path.join(snapdir, arg)
                snapshot_files(game, dest)
                phases[arg] = dest
                print(f"B2 phase {arg} snapshot", flush=True)
                if stop_after == arg:
                    break
        if ok and stop_after is None:
            emit(3, bytes([3]))
            try:
                rc = proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                rc = None
            ok = check(rc == 0, "B2 clean exit after quit", f"rc={rc}") \
                and ok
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
    return settled, phases, game


# ---------------------------------------------------------------- compare

def fields(data):
    out = {
        "name25": bytes(data[0:25]),
        "tf": u16(data, O_TF),
        "sound": u16(data, O_SOUND),
        "speed": u16(data, O_SPEED),
        "music": u16(data, O_MUSIC),
        "facing": u16(data, O_FACING),
        "x": u16(data, O_X), "y": u16(data, O_Y),
        "date": (u16(data, O_DAY), u16(data, O_MON), u16(data, O_YEAR)),
        "assigned": [u16(data, O_ASSIGNED + i * 2) for i in range(4)],
        "pool": [(u16(data, O_POOL + i * 4), u16(data, O_POOL + i * 4 + 2))
                 for i in range(6)],
        "members": {},
    }
    for r in ASSIGNED:
        b = slot_base(r)
        out["members"][r] = {
            "status": u16(data, b + STATUS),
            "hp": u16(data, b + CUR_MARK + HP),
            "mp": u16(data, b + CUR_MARK + MP),
            "pack_ids": [u16(data, b + PACK + i * 4) for i in range(8)],
        }
    return out


def compare_files(phase, game1, game2):
    names = ["CURGAME", "SAVGAME"] + [f"SAVGAME{i}" for i in range(1, 7)]
    for name in names:
        p1 = os.path.join(game1, name)
        p2 = os.path.join(game2, name)
        e1, e2 = os.path.exists(p1), os.path.exists(p2)
        if not check(e1 == e2, f"{phase} {name} existence B1==B2",
                     f"B1={e1} B2={e2}"):
            continue
        if not e1:
            continue
        d1 = open(p1, "rb").read()
        d2 = open(p2, "rb").read()
        if not check(len(d1) == len(d2), f"{phase} {name} size B1==B2",
                     f"B1={len(d1)} B2={len(d2)}"):
            continue
        if len(d1) != SAVE_SIZE:
            # Short/zero probe files: the staged prefix must survive
            # untouched until a save overwrites that slot.
            check(d1 == d2, f"{phase} {name} short-file bytes B1==B2",
                  f"B1={d1[:12]!r} B2={d2[:12]!r}")
            continue
        f1, f2 = fields(d1), fields(d2)
        # date is clock-volatile (see VOLATILE): reported, not asserted.
        print(f"  {phase} {name}: date B1={f1['date']} B2={f2['date']} "
              f"scene B1={u16(d1, O_SCENE):#x} B2={u16(d2, O_SCENE):#x}",
              flush=True)
        for fld in ("name25", "tf", "sound", "speed", "music", "facing",
                    "x", "y", "assigned", "pool"):
            check(f1[fld] == f2[fld], f"{phase} {name} field {fld} B1==B2",
                  f"B1={f1[fld]!r} B2={f2[fld]!r}")
        for r in ASSIGNED:
            for fld in ("status", "hp", "mp", "pack_ids"):
                check(f1["members"][r][fld] == f2["members"][r][fld],
                      f"{phase} {name} r{r} {fld} B1==B2",
                      f"B1={f1['members'][r][fld]!r} "
                      f"B2={f2['members'][r][fld]!r}")
        # Per-chunk diffs + full diff outside volatile words.
        # Lit-torch (id 9) pack counts burn per elapsed timer tick
        # (scene-clock pacing class): report both counts, exclude
        # the count words.  Cache entry 0 is B1 working-set spill
        # (see CACHE_HEAD): report nonzero counts, exclude the head.
        torch = []
        torch_off = set()
        for r in ASSIGNED:
            tb = slot_base(r)
            for i in range(8):
                off = tb + PACK + i * 4
                if u16(d1, off) == 9:
                    torch.append((r, i, u16(d1, off + 2),
                                  u16(d2, off + 2)))
                    torch_off.update((off + 2, off + 3))
        if torch:
            print(f"  {phase} {name}: torch counts (r,slot) "
                  f"B1/B2={torch}", flush=True)
        cache_nz = (sum(1 for i in range(CACHE_HEAD[0], CACHE_HEAD[1])
                        if d1[i]), sum(1 for i in range(CACHE_HEAD[0],
                                                        CACHE_HEAD[1])
                                       if d2[i]))
        if cache_nz != (0, 0):
            print(f"  {phase} {name}: cache head nonzero "
                  f"B1={cache_nz[0]} B2={cache_nz[1]} (working set)",
                  flush=True)
        diffs = [i for i in range(len(d1)) if d1[i] != d2[i]]
        bad = [i for i in diffs if not is_volatile(i)
               and i not in torch_off
               and not (CACHE_HEAD[0] <= i < CACHE_HEAD[1])]
        per = {}
        for cname, off, size in CHUNKS:
            per[cname] = sum(1 for i in bad if off <= i < off + size)
        print(f"  {phase} {name}: diffbytes={len(diffs)} "
              f"outside_volatile={len(bad)} per_chunk={per} "
              f"first={[hex(i) for i in bad[:16]]}", flush=True)
        check(not bad, f"{phase} {name} bytes equal outside volatile",
              f"first={[hex(i) for i in bad[:16]]} chunks={per}")


def region_diff(a, b, rect):
    x, y, w, h = rect
    total = 0
    for r in range(h):
        row1 = a[(y + r) * W + x:(y + r) * W + x + w]
        row2 = b[(y + r) * W + x:(y + r) * W + x + w]
        total += sum(1 for u, v in zip(row1, row2) if u != v)
    return total


def region_diff_pm1(a, b, rect):
    x, y, w, h = rect
    total = 0
    for r in range(h):
        row1 = a[(y + r) * W + x:(y + r) * W + x + w]
        row2 = b[(y + r) * W + x:(y + r) * W + x + w]
        total += sum(1 for u, v in zip(row1, row2) if abs(u - v) > 1)
    return total


def compare_presents(b1_by_phase, b2):
    for name, mode in CHECKPOINT_MODES.items():
        # B1 checkpoint lives in the earliest phase run that includes it.
        got1 = None
        for settled in b1_by_phase.values():
            if name in settled:
                got1 = settled[name]
                break
        got2 = b2.get(name)
        if got1 is None or got2 is None:
            check(False, f"checkpoint {name} settled",
                  f"B1={got1 is not None} B2={got2 is not None}")
            continue
        fb1, pal1 = got1
        fb2, pal2 = got2
        if mode == "ui":
            d = sum(region_diff(fb1, fb2, r) for r in UI_RECTS)
            check(d == 0, f"checkpoint {name} UI equal", f"diff={d}")
        elif mode == "pm1":
            d = region_diff_pm1(fb1, fb2, (0, 0, W, H))
            exact = region_diff(fb1, fb2, (0, 0, W, H))
            check(d == 0, f"checkpoint {name} full pm1 equal",
                  f"diff>1={d} exact={exact}")
        elif mode == "exact-noband":
            # Exact outside the portrait band (rows 147-196), which
            # the boot underlay paints from the route's party records
            # (B1 boot CURGAME vs B2 template roster).
            d = sum(region_diff(fb1, fb2, (0, y, W, 1))
                    for y in range(H) if not 147 <= y < 197)
            band = region_diff(fb1, fb2, (0, 147, W, 50))
            check(d == 0, f"checkpoint {name} full exact outside band",
                  f"diff={d} (band diff={band}, route portraits)")
        else:
            d = region_diff(fb1, fb2, (0, 0, W, H))
            check(d == 0, f"checkpoint {name} full exact", f"diff={d}")


def absolute_checks(phase, game):
    """Scenario outcomes that must hold on each side independently."""
    # Callers pass "<phase> (B2)" for the candidate side; dispatch on
    # the bare phase name so both sides actually run the checks.
    key_phase = phase[:-5] if phase.endswith(" (B2)") else phase

    def load(name):
        p = os.path.join(game, name)
        return open(p, "rb").read() if os.path.exists(p) else None

    if key_phase == "A-load1":
        cur = load("CURGAME")
        if cur and len(cur) == SAVE_SIZE:
            f = fields(cur)
            check(f["name25"].startswith(b"ALPHA"),
                  f"{phase} CURGAME is loaded slot1 (name)",
                  f"{f['name25'][:8]!r}")
            check(f["x"] == 166 and f["y"] == 36,
                  f"{phase} CURGAME pos==slot1", f"({f['x']},{f['y']})")
            check(all(f["members"][r]["hp"] == 1 for r in ASSIGNED),
                  f"{phase} CURGAME hp pre-camp", "")
    elif key_phase == "B-camp":
        cur = load("CURGAME")
        if cur and len(cur) == SAVE_SIZE:
            f = fields(cur)
            check(all(f["members"][r]["hp"] == 1 for r in ASSIGNED),
                  f"{phase} CURGAME hp NOT flushed by camp alone",
                  f"{[f['members'][r]['hp'] for r in ASSIGNED]}")
            check(f["pool"][:4] == [(54, 1)] * 4,
                  f"{phase} CURGAME pool NOT flushed by camp",
                  f"{f['pool'][:4]}")
    elif key_phase == "C-save2":
        s2 = load("SAVGAME2")
        cur = load("CURGAME")
        if s2 and len(s2) == SAVE_SIZE:
            f = fields(s2)
            check(f["name25"].startswith(b"BRAVO"),
                  f"{phase} SAVGAME2 keep-name BRAVO",
                  f"{f['name25'][:8]!r}")
            check(f["pool"] == [(0, 0)] * 6,
                  f"{phase} SAVGAME2 camped pool eaten", f"{f['pool']}")
            check(cur == s2, f"{phase} CURGAME==SAVGAME2 after save",
                  "byte compare")
    elif key_phase == "D-saves345":
        s1 = load("SAVGAME1")
        if s1 and len(s1) == SAVE_SIZE:
            f = fields(s1)
            check(all(f["members"][r]["hp"] == 1 for r in ASSIGNED),
                  f"{phase} SAVGAME1 still pre-camp original", "")
        s3 = load("SAVGAME3")
        if s3 and len(s3) == SAVE_SIZE:
            check(s3[:7] == b"GAMMA\x00.",
                  f"{phase} SAVGAME3 renamed GAMMA", f"{s3[:8]!r}")
        s4 = load("SAVGAME4")
        check(s4 == b"",
              f"{phase} SAVGAME4 untouched (digit corrupted to 0 by "
              f"slot3 scan overrun)", f"len={len(s4) if s4 else 0}")
        stray = load("SAVGAME")
        if stray and len(stray) == SAVE_SIZE:
            check(stray[:8] == b"DELTA\x00..",
                  f"{phase} digit-less SAVGAME holds the slot4 save",
                  f"{stray[:9]!r}")
        s5 = load("SAVGAME5")
        if s5 and len(s5) == SAVE_SIZE:
            check(s5[0] == 0, f"{phase} SAVGAME5 empty name byte0=0",
                  f"{s5[:8]!r}")
    elif key_phase == "E-transport":
        s6 = load("SAVGAME6")
        if s6 and len(s6) == SAVE_SIZE:
            f = fields(s6)
            check(f["name25"].startswith(b"XRAY"),
                  f"{phase} SAVGAME6 renamed XRAY", f"{f['name25'][:8]!r}")
            check((f["x"], f["y"]) == (659, 46),
                  f"{phase} SAVGAME6 transported pos",
                  f"({f['x']},{f['y']})")
            check(f["tf"] == 0x2004, f"{phase} SAVGAME6 tf low3:=4",
                  f"{f['tf']:#x}")
            check(visited(s6, 659, 46) and visited(s6, 48, 84),
                  f"{phase} SAVGAME6 visited dest+src", "")
    elif key_phase == "F-restore-save1":
        s1 = load("SAVGAME1")
        s2 = load("SAVGAME2")
        if s1 and len(s1) == SAVE_SIZE and s2:
            f = fields(s1)
            check(f["name25"].startswith(b"ALPHA"),
                  f"{phase} SAVGAME1 keep-name ALPHA",
                  f"{f['name25'][:8]!r}")
            check((f["x"], f["y"]) == (166, 36),
                  f"{phase} SAVGAME1 pos restored from slot2",
                  f"({f['x']},{f['y']})")
            check(f["pool"] == [(0, 0)] * 6,
                  f"{phase} SAVGAME1 camped pool restored",
                  f"{f['pool']}")
            f2 = fields(s2)
            check(f["members"] == f2["members"],
                  f"{phase} SAVGAME1 members == SAVGAME2 (load restore)",
                  "")


def short_scan_probe(root, b1_bin, b2_bin, work):
    """1..24-byte slot file: B1 fn_FileRead fatal (code 11) after
    fn_FileCreate truncates CURGAME (sub_01D84 order).  B2 mirrors:
    scan -1 -> yt2_error_abort(11), CURGAME left empty."""
    game = os.path.join(work, "game")
    stage(root, game)
    open(os.path.join(game, "SAVGAME5"), "wb").write(b"S" * 24)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script = os.path.join(work, "script.txt")
    open(script, "w").write("")
    cmd = [b1_bin, "--game", game, "--link", "--input-script", script,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--ticks", "100"]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=120, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "probe B1 short-scan fatal", "timeout")
        return
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    check(m is not None and m.groups() == ("0", "0", "1", "11") and
          "Problem with a SAVED GAME file." in out and
          os.path.getsize(os.path.join(game, "CURGAME")) == 0,
          "probe B1 short-scan fatal code11 + CURGAME truncated",
          f"summary={m.groups() if m else None} "
          f"curgame={os.path.getsize(os.path.join(game, 'CURGAME'))}")

    game2 = os.path.join(work, "game2")
    stage(root, game2)
    open(os.path.join(game2, "SAVGAME5"), "wb").write(b"S" * 24)
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    try:
        proc = subprocess.run([b2_bin, game2, "--tick-ms", "5"],
                              capture_output=True, text=True, timeout=30,
                              env=env, cwd=root)
        out = proc.stdout + proc.stderr
        rc = proc.returncode
    except subprocess.TimeoutExpired:
        check(False, "probe B2 short-scan fatal", "timeout")
        return
    check(rc == 11 and "Problem with a SAVED GAME file." in out and
          os.path.getsize(os.path.join(game2, "CURGAME")) == 0,
          "probe B2 short-scan fatal code11 + CURGAME truncated",
          f"rc={rc} curgame="
          f"{os.path.getsize(os.path.join(game2, 'CURGAME'))} out={out[:80]!r}")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 saveload gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-saveload)")
    ap.add_argument("--stop-after", help="stop after PHASE (debug)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"saveload_compare: {label} binary missing: {path}")
    phases = PHASES
    if args.stop_after:
        names = [n for n, _c in PHASES]
        if args.stop_after not in names:
            raise SystemExit(f"saveload_compare: unknown phase {args.stop_after}")
        phases = PHASES[:names.index(args.stop_after) + 1]
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-saveload")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    print(f"B1 oracle: {b1_bin}\nB2 candidate: {b2_bin}", flush=True)

    b1_by_phase = {}
    b1_games = {}
    for pname, cap in phases:
        settled, game = run_b1_phase(
            root, b1_bin, os.path.join(run_dir, "b1", pname), pname, cap)
        b1_by_phase[pname] = settled
        b1_games[pname] = game
    b2_settled, b2_phases, b2_game = run_b2(
        root, b2_bin, os.path.join(run_dir, "b2"), args.stop_after)

    for pname, _cap in phases:
        print(f"=== phase {pname} ===", flush=True)
        absolute_checks(pname, b1_games[pname])
        if pname in b2_phases:
            absolute_checks(pname + " (B2)", b2_phases[pname])
            compare_files(pname, b1_games[pname], b2_phases[pname])
        else:
            check(False, f"{pname} B2 phase snapshot exists", pname)
    if args.stop_after is None:
        compare_presents(b1_by_phase, b2_settled)
        short_scan_probe(root, b1_bin, b2_bin,
                         os.path.join(run_dir, "probe-short"))
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: save to slots 1-6 (keep-name, overwrite-editor rename, "
          "zero-length and short-file slots, empty name), load slot "
          "restore of party+objects/levels/world/cache chunks after "
          "camp and after a plain transport, CURGAME writeback at "
          "load/save/transport vs camp-no-flush, slot-scan/empty-slot "
          "paints, and menu presents.  Volatile: clock words "
          "0x9C..0xA4, rotation window 0x132..0x1EC, lit-torch pack "
          "counts, and cache entry 0 (B1 working-set spill).  "
          "Pregame/first load-list portraits are route records "
          "(band excluded).  Clicks, camp "
          "presents, combat-menu mask and NEWGAME/DOS exits are not "
          "covered.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
