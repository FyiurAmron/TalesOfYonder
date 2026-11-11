#!/usr/bin/env python3
"""Paired B1-vs-B2 clue-book gate: detail screens beyond sshot's 23 steps.

Both sides start from the deterministic saveless m5 explore head
(tests/c/m5_input.txt, the same head tests/sshot uses): B1
(build/c/yt2game, --link --input-script --present-dir) writes the
SAVGAME1 and replays the head plus the scenario below; B2
(build/port/yt2p-play) loads that SAVGAME1 the vanilla way over the
folder link and replays the same inputs live (sshot b2.py preamble).
From explore, F8 opens the clue book (fn_00952 / fn_PollInput) on both
sides, then:

  F1  map catalog: arrows, Enter overhead map, ESC back, PgDn/PgUp and
      MORE/LESS click paging, TAB to the main page, legend marker click
      on map 67 (sub_03F6B overlay)
  F2  monster list paging (incl. last page), MORE-up click, Enter
      monster detail, Left back, TAB to main
  F3  spell list paging, Enter spell detail, Left back, Space activates
  F4  class list, Enter spell-by-class list, paging, Enter the F4
      spell detail, Left back twice
  F5  item categories, attribute + transport info screens, weapons
      list paging + MORE-up click, item page, +N box click, footer
      click back, double-click row open, a second category's item page
  F6  walkthrough pages 0 -> 1 -> 30 (29 PgDn) -> 29 -> 28 -> 29
      (PgUp/PgDn; B1 MORE/LESS clicks on the walkthrough dropped
      their edges phase-dependently in development runs at two
      different tick alignments, while the same clicks land on the
      catalog, monster and weapon lists -- those cover the
      MORE/LESS click rows)
  ESC exits the browser back to explore

Detail returns (Left and footer clicks) are stepped per section:
monster/spell returns keep the list selection, class/item returns
re-zero it -- the B2 session viewer must match both halves.

Comparison is on indexed framebuffers (palettes may drift with the
D0h..DFh rotation).  Full frame everywhere the picture is static,
with three documented exclusions:

  * overhead-map steps: the tile window (0,8,320,192).  B1 presents
    only the first map icons there (a B1-only presentation artifact,
    see yt2/mapview.h); the title/help/legend band (rows 0..7) still
    compares byte-exact, tile diffs are reported informationally.
    On the legend step the 73h icon rect (161,0,8,8) is also excluded:
    B1 never presents that icon (its fn_19E12 draw for sub_03F6B is
    lost) while the DOS original and B2 draw it; the legend text
    field compares byte-exact.
  * monster detail: the animated portrait union (6,10,190,178)
    (group-3 190x110 and group-2 140x155 unclipped blits, whose
    raised-weapon frames overdraw above y=33 at x<146; the phase
    is tick-nominal in B2, so no two runs align there).  The title
    row (y<10) and the stat columns (x>=196) still compare.
  * explore steps (baseline + final exit): the 3D viewport
    (8,8,224,136) animates; the sshot UI regions compare instead.

B1 mouse clicks press ONCE (3 ticks, sshot pattern); a missed click
shows up as a LINK MISS (settled frame unchanged) -- recalibrate by
shifting PHASE[step] and rerunning (B1 is deterministic).

    python3 engine/port/tests/cluebook_compare.py [--b1 BIN] [--b2 BIN]
                                                  [--work DIR]
                                                  [--b1-only|--b2-only]
                                                  [--compare-only]

Work defaults to a fresh unique subdir of build/runs/port-cluebook;
nothing is ever deleted.  --b2-only reuses work/SAVGAME1 and the B1
frames already in the work dir when present.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200

# Key codes: (scancode, ascii).  Extended keys carry ascii 0.
ESC = (0x01, 0x1B)
ENTER = (0x1C, 0x0D)
TAB = (0x0F, 0x09)
SPACE = (0x39, 0x20)
UP = (0x48, 0x00)
DOWN = (0x50, 0x00)
LEFT = (0x4B, 0x00)
PGUP = (0x49, 0x00)
PGDN = (0x51, 0x00)
F1 = (0x3B, 0x00)
F2 = (0x3C, 0x00)
F3 = (0x3D, 0x00)
F4 = (0x3E, 0x00)
F5 = (0x3F, 0x00)
F6 = (0x40, 0x00)
F8 = (0x42, 0x00)

MORE_UP = (132, 170)     # play_more_at up zone x39..147,y167..173
MORE_DOWN = (186, 170)   # down zone x171..280
LEGEND_67 = (172, 60)    # map 67 marker -> legend line 116 (port-input)
PLUS1 = (55, 145)        # item-page +1 box (port-input)
FOOTER = (29, 188)       # detail "d LIST" footer click zone
ITEM_ROW1 = (100, 37)    # list row 1 (y=27+10)

# Steps: (name, ops, kind).  kind selects the compare regions:
#   full    - whole frame
#   mapview - rows 0..7 only (tile window excluded, B1 artifact)
#   legend  - rows 0..7 except the 73h icon rect (B1 never presents
#             it; the DOS original and B2 draw it)
#   monster - full except the animated portrait union
#   explore - sshot UI regions (3D viewport excluded)
# Ops: ("key", code), ("click", x, y, repeats), ("double", x, y).
# Idempotent clicks (legend marker, detail footers, item +N) repeat
# on the B1 side: a dropped mouse edge then still lands once, and
# later presses redraw the same pixel -- the sshot idempotent-click
# pattern.  MORE/LESS paging clicks press once (not idempotent).
# Selection returns follow B1: monster/spell details keep the list
# selection on Left/footer, the class and item viewers re-zero it.
def K(code, n=1):
    return [("key", code)] * n


STEPS = [
    ("c00-explore", [], "explore"),
    ("c01-help-main", K(F8), "full"),
    ("c02-f1-catalog", K(F1), "full"),
    ("c03-f1-down2", K(DOWN, 2), "full"),
    ("c04-f1-enter-map", K(ENTER), "mapview"),
    ("c05-f1-map-esc", K(ESC), "full"),
    ("c06-f1-pgdn", K(PGDN), "full"),
    ("c07-f1-pgdn2", K(PGDN), "full"),
    ("c08-f1-pgup", K(PGUP), "full"),
    ("c09-f1-moreup-click", [("click",) + MORE_UP + (1,)], "full"),
    ("c10-f1-moredown-click", [("click",) + MORE_DOWN + (1,)], "full"),
    ("c11-f1-tab-main", K(TAB), "full"),
    ("c12-f1-catalog-reset", K(F1), "full"),
    ("c13-f1-map67", K(ENTER), "mapview"),
    ("c14-f1-legend", [("click",) + LEGEND_67 + (4,)], "legend"),
    ("c15-f1-map-esc2", K(ESC), "full"),
    ("c16-f2-list", K(F2), "full"),
    ("c17-f2-down3", K(DOWN, 3), "full"),
    ("c18-f2-pgdn", K(PGDN), "full"),
    ("c19-f2-pgdn-last", K(PGDN, 2), "full"),
    ("c20-f2-pgup", K(PGUP), "full"),
    ("c21-f2-moreup-click", [("click",) + MORE_UP + (1,)], "full"),
    ("c22-f2-detail", K(ENTER), "monster"),
    ("c23-f2-detail-left", K(LEFT), "full"),
    ("c24-f2-detail-again", K(ENTER), "monster"),
    ("c25-f2-detail-footer", [("click",) + FOOTER + (3,)], "full"),
    ("c26-f2-tab-main", K(TAB), "full"),
    ("c27-f3-list", K(F3), "full"),
    ("c28-f3-down2", K(DOWN, 2), "full"),
    ("c29-f3-pgdn", K(PGDN), "full"),
    ("c30-f3-detail", K(ENTER), "full"),
    ("c31-f3-detail-left", K(LEFT), "full"),
    ("c32-f3-space-detail", K(SPACE), "full"),
    ("c33-f3-detail-footer", [("click",) + FOOTER + (3,)], "full"),
    ("c34-f4-list", K(F4), "full"),
    ("c35-f4-down", K(DOWN), "full"),
    ("c36-f4-detail", K(ENTER), "full"),
    ("c37-f4-detail-down2", K(DOWN, 2), "full"),
    ("c38-f4-detail-pgdn", K(PGDN), "full"),
    ("c39-f4-spell-detail", K(ENTER), "full"),
    ("c40-f4-spell-left", K(LEFT), "full"),
    ("c41-f4-detail-left", K(LEFT), "full"),
    ("c42-f4-down-again", K(DOWN), "full"),
    ("c43-f4-detail-again", K(ENTER), "full"),
    ("c44-f4-detail-footer", [("click",) + FOOTER + (3,)], "full"),
    ("c45-f5-cats", K(F5), "full"),
    ("c46-f5-attr-down", K(DOWN), "full"),
    ("c47-f5-attr-info", K(ENTER), "full"),
    ("c48-f5-attr-left", K(LEFT), "full"),
    ("c49-f5-to-transport", K(DOWN, 6), "full"),
    ("c50-f5-transport-info", K(ENTER), "full"),
    ("c51-f5-transport-left", K(LEFT), "full"),
    ("c52-f5-weapons-down7", K(DOWN, 7), "full"),
    ("c53-f5-weapon-list", K(ENTER), "full"),
    ("c54-f5-weapon-pgdn", K(PGDN), "full"),
    ("c55-f5-weapon-moreup-click", [("click",) + MORE_UP + (1,)], "full"),
    ("c56-f5-weapon-down1", K(DOWN), "full"),
    ("c57-f5-item-page", K(ENTER), "full"),
    ("c58-f5-item-plus-click", [("click",) + PLUS1 + (3,)], "full"),
    ("c59-f5-item-left", K(LEFT), "full"),
    ("c60-f5-item-doubleclick", [("double",) + ITEM_ROW1], "full"),
    # Footer repeats=1 here: after the first press lands on the item
    # list, the same coords are that list's own footer zone, so a
    # repeat would return again to the categories.
    ("c61-f5-item-footer-click", [("click",) + FOOTER + (1,)], "full"),
    ("c62-f5-cats-left", K(LEFT), "full"),
    ("c63-f5-jewels-down2", K(DOWN, 2), "full"),
    ("c64-f5-jewel-list", K(ENTER), "full"),
    ("c65-f5-jewel-down2", K(DOWN, 2), "full"),
    ("c66-f5-jewel-page", K(ENTER), "full"),
    ("c67-f5-jewel-left", K(LEFT), "full"),
    ("c68-f5-cats-left2", K(LEFT), "full"),
    ("c69-f6-page0", K(F6), "full"),
    ("c70-f6-pgdn", K(PGDN), "full"),
    ("c71-f6-pgdn-last", K(PGDN, 29), "full"),
    ("c72-f6-pgup", K(PGUP), "full"),
    ("c73-f6-pgup", K(PGUP), "full"),
    ("c74-f6-pgdn", K(PGDN), "full"),
    ("c75-help-exit", K(ESC), "explore"),
]

# Calibration phases (added to a click step's press ticks), sshot style.
PHASE = {}

# Compare regions per kind: (rects, excluded description, exclude rects).
SIDE_PANEL = (240, 86, 73, 71)
STRIP = (0, 144, 232, 56)
QUICK_ACCESS = (240, 8, 73, 56)
VERBS = (239, 67, 73, 16)
BASE = [SIDE_PANEL, STRIP, QUICK_ACCESS, VERBS]
PORTRAIT = (6, 10, 190, 178)
LEGEND_ICON = (161, 0, 8, 8)
REGIONS = {
    "full": ([(0, 0, W, H)], "", []),
    "mapview": ([(0, 0, W, 8)], "tile window (0,8,320,192)", []),
    # Legend overlay: B1 never presents the 73h icon at (161,0)
    # (its fn_19E12 draw for this call is lost; the DOS original
    # and B2 draw it).  The text field (ink + opaque erase to the
    # field end at x319) compares byte-exact.
    "legend": ([(0, 0, W, 8)], "legend icon %s (B1 draw artifact)"
               % (LEGEND_ICON,), [LEGEND_ICON]),
    "monster": ([(0, 0, W, H)], "portrait union %s" % (PORTRAIT,),
                [PORTRAIT]),
    "explore": (BASE, "3D viewport (8,8,224,136)", []),
}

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
            raise SystemExit("cluebook_compare: repo root not found")
        cur = os.path.dirname(cur)


# ---------------------------------------------------------------- B1 side

def stage_game(root, out, savgame1=None):
    game = os.path.join(out, "game")
    os.makedirs(game, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("CURGAME", "WORLD.DAT", "PICTURES.VGA", "CH2.BAT"):
        shutil.copy(os.path.join(ref, name), os.path.join(game, name))
    old = os.path.join(game, "SAVGAME1")
    if os.path.exists(old):
        os.remove(old)
    if savgame1 is not None:
        shutil.copy(savgame1, old)
    return game


def b1_run(root, binary, game, ticks, script_lines, out, tag):
    present = os.path.join(out, "present")
    os.makedirs(present, exist_ok=True)
    script_path = os.path.join(out, tag + "-input.txt")
    with open(script_path, "w") as handle:
        handle.write("".join(script_lines))
    cmd = [binary, "--game", game, "--link", "--ticks", str(ticks),
           "--no-sound", "--pin-dos-time", "0x1234",
           "--input-script", script_path,
           "--present-log", os.path.join(out, tag + "-log.txt"),
           "--present-dir", present]
    proc = subprocess.run(cmd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=900, cwd=root)
    if proc.returncode != 0:
        raise SystemExit("b1 %s failed:\n%s" % (
            tag, proc.stdout.decode("utf-8", "replace")[-2000:]))
    return present, os.path.join(out, tag + "-log.txt")


def m5_head_through(root, tick):
    lines = []
    with open(os.path.join(root, "tests/c/m5_input.txt")) as handle:
        for line in handle:
            if not line.strip() or line.startswith("#"):
                continue
            if int(line.split()[0]) <= tick:
                lines.append(line)
    return lines


def b1_expand_steps():
    """(name, events, start_tick) per step; events are script lines.

    Windows are kept tight: the B1 clue-book viewer presents every
    few ticks, so wall time runs ~60 guest ticks/s and a 600-tick
    window per step (sshot's, for the explore loop) would take a
    quarter of an hour.  Keys latch in the DOS buffer, so 45-tick
    key slots drain in order; the settled frame is the last present
    in the window, well after the redraw completes.
    """
    steps = []
    tick = 4100
    for name, ops, _kind in STEPS:
        phase = PHASE.get(name, 0)
        events = []
        offset = 0
        for op in ops:
            base = tick + offset
            if op[0] == "key":
                events.append((base + 10 + phase, "key", op[1]))
                offset += 45
            elif op[0] == "click":
                x, y, repeats = op[1], op[2], op[3]
                for n in range(repeats):
                    at = base + n * 90 + phase
                    events.append((at, "move", -400, -250))
                    events.append((at + 10, "move", x - 1, y - 8))
                    events.append((at + 30, "button", 0, 1))
                    events.append((at + 33, "button", 0, 0))
                    events.append((at + 70, "move", -400, -250))
                offset += repeats * 90 + 60
            elif op[0] == "double":
                x, y = op[1], op[2]
                for n in range(3):
                    at = base + n * 60 + phase
                    events.append((at, "move", -400, -250))
                    events.append((at + 10, "move", x - 1, y - 8))
                    events.append((at + 30, "button", 0, 1))
                    events.append((at + 31, "button", 0, 0))
                    events.append((at + 35, "button", 0, 1))
                    events.append((at + 36, "button", 0, 0))
                events.append((base + 180 + phase, "move", -400, -250))
                offset += 260
        steps.append((name, events, tick))
        tick += max(280, offset + 200)
    return steps, tick


def run_b1(root, binary, work):
    b1dir = os.path.join(work, "b1")
    os.makedirs(b1dir, exist_ok=True)
    bwork = os.path.join(work, "b1work")
    os.makedirs(bwork, exist_ok=True)
    savgame1 = os.path.join(work, "SAVGAME1")
    if not os.path.exists(savgame1):
        game_a = stage_game(root, os.path.join(bwork, "a"))
        save_script = m5_head_through(root, 3950) + [
            "4300 key 0x20 0x44\n", "4340 key 0x1F 0x53\n",
            "4380 key 0x02 0x31\n", "4420 key 0x1C 0x0D\n",
            "4460 key 0x1C 0x0D\n", "4900 key 0x01 0x1B\n",
        ]
        b1_run(root, binary, game_a, 5100, save_script,
               os.path.join(bwork, "a"), "save")
        produced = os.path.join(game_a, "SAVGAME1")
        if not os.path.exists(produced):
            raise SystemExit("b1 stage A produced no SAVGAME1")
        shutil.copy(produced, savgame1)
        print("b1: stage A SAVGAME1 written", flush=True)
    game_b = stage_game(root, os.path.join(bwork, "b"))
    steps, end_tick = b1_expand_steps()
    script = m5_head_through(root, 3950)
    script.append("4000 move -400 -250\n")
    bounds = []
    for name, events, start in steps:
        for tick, kind, *args in events:
            if kind == "key":
                scan, asc = args[0]
                script.append("%d key 0x%02X 0x%02X\n" % (tick, scan, asc))
            elif kind == "move":
                script.append("%d move %d %d\n" % (tick, args[0], args[1]))
            else:
                script.append("%d button %d %d\n" % (tick, args[0], args[1]))
        bounds.append((name, start))
    last_tick = end_tick + 400
    print("b1: stage B %d ticks, %d steps" % (last_tick, len(bounds)),
          flush=True)
    present, log_path = b1_run(root, binary, game_b, last_tick, script,
                               os.path.join(bwork, "b"), "run")
    log = [line.split() for line in open(log_path)]
    by_tick = sorted((int(frame[1]), frame[0]) for frame in log)
    starts = [t for _, t in bounds] + [last_tick]
    try:
        from PIL import Image
    except ImportError:
        Image = None
    settled = {}
    for i, (name, tick) in enumerate(bounds):
        if name == "c00-explore":
            window = [f for t, f in by_tick if 3950 < t < bounds[1][1]]
        else:
            window = [f for t, f in by_tick if tick < t < starts[i + 1]]
        if not window:
            raise SystemExit("b1: no settled frame for %s" % name)
        frame = window[-1]
        idx = open(os.path.join(present, "frame_%05d.idx" % int(frame)),
                   "rb").read()
        pal = open(os.path.join(present, "frame_%05d.pal" % int(frame)),
                   "rb").read()
        settled[name] = idx
        with open(os.path.join(b1dir, name + ".idx"), "wb") as handle:
            handle.write(idx)
        with open(os.path.join(b1dir, name + ".pal"), "wb") as handle:
            handle.write(pal)
        if Image is not None:
            pal8 = bytes((((v & 0x3F) << 2) | ((v & 0x3F) >> 4)) for v in pal)
            img = Image.frombytes("P", (W, H), idx)
            img.putpalette(pal8)
            img.save(os.path.join(b1dir, name + ".png"))
    # Link check: every step's input must visibly land somewhere.
    order = [name for name, _, _ in STEPS]
    misses = []
    for i in range(1, len(order)):
        if settled[order[i - 1]] == settled[order[i]]:
            misses.append(order[i])
    if misses:
        raise SystemExit(
            "b1: LINK MISS %s (input lost; shift PHASE[step])" % misses)
    print("b1: OK (%d steps, link-checked)" % len(bounds), flush=True)
    return savgame1


# ---------------------------------------------------------------- B2 side

def decode_final_fb(root, path):
    """Final 320x200 indexed frame of an OUTPUT.BIN via replay.py."""
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal = bytearray(W * H), bytearray(768)
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family != 1 or not body:
            continue
        kind = body[0]
        if kind == 0:  # SET_MODE
            vw, vh = struct.unpack_from("<HH", body, 1)[:2]
            fb, pal = bytearray(vw * vh), bytearray(768)
        elif kind == 1:
            start, count = struct.unpack_from("<HH", body, 1)
            pal[start * 3:start * 3 + count * 3] = body[5:5 + count * 3]
        elif kind == 2:
            x, y, w, h = struct.unpack_from("<HHHH", body, 1)
            if codec == 0:
                rows = body[9:9 + w * h]
                if len(rows) != w * h:
                    continue
                rows = [rows[r * w:(r + 1) * w] for r in range(h)]
            else:
                rows = replay.decode_runs(body[9:], w, h)
                if rows is None:
                    continue
            for r in range(h):
                fb[(y + r) * vw + x:(y + r) * vw + x + w] = rows[r]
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
    if (vw, vh) != (W, H):
        raise SystemExit("b2: final mode %dx%d != 320x200" % (vw, vh))
    return bytes(fb), bytes(pal)


def run_b2(root, binary, work, savgame1):
    b2dir = os.path.join(work, "b2")
    os.makedirs(b2dir, exist_ok=True)
    game = os.path.join(work, "b2work", "game")
    os.makedirs(game, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        dst = os.path.join(game, name)
        if not os.path.exists(dst):
            shutil.copy(os.path.join(ref, name), dst)
    shutil.copy(savgame1, os.path.join(game, "SAVGAME1"))
    for name in ("CURGAME", "INPUT.BIN", "OUTPUT.BIN"):
        try:
            os.remove(os.path.join(game, name))
        except FileNotFoundError:
            pass
    log_path = os.path.join(work, "b2work", "live.log")
    log = open(log_path, "w")
    player = subprocess.Popen(
        ["stdbuf", "-o0", "-e0", binary, game, "--tick-ms", "5"],
        stdout=log, stderr=subprocess.STDOUT, cwd=root)
    seq = [0]

    def frame(family, payload):
        header = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                             len(payload))
        seq[0] += 1
        return header + payload

    def record(payload):
        return struct.pack("<II", 1000 + seq[0], len(payload)) + payload

    def key(scan, asc):
        return (3, bytes([0, 1, scan, asc]))

    def keycode(code):
        return key(code[0], code[1])

    def absm(x, y):
        return (3, bytes([3]) + struct.pack("<HH", x, y))

    A = key(0x1E, 0x41)
    D = key(0x20, 0x44)
    E = key(0x12, 0x45)
    L = key(0x26, 0x4C)
    K1 = key(0x02, 0x31)
    K6 = key(0x07, 0x36)
    ENTERK = key(0x1C, 0x0D)
    ESCK = key(0x01, 0x1B)

    def logged(marker):
        with open(log_path, errors="replace") as handle:
            return marker in handle.read()

    def wait_for(marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if logged(marker):
                return True
            if player.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    time.sleep(2)
    stream = open(os.path.join(game, "INPUT.BIN"), "wb")
    stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
    stream.flush()

    def emit(*frames):
        for item in frames:
            stream.write(record(frame(item[0], item[1])))
        stream.flush()

    def park():
        emit(absm(1, 8))
        time.sleep(0.5)

    def snap(name):
        park()
        path = os.path.join(game, name + ".bin")
        shutil.copy(os.path.join(game, "OUTPUT.BIN"), path)
        return path

    snaps = {}
    try:
        emit((5, bytes([0, 1, 0])), (5, bytes([4])))
        time.sleep(1)
        for _ in range(30):
            emit(ESCK)
            time.sleep(0.5)
            emit(A)
            if wait_for("play: roster start", 3):
                break
        else:
            raise SystemExit("b2: roster never opened")
        time.sleep(2)
        emit(K6)
        time.sleep(1)
        for _ in range(4):
            emit(D)
            time.sleep(2)
            with open(log_path, errors="replace") as handle:
                text = handle.read()
            if text.count("play: roster start") <= text.count(
                    "play: roster done party"):
                break
        if not wait_for("play: roster done", 5):
            raise SystemExit("b2: roster never finished")
        for _ in range(3):
            emit(E)
            if wait_for("play: ingamemenu start", 25):
                break
        else:
            raise SystemExit("b2: menu never opened")
        emit(L)
        time.sleep(2)
        emit(K1)
        time.sleep(2)
        emit(ENTERK)
        if not wait_for("play: ingamemenu done continue", 15):
            raise SystemExit("b2: load never finished")
        if not wait_for("play: explore start", 30):
            raise SystemExit("b2: no explore after load")
        time.sleep(2)
        snaps["c00-explore"] = snap("c00-explore")
        for name, ops, _kind in STEPS[1:]:
            for op in ops:
                if op[0] == "key":
                    emit(keycode(op[1]))
                    time.sleep(0.35)
                elif op[0] == "click":
                    x, y, repeats = op[1], op[2], op[3]
                    for _ in range(repeats):
                        emit(absm(x, y))
                        time.sleep(0.4)
                        emit((3, bytes([2, 0, 1])))
                        time.sleep(0.02)
                        emit((3, bytes([2, 0, 0])))
                        time.sleep(0.8)
                elif op[0] == "double":
                    x, y = op[1], op[2]
                    emit(absm(x, y))
                    time.sleep(0.4)
                    emit((3, bytes([2, 0, 1])), (3, bytes([2, 0, 0])),
                         (3, bytes([2, 0, 1])), (3, bytes([2, 0, 0])))
                    time.sleep(1.2)
            snaps[name] = snap(name)
        # Decode each snapshot's final frame to idx/pal/png.
        try:
            from PIL import Image
        except ImportError:
            Image = None
        for name, path in snaps.items():
            idx, pal = decode_final_fb(root, path)
            with open(os.path.join(b2dir, name + ".idx"), "wb") as handle:
                handle.write(idx)
            with open(os.path.join(b2dir, name + ".pal"), "wb") as handle:
                handle.write(pal)
            if Image is not None:
                pal8 = bytes((((v & 0x3F) << 2) | ((v & 0x3F) >> 4))
                             for v in pal)
                img = Image.frombytes("P", (W, H), idx)
                img.putpalette(pal8)
                img.save(os.path.join(b2dir, name + ".png"))
        print("b2: OK (%d steps)" % len(snaps), flush=True)
    finally:
        try:
            player.terminate()
        except ProcessLookupError:
            pass
        try:
            player.wait(timeout=10)
        except subprocess.TimeoutExpired:
            player.kill()
        stream.close()
        log.close()
    # B2 link check: consecutive settled frames must differ.
    order = [name for name, _, _ in STEPS]
    misses = []
    for i in range(1, len(order)):
        a = open(os.path.join(b2dir, order[i - 1] + ".idx"), "rb").read()
        b = open(os.path.join(b2dir, order[i] + ".idx"), "rb").read()
        if a == b:
            misses.append(order[i])
    if misses:
        raise SystemExit("b2: LINK MISS %s (input lost)" % misses)


# ---------------------------------------------------------------- compare

def diffs_in(a, b, rects, exclude=None):
    diffs = []
    ex = exclude or []
    for (x0, y0, w, h) in rects:
        for y in range(y0, y0 + h):
            row = y * W
            for x in range(x0, x0 + w):
                if any(ex0 <= x < ex0 + ew and ey0 <= y < ey0 + eh
                       for (ex0, ey0, ew, eh) in ex):
                    continue
                if a[row + x] != b[row + x]:
                    diffs.append((x, y, a[row + x], b[row + x]))
    return diffs


def compare(work):
    b1dir = os.path.join(work, "b1")
    b2dir = os.path.join(work, "b2")
    for name, _ops, kind in STEPS:
        a_path = os.path.join(b1dir, name + ".idx")
        b_path = os.path.join(b2dir, name + ".idx")
        if not os.path.exists(a_path) or not os.path.exists(b_path):
            check(False, name, "MISSING frame (b1=%s b2=%s)" % (
                os.path.exists(a_path), os.path.exists(b_path)))
            continue
        a = open(a_path, "rb").read()
        b = open(b_path, "rb").read()
        rects, excluded, exclude = REGIONS[kind]
        diffs = diffs_in(a, b, rects, exclude)
        total = sum(r[2] * r[3] for r in rects)
        for (ex0, ey0, ew, eh) in exclude:
            total -= ew * eh
        note = ("excluded: %s" % excluded) if excluded else "full frame"
        extra = ""
        if kind in ("mapview", "legend"):
            tile = diffs_in(a, b, [(0, 8, W, H - 8)])
            extra = (f" [informational tile-window diff "
                     f"{len(tile)}/{W * (H - 8)}: B1 tile truncation]")
        if kind == "monster":
            port = diffs_in(a, b, [PORTRAIT])
            extra = (f" [informational portrait diff {len(port)}/"
                     f"{PORTRAIT[2] * PORTRAIT[3]}: animation phase]")
        if diffs:
            xs = [d[0] for d in diffs]
            ys = [d[1] for d in diffs]
            sample = ", ".join("(%d,%d) B1=%02X B2=%02X" % d for d in diffs[:8])
            check(False, name, f"{kind}, {note}: {len(diffs)}/{total} px "
                               f"bbox x{min(xs)}..{max(xs)} y{min(ys)}.."
                               f"{max(ys)}: {sample}{extra}")
            # Diff-mask PNG for eyeballing.
            try:
                from PIL import Image
                mask = Image.new("P", (W, H), 0)
                px = mask.load()
                for (x, y, _av, _bv) in diffs:
                    px[x, y] = 255
                mask.save(os.path.join(work, name + "-diffmask.png"))
            except ImportError:
                pass
        else:
            check(True, name, f"{kind}, {note}: identical ({total} px){extra}")
    print("cluebook_compare: %s (%d steps, %d failing)" % (
        "FAIL" if FAILURES else "PASS", len(STEPS), len(FAILURES)))
    if FAILURES:
        print("failing: %s" % ", ".join(FAILURES))
    return 1 if FAILURES else 0


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 clue-book gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (folder link)")
    ap.add_argument("--work", help="run dir (default build/runs/port-cluebook/<stamp>)")
    ap.add_argument("--b1-only", action="store_true", help="capture B1 only")
    ap.add_argument("--b2-only", action="store_true", help="capture B2 only (needs work/SAVGAME1)")
    ap.add_argument("--compare-only", action="store_true", help="compare existing frames")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else os.path.join(
        root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else os.path.join(
        root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not args.compare_only and not os.path.exists(path):
            raise SystemExit(f"cluebook_compare: {label} binary missing: {path}")
    if args.work:
        work = os.path.abspath(args.work)
    else:
        stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
        work = os.path.join(root, "build/runs/port-cluebook", stamp)
    os.makedirs(work, exist_ok=True)
    print(f"run dir: {work}", flush=True)
    print(f"B1-C: {b1_bin}\nB2:   {b2_bin}", flush=True)
    savgame1 = os.path.join(work, "SAVGAME1")
    if not args.compare_only and not args.b2_only:
        savgame1 = run_b1(root, b1_bin, work)
    if args.b1_only and not args.compare_only:
        return 0
    if not args.compare_only and not args.b1_only:
        if not os.path.exists(savgame1):
            raise SystemExit(f"cluebook_compare: {savgame1} missing "
                             "(run the B1 stage first)")
        run_b2(root, b2_bin, work, savgame1)
    if args.b2_only and not args.compare_only:
        return 0
    return compare(work)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
