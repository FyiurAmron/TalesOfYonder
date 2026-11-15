#!/usr/bin/env python3
"""Paired creation/roster gate 2: the paths creation_compare misses.

Native B1-C vs B2, same scripted route from a clean game directory
(reference CURGAME + WORLD.DAT + PICTURES.VGA):

  title C -> MAGE (G) -> portrait 1 -> sheet -> R reroll ->
  I items: sling+dagger to equipment, meat+bag to the PACK ->
  right-click meat pack cell (examine: no-op present in
  creation), right-click sling (plain miss), right-click bag
  (container opens), right-click cell 9 (closes) ->
  N name (PAL) -> preview -> C class re-pick -> P PALADIN
  (rerolls) -> K keep (Paladin spell grant) ->
  (B1 auto-opens creation 2; B2 takes a title C) ->
  MONK (O) -> portrait 1 -> sheet (RNG stream continues across
  creations in B1) -> I -> N name (MONK) -> preview -> K keep ->
  (B1 only: Q quits the third creation it auto-opens) ->
  A roster: D empty-party DONE (back to title, reopen) ->
  toggles 1/6/7/8 (party full) -> toggle 2 buzzes ->
  toggle 6 off -> toggle 2 on -> toggle 2 off ->
  F2 MONK sheet -> D delete-confirm -> Y CONFIRMED delete ->
  slot-9 portrait click sheet (JOSEPHINE/DRUID) -> R back ->
  D done (assigned 1,0,7,8 compacts to 1,7,8,0) ->
  E embark -> pre-game menu -> ESC explore -> D menu -> S save
  slot 1 (sshot stage-A flow).

B1-C (build/c/yt2game, the only oracle): --link --input-script
guest-tick keys/moves/buttons, --no-sound, --pin-dos-time 0x1234.
Completion is the ordered checkpoint frames in the present log
plus the written SAVGAME1, never a wall-clock timeout.

B2 (candidate yt2p-play): folder link (INPUT.BIN/OUTPUT.BIN),
log-marker stages, --pin-dos-time 0x1234 (the B2 mirror of B1's
pin; without it creation seeds from the wall PIT and the sheet
stats can never match), YT2_MODE scrubbed and SOUND/BLASTER set
empty (B2's explicit no-sound boot, matching B1 --no-sound). The
run ends on the protocol quit + process exit 0 after the
SAVGAME1 marker.

Comparison: settled indexed framebuffers per checkpoint on UI
regions (LEFT panel / RIGHT stats panel / FULL), with per-side
change/no-change assertions against the previous checkpoint (the
party-full buzz and the creation right-clicks must NOT move the
frame), roster/creation log markers, and the SAVGAME1 party
block: assigned array, slot-0 (PALADIN) and slot-6..9 records
byte-equal, slot-1 (deleted MONK) all-zero, Paladin spell grant
(status bit, spellbook) and pack/equipment ids asserted
absolutely on both saves; the party block is also compared
outside the volatile header words (scene word and the
palette-rotation window it indexes, 0x132..0x1EC).

    python3 engine/port/tests/roster2_compare.py [--b1 BIN] [--b2 BIN]
                                                 [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-roster2;
nothing is ever deleted.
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

# UI regions: (x, y, w, h)
LEFT = (0, 25, 112, 175)
RIGHT = (112, 0, 208, 200)
FULL = (0, 0, 320, 200)

# (checkpoint, regions, expect_change_vs_previous_checkpoint)
# True/False assert per-side change/no-change vs the previous
# checkpoint on the listed regions; None skips the change check
# (flow hops where the previous settled frame is another screen).
CHECKPOINTS = [
    ("class", [LEFT], None),
    ("mage-portrait", [LEFT], True),
    ("mage-sheet", [LEFT, RIGHT], True),
    ("mage-sheet-reroll", [RIGHT], True),
    ("items", [LEFT], True),
    ("items-loaded", [LEFT, RIGHT], True),
    ("items-rclick-meat", [LEFT, RIGHT], False),
    ("items-rclick-sling", [LEFT, RIGHT], False),
    ("items-bag-open", [RIGHT], True),
    ("items-bag-closed", [RIGHT], True),
    ("name-empty", [LEFT], True),
    ("name-pal", [LEFT], True),
    ("preview-mage", [LEFT, RIGHT], True),
    ("preview-class-repick", [LEFT], True),
    ("preview-paladin", [LEFT, RIGHT], True),
    ("char2-class", [LEFT], None),
    ("monk-portrait", [LEFT], True),
    ("monk-sheet", [LEFT, RIGHT], True),
    ("monk-items", [LEFT], True),
    ("monk-name", [LEFT], True),
    ("monk-name-typed", [LEFT], True),
    ("monk-preview", [LEFT, RIGHT], True),
    ("roster-grid", [FULL], None),
    # Empty DONE settles on the title menu, whose castle palette
    # rotation phase follows guest vs wall ticks (86 px migrate by
    # more than the pm1 band): the settled-frame existence plus the
    # reopened-grid equality below carry this checkpoint.
    ("roster-empty-done", [], None),
    ("roster-grid2", [FULL], None),
    ("roster-1", [FULL], True),
    ("roster-6", [FULL], True),
    ("roster-7", [FULL], True),
    ("roster-8", [FULL], True),
    ("roster-full-buzz", [FULL], False),
    ("roster-6off", [FULL], True),
    ("roster-2on", [FULL], True),
    ("roster-2off", [FULL], True),
    ("roster-sheet2", [LEFT, RIGHT], True),
    ("roster-confirm2", [LEFT], True),
    ("roster-grid3", [FULL], True),
    ("roster-sheet9", [LEFT, RIGHT], True),
    ("roster-grid4", [FULL], True),
    ("pregame-menu", [FULL], None),
    ("explore-menu", [FULL], None),
    ("save-list", [FULL], None),
    ("save-confirm", [FULL], None),
    ("explore-menu2", [FULL], None),
]

SCAN = {"ESC": 0x01, "ENTER": 0x1C, "BS": 0x0E}
for ch in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":
    SCAN[ch] = {"1": 0x02, "2": 0x03, "3": 0x04, "4": 0x05, "5": 0x06,
                "6": 0x07, "7": 0x08, "8": 0x09, "9": 0x0A}.get(
        ch, {"A": 0x1E, "B": 0x30, "C": 0x2E, "D": 0x20, "E": 0x12,
             "F": 0x21, "G": 0x22, "H": 0x23, "I": 0x17, "J": 0x24,
             "K": 0x25, "L": 0x26, "M": 0x32, "N": 0x31, "O": 0x18,
             "P": 0x19, "Q": 0x10, "R": 0x13, "S": 0x1F, "T": 0x14,
             "U": 0x16, "V": 0x2F, "W": 0x11, "X": 0x2D, "Y": 0x15,
             "Z": 0x2C}.get(ch))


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
            raise SystemExit("roster2_compare: repo root not found")
        cur = os.path.dirname(cur)


def stage(root, game):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("CURGAME", "WORLD.DAT", "PICTURES.VGA", "CH2.BAT"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))


def fnv(data):
    value = 0xCBF29CE484222325
    for byte in data:
        value ^= byte
        value = (value * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def region_bytes(fb, region):
    x, y, w, h = region
    return b"".join(fb[(y + r) * W + x:(y + r) * W + x + w] for r in range(h))


def region_diff(a, b, region):
    ra, rb = region_bytes(a, region), region_bytes(b, region)
    return sum(1 for u, v in zip(ra, rb) if u != v)


# Explore-menu checkpoints sit over the live room frame, whose
# stone-border texture steps by one index with the rotation phase
# (guest ticks vs wall ticks): compare those with a +-1 index
# tolerance, like the stairs gate's sky-drift bound.
PM1_CHECKPOINTS = {"explore-menu", "save-list", "save-confirm",
                   "explore-menu2"}


def region_diff_pm1(a, b, region):
    ra, rb = region_bytes(a, region), region_bytes(b, region)
    return sum(1 for u, v in zip(ra, rb) if abs(u - v) > 1)


# ---------------------------------------------------------------- B1 side

class B1Script:
    def __init__(self):
        self.events = []          # (tick, text)
        self.tick = 300
        self.bounds = []          # (checkpoint, action_tick)
        self.actions = []         # every action start (settle windows)

    def key(self, ch, gap=350):
        asc = {"ESC": 0x1B, "ENTER": 0x0D, "BS": 0x08}.get(
            ch, ord(ch) if len(ch) == 1 else 0)
        at = self.tick
        self.actions.append(at)
        self.events.append((at, f"{at} key 0x{SCAN[ch]:02X} 0x{asc:02X}"))
        self.tick += gap
        return at

    def park(self, at, start=80):
        # The link drops mouse events delivered nested/in-tick
        # (phase-dependent, see tests/sshot/b1.py), so park at
        # (1,8) with an abs train instead of one relative move.
        for i in range(6):
            tick = at + start + i * 40
            self.events.append((tick, f"{tick} abs 1 8"))

    def checkpoint(self, name, at, park_start=80):
        self.park(at, park_start)
        self.bounds.append((name, at))

    def click_take(self, dy):
        # m5-style home + row move + press; the home move repeats
        # (idempotent at the clamp) because single mouse events
        # drop phase-dependently in the link (sshot b1.py).
        at = self.tick
        self.actions.append(at)
        for dt, text in ((0, "move -400 -250"), (10, "move -400 -250"),
                         (20, "move -400 -250"), (40, f"move 49 {dy}"),
                         (60, "button 0 1"), (80, "button 0 0")):
            self.events.append((at + dt, f"{at + dt} {text}"))
        self.tick += 280
        return at

    def click_drop(self, dx, dy, after=500, press_dt=30):
        at = self.tick
        self.actions.append(at)
        for dt, text in ((0, f"move {dx} {dy}"),
                         (press_dt, "button 0 1"),
                         (press_dt + 20, "button 0 0")):
            self.events.append((at + dt, f"{at + dt} {text}"))
        self.tick += after
        return at

    def rclick_abs_train(self, x, y, presses=4):
        # Right-button (index 2) abs train. Repeated presses on a
        # pack bag cell are idempotent (once staged, the cell hits
        # the bag's empty staged contents and misses); on meat /
        # plain gear every press is an examined/miss no-op; on
        # the cell-9 close cell the first press closes and the
        # rest miss. So a train is safe where a single press is
        # not (phase-dependent drops in the link).
        at = self.tick
        self.actions.append(at)
        for n in range(presses):
            base = at + n * 60
            self.events.append((base, f"{base} abs {x} {y}"))
            self.events.append((base + 30, f"{base + 30} button 2 1"))
            self.events.append((base + 33, f"{base + 33} button 2 0"))
        self.tick += presses * 60 + 240
        return at

    def click_abs_train(self, x, y, presses=6):
        # Idempotent press train (sshot pattern) at an absolute
        # position; later presses land on the sheet viewer, which
        # ignores clicks outside its DELETE/RETURN rows.
        at = self.tick
        self.actions.append(at)
        for n in range(presses):
            base = at + n * 60
            self.events.append((base, f"{base} abs {x} {y}"))
            self.events.append((base + 30, f"{base + 30} button 0 1"))
            self.events.append((base + 33, f"{base + 33} button 0 0"))
        self.tick += presses * 60 + 240
        return at


def run_b1(root, binary, work):
    game = os.path.join(work, "game")
    stage(root, game)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script = build_b1_script()
    script_path = os.path.join(work, "script.txt")
    open(script_path, "w").write(script["text"])
    cap = script["cap"]
    cmd = [binary, "--game", game, "--link", "--input-script", script_path,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--ticks", str(cap), "--no-sound", "--pin-dos-time", "0x1234"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=900, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "B1-C run completed", "wall timeout")
        return {}, game
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    if not m:
        check(False, "B1-C summary line", out[-300:])
        return {}, game
    ticks, frames, exited, code = map(int, m.groups())
    check(ticks == cap and exited == 0 and code == 0,
          "B1-C deterministic cap reached (markers next)",
          f"ticks={ticks}/{cap} frames={frames} exited={exited} code={code}")
    rows = []
    for line in open(os.path.join(work, "present.log")):
        parts = line.split()
        if len(parts) == 4:
            rows.append((int(parts[0]), int(parts[1])))
    settled = {}
    for name, at in script["bounds"]:
        nxt = min([a for a in script["actions"] if a > at] + [cap])
        window = [fr for fr, tk in rows if at <= tk < nxt]
        if not window:
            check(False, f"B1 checkpoint {name}", "no present in window")
            continue
        frame = window[-1]
        settled[name] = open(os.path.join(
            present, "frame_%05d.idx" % frame), "rb").read()
    return settled, game


def build_b1_script():
    s = B1Script()
    SCAN["F1"] = 0x3B
    SCAN["F2"] = 0x3C
    s.key("ESC", 250)
    at = s.key("C")
    s.checkpoint("class", at)
    at = s.key("G")               # MAGE
    s.checkpoint("mage-portrait", at)
    at = s.key("1")
    s.checkpoint("mage-sheet", at)
    at = s.key("R")
    s.checkpoint("mage-sheet-reroll", at)
    at = s.key("I")
    s.checkpoint("items", at)
    # Three take/drop cycles per item: a dropped press leaves
    # the item carried or ghost-carried, and the next cycle's
    # putback/pickup/drop converges back to taken (and a landed
    # cycle replays as an occupied-cell swap no-op). Drop
    # relatives are calibrated like creation_compare's pair:
    # registered = (57+dx, take_dy+16+dy).
    #   sling row1 -> equip cell 10, dagger row2 -> equip cell 12,
    #   meat row8 -> pack cell 1, bag row7 -> pack cell 2.
    # Press phases calibrated against the oracle: at the default
    # +30 the sling drop press misses in every cycle (run 1: B1
    # equip[0] empty, pack/equipment otherwise correct) while
    # dagger/meat/bag land; +47 lands the sling (run 2). Spacing
    # stays fixed -- jittering the cycle spacing moved the bag
    # drop presses off their landing phase (run 2).
    for item_index, (tdy, ddx, ddy) in enumerate(
            ((37, 65, 78), (53, 65, 101), (149, 68, -96), (133, 86, -80))):
        for cycle in range(3):
            s.click_take(tdy)
            last = item_index == 3 and cycle == 2
            at = s.click_drop(ddx, ddy, after=1000 if last else 500,
                              press_dt=47 if item_index == 0 else 30)
    s.checkpoint("items-loaded", at, park_start=500)
    # Right-clicks in creation (arrow cursor after the drops):
    # meat pack cell = examined no-op, sling cell = plain miss,
    # bag pack cell = container opens, cell 9 = closes it.
    at = s.rclick_abs_train(125, 69)
    s.checkpoint("items-rclick-meat", at, park_start=420)
    at = s.rclick_abs_train(123, 131)
    s.checkpoint("items-rclick-sling", at, park_start=420)
    at = s.rclick_abs_train(143, 69)
    s.checkpoint("items-bag-open", at, park_start=420)
    at = s.rclick_abs_train(160, 103)
    s.checkpoint("items-bag-closed", at, park_start=420)
    at = s.key("N")
    s.checkpoint("name-empty", at)
    for ch in "PA":
        s.key(ch, 90)
    at = s.key("L", 350)
    s.checkpoint("name-pal", at)
    at = s.key("ENTER")
    s.checkpoint("preview-mage", at)
    at = s.key("C")               # preview CLASS re-pick
    s.checkpoint("preview-class-repick", at)
    at = s.key("P")               # PALADIN: rerolls, back to preview
    s.checkpoint("preview-paladin", at)
    # Keep -> B1 auto-opens creation 2 at its class screen; the
    # C below is inert there (no class key C) while on B2 it
    # starts creation 2 from the title.
    s.key("K", 500)
    at = s.key("C")
    s.checkpoint("char2-class", at)
    at = s.key("O")               # MONK
    s.checkpoint("monk-portrait", at)
    at = s.key("1")
    s.checkpoint("monk-sheet", at)
    at = s.key("I")
    s.checkpoint("monk-items", at)
    at = s.key("N")
    s.checkpoint("monk-name", at)
    for ch in "MON":
        s.key(ch, 90)
    at = s.key("K", 300)
    s.checkpoint("monk-name-typed", at)
    at = s.key("ENTER")
    s.checkpoint("monk-preview", at)
    # Keep -> B1 auto-opens creation 3; Q quits it to the title
    # menu (prompt A, as in creation_compare).
    s.key("K", 500)
    s.key("Q", 200)
    at = s.key("A")
    s.checkpoint("roster-grid", at)
    at = s.key("D")               # empty-party DONE -> title
    s.checkpoint("roster-empty-done", at)
    at = s.key("A")
    s.checkpoint("roster-grid2", at)
    for name, ch in (("roster-1", "1"), ("roster-6", "6"),
                     ("roster-7", "7"), ("roster-8", "8")):
        at = s.key(ch)
        s.checkpoint(name, at)
    at = s.key("2")               # party full: buzz, no change
    s.checkpoint("roster-full-buzz", at)
    at = s.key("6")               # toggle SQUIRE off
    s.checkpoint("roster-6off", at)
    at = s.key("2")               # toggle MONK on (takes the hole)
    s.checkpoint("roster-2on", at)
    at = s.key("2")               # toggle MONK off again
    s.checkpoint("roster-2off", at)
    at = s.key("F2")              # MONK sheet
    s.checkpoint("roster-sheet2", at)
    at = s.key("D")
    s.checkpoint("roster-confirm2", at)
    at = s.key("Y")               # CONFIRMED deletion
    s.checkpoint("roster-grid3", at)
    # Slot-9 (JOSEPHINE) sheet opens by portrait click (F8/F9
    # are intercepts in the roster poll on both sides).
    at = s.click_abs_train(234, 141)
    s.checkpoint("roster-sheet9", at, park_start=420)
    at = s.key("R")
    s.checkpoint("roster-grid4", at)
    s.key("D", 200)               # DONE: [1,0,7,8] -> [1,7,8,0]
    at = s.key("E")
    s.checkpoint("pregame-menu", at)
    s.key("ESC", 400)             # continue -> explore
    at = s.key("D")               # explore in-game menu
    s.checkpoint("explore-menu", at)
    at = s.key("S")
    s.checkpoint("save-list", at)
    s.key("1", 350)
    at = s.key("ENTER")
    s.checkpoint("save-confirm", at)
    at = s.key("ENTER", 400)      # confirm: writes SAVGAME1
    s.checkpoint("explore-menu2", at)
    s.key("ESC", 400)             # close menu -> explore
    cap = s.tick + 2000
    text = "".join(line + "\n" for _, line in sorted(s.events))
    return {"text": text, "bounds": s.bounds, "cap": cap,
            "actions": s.actions}


# ---------------------------------------------------------------- B2 side

def decode_last_present(path):
    """Final 320x200 indexed frame of an OUTPUT.BIN (stairs decoder)."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "../../../tools/stream"))
    import replay
    fb, vw, vh, last = bytearray(W * H), W, H, None
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family == 1 and body:
            kind = body[0]
            if kind == 0:
                vw, vh = struct.unpack_from("<HH", body, 1)[:2]
                fb = bytearray(vw * vh)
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
                    last = bytes(fb)
            elif kind == 4:
                fb[:] = b"\x00" * (vw * vh)
    return last


def run_b2(root, binary, work):
    game = os.path.join(work, "game")
    stage(root, game)
    log_path = os.path.join(game, "live.log")
    # Explicit empty SOUND/BLASTER selects B2's no-sound boot path,
    # matching B1 --no-sound (boot sound words, menu rows, music id).
    env = {k: v for k, v in os.environ.items() if k != "YT2_MODE"}
    env["SOUND"] = ""
    env["BLASTER"] = ""
    cmd = ["stdbuf", "-o0", "-e0", binary, game, "--tick-ms", "5",
           "--pin-dos-time", "0x1234"]
    print("B2:", " ".join(cmd), flush=True)
    log = open(log_path, "w")
    proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT,
                            env=env, cwd=root)
    seq = [0]
    settled = {}
    stream = None

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                          len(payload))
        seq[0] += 1
        body = hdr + payload
        stream.write(struct.pack("<II", 1000 + seq[0], len(body)) + body)
        stream.flush()

    def key_scan(scan, asc):
        emit(3, bytes([0, 1, scan, asc]))

    def key(ch):
        asc = {"ESC": 0x1B, "ENTER": 0x0D, "BS": 0x08}.get(
            ch, ord(ch) if len(ch) == 1 else 0)
        key_scan(SCAN[ch], asc)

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
        emit(3, bytes([3]) + struct.pack("<HH", 1, 8))   # park cursor
        time.sleep(0.7)
        path = os.path.join(work, name + ".bin")
        shutil.copyfile(os.path.join(game, "OUTPUT.BIN"), path)
        fb = decode_last_present(path)
        if fb is None:
            check(False, f"B2 checkpoint {name}", "no 320x200 present")
        else:
            settled[name] = fb

    def click(x, y):
        emit(3, bytes([3]) + struct.pack("<HH", x, y))
        time.sleep(0.4)
        emit(3, bytes([2, 0, 1]))
        time.sleep(0.03)
        emit(3, bytes([2, 0, 0]))
        time.sleep(0.9)

    def rclick(x, y):
        emit(3, bytes([3]) + struct.pack("<HH", x, y))
        time.sleep(0.4)
        emit(3, bytes([2, 2, 1]))
        time.sleep(0.03)
        emit(3, bytes([2, 2, 0]))
        time.sleep(0.9)

    def step(name, fn, marker=None, count=1, timeout=30):
        fn()
        if marker and not wait_count(marker, count, timeout, name):
            return False
        time.sleep(0.4)
        snap(name)
        return True

    ok = True
    try:
        ok = wait_count("play: intro start", 1, 30, "boot")
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0])); emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):       # ESC to title, C into creation
            key("ESC"); time.sleep(0.5); key("C")
            if wait_count("play: create start", 1, 2, "create open"):
                break
        else:
            ok = check(False, "B2 create open", "ESC/C loop exhausted")
        if ok:
            snap("class")
            ok = step("mage-portrait", lambda: key("G"))
        if ok:
            ok = step("mage-sheet", lambda: key("1"),
                      "play: create sheet", 1)
        if ok:
            ok = step("mage-sheet-reroll", lambda: key("R"))
        if ok:
            ok = step("items", lambda: key("I"), "play: create items", 1)
        if ok:
            click(50, 45); click(115, 123)      # sling -> equip 10
            click(50, 61); click(115, 162)      # dagger -> equip 12
            click(50, 157); click(117, 61)      # meat -> pack 1
            click(50, 141); click(135, 61)      # bag -> pack 2
            snap("items-loaded")
            rclick(125, 69)                     # meat: examined no-op
            snap("items-rclick-meat")
            rclick(123, 131)                    # sling: plain miss
            snap("items-rclick-sling")
            rclick(143, 69)                     # bag: container opens
            # Second press on the staged bag cell: mirrors the B1
            # train's repeated presses (each re-resolves the staged
            # cell into the persisted flags ladder, 0x100 for stage
            # 2, and misses on the empty staged cell). Without it
            # the saved flags word differs by that transient bit.
            rclick(143, 69)
            snap("items-bag-open")
            rclick(160, 103)                    # cell 9: closes it
            snap("items-bag-closed")
            ok = step("name-empty", lambda: key("N"),
                      "play: create name", 1)
        if ok:
            for ch in "PAL":
                key(ch); time.sleep(0.25)
            snap("name-pal")
            ok = step("preview-mage", lambda: key("ENTER"),
                      "play: create preview", 1)
        if ok:
            ok = step("preview-class-repick", lambda: key("C"))
        if ok:
            ok = step("preview-paladin", lambda: key("P"),
                      "play: create preview", 2)
        if ok:
            key("K")
            ok = wait_count("play: create done", 1, 30, "create keep")
            time.sleep(0.5)
        if ok:
            # B2 returned to the title; B1 auto-opened creation 2
            # (the same C is inert there).
            key("C")
            ok = wait_count("play: create start", 2, 30, "create2 open")
            time.sleep(0.4)
            snap("char2-class")
            ok = step("monk-portrait", lambda: key("O"))
        if ok:
            ok = step("monk-sheet", lambda: key("1"),
                      "play: create sheet", 2)
        if ok:
            ok = step("monk-items", lambda: key("I"),
                      "play: create items", 2)
        if ok:
            ok = step("monk-name", lambda: key("N"),
                      "play: create name", 2)
        if ok:
            for ch in "MONK":
                key(ch); time.sleep(0.25)
            snap("monk-name-typed")
            ok = step("monk-preview", lambda: key("ENTER"),
                      "play: create preview", 3)
        if ok:
            key("K")
            ok = wait_count("play: create done", 2, 30, "create2 keep")
            time.sleep(0.5)
            # No Q here: B1 needs it to quit its auto-opened third
            # creation, but on the B2 title menu Q quits the game.
            time.sleep(0.6)
        if ok:
            ok = step("roster-grid", lambda: key("A"),
                      "play: roster start", 1, 40)
        if ok:
            key("D")                # empty-party DONE -> title
            ok = wait_count("play: roster done party 0 0 0 0", 1, 30,
                            "roster empty done")
            time.sleep(0.4)
            snap("roster-empty-done")
        if ok:
            ok = step("roster-grid2", lambda: key("A"),
                      "play: roster start", 2, 40)
        if ok:
            ok = step("roster-1", lambda: key("1"))
        if ok:
            ok = step("roster-6", lambda: key("6"))
        if ok:
            ok = step("roster-7", lambda: key("7"))
        if ok:
            ok = step("roster-8", lambda: key("8"))
        if ok:
            ok = step("roster-full-buzz", lambda: key("2"))
        if ok:
            ok = step("roster-6off", lambda: key("6"))
        if ok:
            ok = step("roster-2on", lambda: key("2"))
        if ok:
            ok = step("roster-2off", lambda: key("2"))
        if ok:
            ok = step("roster-sheet2", lambda: key_scan(0x3C, 0),
                      "play: roster sheet", 1)
        if ok:
            ok = step("roster-confirm2", lambda: key("D"),
                      "play: roster confirm", 1)
        if ok:
            ok = step("roster-grid3", lambda: key("Y"),
                      "play: roster grid", 1)
        if ok:
            click(234, 141)       # slot-9 portrait (F9 is help)
            ok = wait_count("play: roster sheet", 2, 30, "roster-sheet9")
            time.sleep(0.4)
            snap("roster-sheet9")
        if ok:
            ok = step("roster-grid4", lambda: key("R"),
                      "play: roster grid", 2)
        if ok:
            key("D")
            ok = wait_count("play: roster done party 1 7 8 0", 1, 30,
                            "roster done")
        if ok:
            ok = step("pregame-menu", lambda: key("E"),
                      "play: ingamemenu start", 1, 40)
        if ok:
            key("ESC")            # pre-game menu -> explore
            ok = wait_count("play: explore start", 1, 40, "explore")
        if ok:
            ok = step("explore-menu", lambda: key("D"),
                      "play: ingamemenu start", 2, 40)
        if ok:
            ok = step("save-list", lambda: key("S"))
        if ok:
            key("1"); time.sleep(0.8)
            ok = step("save-confirm", lambda: key("ENTER"))
        if ok:
            key("ENTER")
            save_path = os.path.join(game, "SAVGAME1")
            end = time.time() + 60
            while time.time() < end and not os.path.exists(save_path):
                if proc.poll() is not None:
                    break
                time.sleep(0.2)
            ok = check(os.path.exists(save_path), "B2 SAVGAME1 written",
                       "marker file after save confirm")
            if ok:
                snap("explore-menu2")
        if ok:
            emit(3, bytes([3]))    # protocol quit -> clean exit
            try:
                rc = proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                rc = None
            ok = check(rc == 0, "B2 clean exit after quit",
                       f"rc={rc}")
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
    return settled, game


# ---------------------------------------------------------------- compare

def compare(b1, b2, game1, game2):
    prev_name = None
    for name, regions, expect_change in CHECKPOINTS:
        f1, f2 = b1.get(name), b2.get(name)
        if f1 is None or f2 is None:
            check(False, f"checkpoint {name} settled",
                  f"B1={'yes' if f1 else 'no'} B2={'yes' if f2 else 'no'}")
            prev_name = name
            continue
        all_ok = True
        for region in regions:
            if name in PM1_CHECKPOINTS:
                d = region_diff_pm1(f1, f2, region)
                label = f"diff>1={d} (pm1 exact={region_diff(f1, f2, region)})"
            else:
                d = region_diff(f1, f2, region)
                label = f"diff={d}"
            h1 = "%016X" % fnv(region_bytes(f1, region))
            h2 = "%016X" % fnv(region_bytes(f2, region))
            all_ok = all_ok and d == 0
            print(f"  {name} region={region} {label} B1={h1} B2={h2}",
                  flush=True)
            if d and region == FULL and d <= 40:
                # Small residues on FULL checkpoints: name the
                # pixels so a tolerance decision is evidence-based.
                coords = [(i % W, i // W, f1[i], f2[i])
                          for i in range(W * H)
                          if abs(f1[i] - f2[i]) > (1 if name in
                                                  PM1_CHECKPOINTS else 0)]
                print(f"  {name} diff coords (x,y,B1,B2): {coords[:16]}",
                      flush=True)
        check(all_ok, f"checkpoint {name} regions equal (B1 vs B2)",
              f"regions={regions}")
        if expect_change is not None and prev_name \
                and b1.get(prev_name) is not None \
                and b2.get(prev_name) is not None:
            # At least one listed region must change per side
            # (multi-region checkpoints legitimately change only
            # one of their panels, e.g. rename vs re-roll); with
            # expect_change False NO region may move on either
            # side (party-full buzz, creation right-clicks).
            moved1 = [region_diff(b1[prev_name], f1, r) for r in regions]
            moved2 = [region_diff(b2[prev_name], f2, r) for r in regions]
            if expect_change:
                if not any(moved1) or not any(moved2):
                    check(False, f"checkpoint {name} link-changed",
                          f"B1diffs={moved1} B2diffs={moved2} "
                          f"(input may have been lost on a side)")
            else:
                if any(moved1) or any(moved2):
                    check(False, f"checkpoint {name} no-change",
                          f"B1diffs={moved1} B2diffs={moved2} "
                          f"(frame moved on a buzz/no-op checkpoint)")
        prev_name = name

    # Empty-party DONE left the roster untouched: the reopened grid
    # equals the first grid on each side.
    for label, frames in (("B1", b1), ("B2", b2)):
        if frames.get("roster-grid") is not None \
                and frames.get("roster-grid2") is not None:
            d = region_diff(frames["roster-grid"], frames["roster-grid2"],
                            FULL)
            check(d == 0, f"{label} roster grid restored after empty DONE",
                  f"diff={d}")

    # Save state: SAVGAME1 party block + roster records.
    saves = {}
    for label, game in (("B1", game1), ("B2", game2)):
        path = os.path.join(game, "SAVGAME1")
        if not check(os.path.exists(path) and
                     os.path.getsize(path) == 77509,
                     f"{label} SAVGAME1 present", path):
            return
        saves[label] = open(path, "rb").read()
    def rec(data, index):
        base = 0x1F4 + index * 0x1F4
        return data[base:base + 0x1F4]

    def u16(record, off):
        return struct.unpack_from("<H", record, off)[0]

    for label, data in saves.items():
        assigned = [struct.unpack_from("<H", data, 0x1EC + i * 2)[0]
                    for i in range(4)]
        # DONE compaction: toggles left [1,0,7,8] (6 off, 2 on+off,
        # MONK deleted while unassigned); compaction -> [1,7,8,0].
        check(assigned == [1, 7, 8, 0], f"{label} assigned party",
              f"{assigned}")
        slot0 = rec(data, 0)
        name = slot0.split(b"\x00")[0]
        check(name == b"PAL", f"{label} slot0 name", f"{name!r}")
        klass = u16(slot0, 0x0E)
        check(klass == 6, f"{label} slot0 class PALADIN "
              f"(preview re-pick from MAGE)", f"class={klass}")
        check(u16(slot0, 0x16) == 1, f"{label} slot0 level 1",
              f"level={u16(slot0, 0x16)}")
        # Paladin grant (sub_1576C row 6): school bit 0x08, spell 1.
        check(u16(slot0, 0x1C) & 0x08, f"{label} slot0 paladin school bit",
              f"status={u16(slot0, 0x1C):#x}")
        book = [u16(slot0, 0xCA + i * 2) for i in range(7)]
        check(book[0] == 0x8000 and not any(book[1:]),
              f"{label} slot0 spellbook spell 1 only",
              f"{[hex(w) for w in book]}")
        # MP from the Paladin roll: max MP (stat word 12 of the
        # maximum block at +0x7C) must be positive for a caster.
        max_mp = u16(slot0, 0x7C + 12 * 2)
        check(max_mp > 0, f"{label} slot0 max MP positive",
              f"max_mp={max_mp}")
        equip = [u16(slot0, 0x13A + i * 4) for i in range(6)]
        check(equip == [542, 0, 412, 0, 0, 0],
              f"{label} slot0 equipment sling/dagger", f"{equip}")
        pack = [u16(slot0, 0x11A + i * 4) for i in range(8)]
        check(pack[:2] == [54, 6] and not any(pack[2:]),
              f"{label} slot0 pack meat/bag", f"{pack}")
        # Confirmed deletion: the MONK record is fully wiped.
        slot1 = rec(data, 1)
        check(not any(slot1), f"{label} slot1 deleted record zeroed",
              f"nonzero={sum(1 for b in slot1 if b)}")
        # SQUIRE was toggled on then off, so its assigned flag is
        # clear again (records still byte-equal across sides).
        for index, want_name, want_class, want_flag in (
                (5, b"SQUIRE", 2, False), (6, b"DIANA", 4, True),
                (7, b"YENDOR", 7, True), (8, b"JOSEPHINE", 8, False)):
            r = rec(data, index)
            check(r.split(b"\x00")[0] == want_name
                  and u16(r, 0x0E) == want_class
                  and bool(u16(r, 0x15C) & 0x800) == want_flag,
                  f"{label} slot{index + 1} {want_name.decode()} template",
                  f"name={r.split(bytes([0]))[0]!r} "
                  f"class={u16(r, 0x0E)} flags={u16(r, 0x15C):#x}")
    for label, index in (("slot0", 0), ("slot1-deleted", 1),
                         ("slot6", 5), ("slot7", 6), ("slot8", 7),
                         ("slot9", 8)):
        base = 0x1F4 + index * 0x1F4
        rec1 = saves["B1"][base:base + 0x1F4]
        rec2 = saves["B2"][base:base + 0x1F4]
        d = sum(1 for a, b in zip(rec1, rec2) if a != b)
        check(rec1 == rec2, f"save record {label} byte-equal",
              f"diffbytes={d}")
    # Whole party block outside the volatile header words: the
    # scene word (0xA2) and the palette-rotation window it indexes
    # (0x132..0x1EC) follow explore clock ticks elapsed before the
    # save, which differ by side (guest ticks vs wall ticks).
    volatile = set(range(0xA2, 0xA4)) | set(range(0x132, 0x1EC))
    diffs = [i for i in range(0x1388)
             if saves["B1"][i] != saves["B2"][i]]
    bad = [i for i in diffs if i not in volatile]
    check(not bad, "save party block equal outside volatile header words",
          f"diffs={[hex(i) for i in diffs[:24]]} "
          f"outside_volatile={[hex(i) for i in bad[:24]]}")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 roster-2 gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-roster2)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"roster2_compare: {label} binary missing: {path}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-roster2")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    b1, game1 = run_b1(root, b1_bin, os.path.join(run_dir, "b1"))
    b2, game2 = run_b2(root, b2_bin, os.path.join(run_dir, "b2"))
    if b1 and b2:
        compare(b1, b2, game1, game2)
    else:
        check(False, "both sides settled checkpoints",
              f"B1={len(b1)} B2={len(b2)}")
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: MAGE sheet/reroll, pack + equipment drops, creation "
          "right-clicks (examine/miss/bag open+close), preview class "
          "re-pick to PALADIN with spell grant, second-character MONK "
          "creation on the continuing RNG stream, roster empty DONE, "
          "toggle-on/off, party-full buzz, confirmed deletion of the "
          "MONK, DONE compaction, template sheets (slots 6-9 class "
          "names on the roster sheet), pre-game save and the SAVGAME1 "
          "party block are asserted. Palette phases, audio SFX and "
          "explore sky are not covered here; a tier>9 class on the "
          "roster sheet is unreachable in the vanilla title flow (no "
          "creation or template class exceeds 9, and a loaded party "
          "resets at NEWGAME before the title roster), so the explore "
          "member sheet remains the reachable tier-name surface.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
