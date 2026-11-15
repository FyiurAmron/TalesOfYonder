#!/usr/bin/env python3
"""Paired creation/roster gate: native B1-C vs B2, same scripted route.

Both sides start from a clean game directory (reference CURGAME +
WORLD.DAT + PICTURES.VGA) and play the same actions:

  title C -> FIGHTER -> portrait (F/M sex toggles, pick 1) -> sheet ->
  R reroll -> I items (sling + dagger take/drop) -> N name
  (CONAX, backspace, CONAN) -> preview -> R reroll -> N rename ->
  P portrait re-pick 2 -> K keep -> (B1 only: Q quits the second
  creation it auto-opens) -> A roster: toggles 1/6/7/8, F1 sheet view,
  R back, slot-8 portrait click view (F8 is the clue-book intercept
  in both), D delete-confirm, N cancel, R back, D done ->
  E embark -> pre-game menu -> ESC explore -> D menu -> S save
  slot 1 (sshot stage-A flow).

B1-C (build/c/yt2game, the only oracle): --link --input-script
guest-tick keys/moves/buttons, --no-sound, --pin-dos-time 0x1234.
The tick cap is a deterministic guest-time budget (the m5 gate's
convention): completion is the ordered checkpoint frames in the
present log plus the written SAVGAME1, never a wall-clock timeout.

B2 (candidate yt2p-play): folder link (INPUT.BIN/OUTPUT.BIN),
log-marker stages, --pin-dos-time 0x1234 (the B2 mirror of B1's
pin; without it creation seeds from the wall PIT and the sheet
stats can never match), YT2_MODE scrubbed and SOUND/BLASTER set
empty (B2's explicit no-sound boot, matching B1 --no-sound). The
run ends on the protocol quit + process exit 0 after the
SAVGAME1 marker.

Comparison: settled indexed framebuffers per checkpoint on UI
regions (LEFT panel / RIGHT stats panel / FULL), roster/creation
log markers, and the SAVGAME1 party block (assigned array, the
created slot-0 record, template slots 6/7/8 byte-equal; the full
77509-byte images compared outside documented volatile header
words: the scene word and the palette-rotation window it indexes
(0x132..0x1EC), which follow how many explore clock ticks elapsed
before the save on each side rather than the creation route).

    python3 engine/port/tests/creation_compare.py [--b1 BIN] [--b2 BIN]
                                                  [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-creation;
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
CHECKPOINTS = [
    ("class", [LEFT], False),
    ("portrait", [LEFT], True),
    ("portrait-female", [LEFT], True),
    ("portrait-male", [LEFT], True),
    ("sheet", [LEFT, RIGHT], True),
    ("sheet-reroll", [RIGHT], True),
    ("items", [LEFT], True),
    ("equipped", [LEFT, RIGHT], True),
    ("name-empty", [LEFT], True),
    ("name-backspace", [LEFT], True),
    ("name-conan", [LEFT], True),
    ("preview", [LEFT, RIGHT], True),
    ("preview-reroll", [RIGHT], True),
    ("name-repick", [LEFT], True),
    ("preview-renamed", [LEFT, RIGHT], True),
    ("portrait-repick", [LEFT], True),
    ("preview-portrait2", [RIGHT], True),
    ("roster-grid", [FULL], False),
    ("roster-1", [FULL], True),
    ("roster-6", [FULL], True),
    ("roster-7", [FULL], True),
    ("roster-8", [FULL], True),
    ("roster-sheet1", [LEFT, RIGHT], True),
    ("roster-grid2", [FULL], True),
    ("roster-sheet8", [LEFT, RIGHT], True),
    ("roster-confirm", [LEFT], True),
    ("roster-sheet8-cancel", [LEFT, RIGHT], True),
    ("roster-grid3", [FULL], True),
    ("pregame-menu", [FULL], False),
    ("explore-menu", [FULL], True),
    ("save-list", [FULL], True),
    ("save-confirm", [FULL], True),
    ("explore-menu2", [FULL], True),
]

SCAN = {"ESC": 0x01, "ENTER": 0x1C, "BS": 0x0E}
for ch in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":
    SCAN[ch] = {"1": 0x02, "2": 0x03, "6": 0x07, "7": 0x08, "8": 0x09}.get(
        ch, {"A": 0x1E, "C": 0x2E, "D": 0x20, "E": 0x12, "F": 0x21,
             "I": 0x17, "K": 0x25, "M": 0x32, "N": 0x31, "O": 0x18,
             "P": 0x19, "Q": 0x10, "R": 0x13, "S": 0x1F, "X": 0x2D}.get(ch))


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
            raise SystemExit("creation_compare: repo root not found")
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

    def click_drop(self, dx, dy, after=500):
        at = self.tick
        self.actions.append(at)
        for dt, text in ((0, f"move {dx} {dy}"), (30, "button 0 1"),
                         (50, "button 0 0")):
            self.events.append((at + dt, f"{at + dt} {text}"))
        self.tick += after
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
    s.key("ESC", 250)
    at = s.key("C")
    s.checkpoint("class", at)
    at = s.key("F")
    s.checkpoint("portrait", at)
    at = s.key("F")
    s.checkpoint("portrait-female", at)
    at = s.key("M")
    s.checkpoint("portrait-male", at)
    at = s.key("1")
    s.checkpoint("sheet", at)
    at = s.key("R")
    s.checkpoint("sheet-reroll", at)
    at = s.key("I")
    s.checkpoint("items", at)
    # Three take/drop cycles per item: a dropped press leaves
    # the item carried or ghost-carried, and the next cycle's
    # putback/pickup/drop converges back to equipped+taken (and
    # a landed cycle replays as an occupied-cell swap no-op).
    for tdy, ddx, ddy in ((37, 65, 78), (53, 65, 101)):
        for cycle in range(3):
            s.click_take(tdy)
            last = tdy == 53 and cycle == 2
            at = s.click_drop(ddx, ddy, after=1000 if last else 500)
    s.checkpoint("equipped", at, park_start=500)
    at = s.key("N")
    s.checkpoint("name-empty", at)
    for ch in "CONAX":
        s.key(ch, 90)
    at = s.key("BS", 300)
    s.checkpoint("name-backspace", at)
    at = s.key("N", 300)
    s.checkpoint("name-conan", at)
    at = s.key("ENTER")
    s.checkpoint("preview", at)
    at = s.key("R")
    s.checkpoint("preview-reroll", at)
    at = s.key("N")
    s.checkpoint("name-repick", at)
    for ch in "CONAN":
        s.key(ch, 90)
    at = s.key("ENTER")
    s.checkpoint("preview-renamed", at)
    at = s.key("P")
    s.checkpoint("portrait-repick", at)
    at = s.key("2")
    s.checkpoint("preview-portrait2", at)
    # Keep -> B1 auto-opens a second creation; Q quits it to the
    # title menu, which falls back to attract after ~330 idle
    # ticks, so Q/A stay prompt like the m5 script (200 apart).
    s.key("K", 500)
    s.key("Q", 200)
    at = s.key("A")
    s.checkpoint("roster-grid", at)
    for name, ch in (("roster-1", "1"), ("roster-6", "6"),
                     ("roster-7", "7"), ("roster-8", "8")):
        at = s.key(ch)
        s.checkpoint(name, at)
    at = s.key("F1")
    s.checkpoint("roster-sheet1", at)
    at = s.key("R")
    s.checkpoint("roster-grid2", at)
    # F8 is the clue-book intercept in the roster poll (both
    # sides), so slot 8's sheet opens by portrait click instead.
    at = s.click_abs_train(234, 141)
    s.checkpoint("roster-sheet8", at, park_start=420)
    at = s.key("D")
    s.checkpoint("roster-confirm", at)
    at = s.key("N")
    s.checkpoint("roster-sheet8-cancel", at)
    at = s.key("R")
    s.checkpoint("roster-grid3", at)
    s.key("D", 200)               # roster done -> title (prompt E)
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
            ok = step("portrait", lambda: key("F"),
                      "play: create portrait", 1)
        if ok:
            ok = step("portrait-female", lambda: key("F"))
        if ok:
            ok = step("portrait-male", lambda: key("M"))
        if ok:
            ok = step("sheet", lambda: key("1"), "play: create sheet", 1)
        if ok:
            ok = step("sheet-reroll", lambda: key("R"))
        if ok:
            ok = step("items", lambda: key("I"), "play: create items", 1)
        if ok:
            click(50, 45); click(115, 123)      # sling take/drop
            click(50, 61); click(115, 162)      # dagger take/drop
            snap("equipped")
            ok = step("name-empty", lambda: key("N"),
                      "play: create name", 1)
        if ok:
            for ch in "CONAX":
                key(ch); time.sleep(0.25)
            ok = step("name-backspace", lambda: key("BS"))
        if ok:
            ok = step("name-conan", lambda: key("N"))
        if ok:
            ok = step("preview", lambda: key("ENTER"),
                      "play: create preview", 1)
        if ok:
            ok = step("preview-reroll", lambda: key("R"))
        if ok:
            ok = step("name-repick", lambda: key("N"),
                      "play: create name", 2)
        if ok:
            for ch in "CONAN":
                key(ch); time.sleep(0.25)
            ok = step("preview-renamed", lambda: key("ENTER"),
                      "play: create preview", 2)
        if ok:
            ok = step("portrait-repick", lambda: key("P"),
                      "play: create portrait", 2)
        if ok:
            ok = step("preview-portrait2", lambda: key("2"),
                      "play: create preview", 3)
        if ok:
            key("K")
            ok = wait_count("play: create done", 1, 30, "create keep")
            time.sleep(0.5)
        if ok:
            ok = step("roster-grid", lambda: key("A"),
                      "play: roster start", 1, 40)
        if ok:
            ok = step("roster-1", lambda: key("1"))
        if ok:
            ok = step("roster-6", lambda: key("6"))
        if ok:
            ok = step("roster-7", lambda: key("7"))
        if ok:
            ok = step("roster-8", lambda: key("8"))
        if ok:
            ok = step("roster-sheet1", lambda: key_scan(0x3B, 0),
                      "play: roster sheet", 1)
        if ok:
            ok = step("roster-grid2", lambda: key("R"),
                      "play: roster grid", 1)
        if ok:
            click(234, 141)       # slot-8 portrait (F8 is help)
            ok = wait_count("play: roster sheet", 2, 30, "roster-sheet8")
            time.sleep(0.4)
            snap("roster-sheet8")
        if ok:
            ok = step("roster-confirm", lambda: key("D"),
                      "play: roster confirm", 1)
        if ok:
            ok = step("roster-sheet8-cancel", lambda: key("N"),
                      "play: roster sheet", 3)
        if ok:
            ok = step("roster-grid3", lambda: key("R"),
                      "play: roster grid", 2)
        if ok:
            key("D")
            ok = wait_count("play: roster done party 1 6 7 8", 1, 30,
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
        check(all_ok, f"checkpoint {name} regions equal (B1 vs B2)",
              f"regions={regions}")
        if expect_change and prev_name and b1.get(prev_name) is not None \
                and b2.get(prev_name) is not None:
            # At least one listed region must change per side
            # (multi-region checkpoints legitimately change only
            # one of their panels, e.g. rename vs re-roll).
            moved1 = [region_diff(b1[prev_name], f1, r) for r in regions]
            moved2 = [region_diff(b2[prev_name], f2, r) for r in regions]
            if not any(moved1) or not any(moved2):
                check(False, f"checkpoint {name} link-changed",
                      f"B1diffs={moved1} B2diffs={moved2} "
                      f"(input may have been lost on a side)")
        prev_name = name

    # Save state: SAVGAME1 party block + roster records.
    saves = {}
    for label, game in (("B1", game1), ("B2", game2)):
        path = os.path.join(game, "SAVGAME1")
        if not check(os.path.exists(path) and
                     os.path.getsize(path) == 77509,
                     f"{label} SAVGAME1 present", path):
            return
        saves[label] = open(path, "rb").read()
    for label, data in saves.items():
        assigned = [struct.unpack_from("<H", data, 0x1EC + i * 2)[0]
                    for i in range(4)]
        check(assigned == [1, 6, 7, 8], f"{label} assigned party",
              f"{assigned}")
        slot0 = data[0x1F4:0x1F4 + 0x1F4]
        name = slot0.split(b"\x00")[0]
        check(name == b"CONAN", f"{label} slot0 name", f"{name!r}")
        klass = struct.unpack_from("<H", slot0, 0x0E)[0]
        check(klass == 1, f"{label} slot0 class FIGHTER", f"class={klass}")
    for label, index in (("slot0", 0), ("slot6", 5), ("slot7", 6),
                         ("slot8", 7)):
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
    ap = argparse.ArgumentParser(description="B1-C vs B2 creation gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-creation)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"creation_compare: {label} binary missing: {path}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-creation")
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
    print("Scope: creation class/portrait/sheet/items/name/preview, "
          "re-rolls and re-picks, roster toggles/sheet/confirm-cancel, "
          "pre-game menu save and the SAVGAME1 party block are asserted. "
          "Palette phases, audio SFX, explore sky and confirmed roster "
          "deletion are not covered here.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
