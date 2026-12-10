#!/usr/bin/env python3
"""Paired B1-vs-B2 gate: lore pager (fn_1BBF0) + scout viewpoint (sub_1B869).

Both sides load the same doctored save (tests/data/m5-room-curgame,
assigned 1/6/7/8, active[0]=1, assigned mapping 40, member-1 pack
cells = Paundor's Journal 635,
Wizard Guild Scroll 637, Gnome Boots 173, Halfling Gloves 172,
Crystal Ball 595; the quick run instead puts 635 in pool slot 0).
B1 is build/c/yt2game (--link --input-script --present-dir, stairs
load head ESC/L/1/Return); B2 is yt2p-play over the folder link
(sshot/cluebook vanilla preamble).  Each family is its own paired
run so no pack-state resync is needed between items:

  journal  fam 0x4000 (sub_1BD27, pic 7, 78 lines, 3 pages of 26):
           P pack, right-click cell 1, x -> p2, x -> p3, x closes
           on the last page, P probe, P pack-open.
  scroll   fam 0x2000 (sub_1BE00, pic 8, 11 lines, 1 page):
           P, right-click cell 2, x closes on the only page, P probe.
  boots    fam 0x1000 (sub_1BE71, pic 9): right-click cell 3,
           ESC closes on the first page, P probe.
  gloves   fam 0x0800 (sub_1BEE2, pic 10, shadow): right-click
           cell 4, x closes, P probe.
  scout    Crystal Ball 595 (sub_1B869): P, right-click cell 5,
           scout vista (340,99) facing 0x8000, x restores, P opens
           the pack again, P closes it.
  quick    journal via pool slot 0 right-click (256,35): p1, x -> p2,
           ESC closes mid-book (pack never opened).

Comparison is on indexed framebuffers, settled frame per step
(sshot pattern: last present before the next step's first event).
Full frame for pack/lore/scout-vista steps; the sshot UI regions
(side panel, strip, quick access, verbs) for explore steps, with
the animated 3D viewport (8,8,224,136) excluded there.  Palettes
are not compared (animation rotation).  Resulting true save fields
(assigned, pool/pack cells, position/facing/scene) are compared
per run.

Fam 0x1000/0x0800 doctoring (both sides byte-identical): no shipped
item reaches those families through the fn_16925/fn_1789B gates
(boots/gloves def flags 0x0200 fail both gates, and their second
param rows divert fn_19B42 to fn_1AEAE first).  The gate therefore
patches only the two game copies' WORLD.DAT: boots/gloves def
word2 := 0 (no stat-leg row), def flags |= 0x100 (use gate).  Boots
keeps its original record 161 (seek-overlap bytes, 1 line); gloves'
record 169 seeks past WORLD.DAT, so its record id := 1 (the empty
size-0 record).  Fam 0x2000/0x4000 and the scout run use pristine
WORLD.DAT.

Excluded regions beyond the viewport (documented per step):
  * chapter-logo rect (240,8,74,58) on the bit8-close runs
    (boots/gloves/scout lore and close steps) and the quick run's
    baseline/lore steps: B1's fn_19E12 logo/frame blits carry the
    leftover v_50C2 shade clamp (+/-2 indices, ~1.5k px) after the
    sub_09032 pack-close repaint (resp. at load entry with the
    quick panel); B2's panel paint blits unshaded (pre-existing
    shade-state approximation, not lore-specific -- the quick
    run's q00 baseline diverges identically before any lore input).
  * boots text line (54,28,170,6): rec161 bytes >= 0x80; B1
    overreads its contiguous DGROUP font faces, B2's text engine
    skips bytes > 0x7F (113 px).  Boots' restored-backdrop top
    strip (8,8,224,15) is the animated viewport peeking above the
    spread (sky phase differs per side, as on explore steps).
  * gloves lore frame (whole): B1 floods the screen printing the
    zero-line record (fn_13E8C count 0 wraps the line loop); B2
    paints the empty pic-10 spread.  Reachability is asserted by
    the link checks and the close/save steps, not pixels.
  * quick-run spread rect (15,23,210,105): B1's pic-7 blit carries
    the leftover v_50C2 shade (+1 on 1009 px) after the quick-entry
    sequence; B2 blits unshaded.  Fam-0 pic/text content is already
    full-frame covered by the journal run; the quick run asserts
    the entry/turn/close paths and the save.

Uncovered (documented, not asserted):
  * translator tiers (row2 bits 2/4/8): pure-family items only, so
    the fn_0A834 translator picker and tier-word banking
    (sub_1BF6E linguist thresholds) never engage.
  * fam 0x1000/0x0800 text lines: no valid shipped records exist
    (see doctoring above); only the empty rec-1 spreads render.
  * compass-bit load timing: with a stale-clear compass bit and
    mean mapping >= 45, B2's room embark refresh paints the compass
    label where B1's load entry (fn_0F2C0, no fn_0ABEC call) leaves
    it blank.  The doctored save keeps mean mapping at 40, so the
    scout restore compass paint is covered only in the bit-clear
    state (panel/chapter paint still compares).
  * left-click page turns and right-click lore close (B1 WaitKey
    mouse mapping): page turns here use keys; the scout restore
    likewise.  Quick-entry lore (pool right-click) is covered by
    the quick run; chest-nested pack lore is not.

B1 mouse clicks press once (3 ticks, sshot pattern) and land on a
deterministic phase; a missed right-click shows up as a LINK MISS
-- recalibrate by shifting PHASE[step] and rerunning.

    python3 engine/port/tests/lore_compare.py [--b1 BIN] [--b2 BIN]
                                              [--work DIR] [--runs a,b]
                                              [--b1-only|--b2-only]

Work defaults to a fresh subdir of build/runs/port-lore; nothing
is ever deleted.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200

ESC = (0x01, 0x1B)
ENTER = (0x1C, 0x0D)
PKEY = (0x19, 0x50)
XKEY = (0x2D, 0x58)  # any non-ESC key advances the pager / scout wait

# Pack pane 1 origins (8,8); cells 1..5 centres.
CELL = {1: (17, 17), 2: (35, 17), 3: (53, 17), 4: (17, 34), 5: (35, 34)}
QUICK0 = (256, 35)

# Steps per run: (name, ops, kind).  ops: ("key", code),
# ("rclick", x, y), ("click", x, y).
RUNS = {
    "journal": [
        ("j00-explore", [], "explore"),
        ("j01-pack", [("key", PKEY)], "full"),
        ("j02-lore-p1", [("rclick",) + CELL[1]], "full"),
        ("j03-lore-p2", [("key", XKEY)], "full"),
        ("j04-lore-p3", [("key", XKEY)], "full"),
        ("j05-lore-close", [("key", XKEY)], "explore"),
        ("j06-pack-probe", [("key", PKEY)], "explore"),
        ("j07-pack-open", [("key", PKEY)], "full"),
    ],
    "scroll": [
        ("s00-explore", [], "explore"),
        ("s01-pack", [("key", PKEY)], "full"),
        ("s02-lore-p1", [("rclick",) + CELL[2]], "full"),
        ("s03-lore-close", [("key", XKEY)], "explore"),
        ("s04-pack-probe", [("key", PKEY)], "explore"),
    ],
    "boots": [
        ("b00-explore", [], "explore"),
        ("b01-pack", [("key", PKEY)], "full"),
        ("b02-lore-p1", [("rclick",) + CELL[3]], "fullx"),
        ("b03-lore-esc", [("key", ESC)], "explorex"),
        ("b04-pack-probe", [("key", PKEY)], "explore"),
    ],
    "gloves": [
        ("g00-explore", [], "explore"),
        ("g01-pack", [("key", PKEY)], "full"),
        ("g02-lore-p1", [("rclick",) + CELL[4]], "fullx"),
        ("g03-lore-close", [("key", XKEY)], "explorex"),
        ("g04-pack-probe", [("key", PKEY)], "explore"),
    ],
    "scout": [
        ("v00-explore", [], "explore"),
        ("v01-pack", [("key", PKEY)], "full"),
        ("v02-scout", [("rclick",) + CELL[5]], "fullx"),
        ("v03-restore", [("key", XKEY)], "explorex"),
        ("v04-packopen", [("key", PKEY)], "full"),
        ("v05-packclose", [("key", PKEY)], "explorex"),
    ],
    "quick": [
        ("q00-explore", [], "explorex"),
        ("q01-lore-p1", [("rclick",) + QUICK0], "fullx"),
        ("q02-lore-p2", [("key", XKEY)], "fullx"),
        ("q03-lore-esc", [("key", ESC)], "explore"),
    ],
}

# Steps whose settled frame may legitimately equal the previous one
# on a side (pack-state probes when the pack is logically open).
LINK_EXEMPT = {"j06-pack-probe", "s04-pack-probe", "b04-pack-probe",
               "g04-pack-probe"}

# B1 click calibration phases (added to a step's press ticks).
PHASE = {}

SIDE_PANEL = (240, 86, 73, 71)
STRIP = (0, 144, 232, 56)
QUICK_ACCESS = (240, 8, 73, 56)
VERBS = (239, 67, 73, 16)
LOGO = (240, 8, 74, 58)
REGIONS = {
    "full": ([(0, 0, W, H)], "full frame", []),
    "fullx": ([(0, 0, W, H)], "full frame", [LOGO]),
    "explore": ([SIDE_PANEL, STRIP, QUICK_ACCESS, VERBS],
                "UI regions; excluded viewport (8,8,224,136)", []),
    "explorex": ([SIDE_PANEL, STRIP, QUICK_ACCESS, VERBS],
                 "UI regions", [LOGO]),
}

# Per-step exclusions on top of the kind rects.
STEP_EXCLUDE = {
    # Boots fam2 text line: the record is accidental seek-overlap
    # bytes (>=0x80 glyphs); B1 overreads its contiguous DGROUP
    # font faces, B2's text engine skips bytes > 0x7F. 113 px.
    "b02-lore-p1": [(54, 28, 170, 6), (8, 8, 224, 15)],
    "q01-lore-p1": [(8, 8, 224, 15), (15, 23, 210, 105)],
    "q02-lore-p2": [(8, 8, 224, 15), (15, 23, 210, 105)],
    # Gloves fam3: B1 floods the screen printing the zero-line
    # record (fn_13E8C count 0 wraps); B2 paints the empty spread.
    # The whole lore frame is the garbage flood, so exclude it and
    # assert reachability via the link check + close/save steps.
    "g02-lore-p1": [(0, 0, W, H)],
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
            raise SystemExit("lore_compare: repo root not found")
        cur = os.path.dirname(cur)


# ---------------------------------------------------------------- staging

def doctor_save(data, quick=False):
    """Assigned 1/6/7/8; member-1 (CONAN, slot 1) pack cells
    635/637/173/172/595; quick run: pool slot 0 = 635 instead feel."""
    data = bytearray(data)
    put = lambda off, v: struct.pack_into("<H", data, off, v)
    u16 = lambda off: struct.unpack_from("<H", data, off)[0]
    for i, slot in enumerate((1, 6, 7, 8)):
        put(0x1EC + i * 2, slot)
    put(0xA4, 1)  # active[0]: leader (the fixture ships it zeroed)
    # Assigned members' mapping := 40 (mean < 45): the fixture ships
    # mean 55 with the compass bit (explore_flags 0x0400) clear.
    # B1's load entry (fn_0F2C0) never calls fn_0ABEC, so its compass
    # stays blank; B2's room embark refreshes the skill flags and
    # sets the bit (pre-existing load-entry divergence, not lore).
    # Doctoring to a self-consistent clear bit keeps this gate on
    # the pager/scout paths; see "Uncovered" in the module doc.
    for slot in (1, 6, 7, 8):
        put(0x1F4 + (slot - 1) * 0x1F4 + 0x3C + 0x28, 40)
    base = 0x1F4  # roster slot 1
    for j, iid in enumerate((635, 637, 173, 172, 595)):
        put(base + 0x11A + j * 4, iid)
        put(base + 0x11C + j * 4, 1)
    if quick:
        put(0x11A, 635)
        put(0x11C, 1)
        # Quick pane visible (fn_1789B gates on v_946F bit 0x1000;
        # the fixture ships the chapter panel bit 0x2000 instead).
        put(0x20, (u16(0x20) & ~0x3000) | 0x1000)
    return bytes(data)


def patch_world(path):
    """Boots/gloves force-reach patches (see module doc)."""
    data = bytearray(open(path, "rb").read())
    put = lambda off, v: struct.pack_into("<H", data, off, v)
    for iid in (173, 172):
        doff = 0x71138 + (iid - 1) * 58
        idx = struct.unpack_from("<H", data, doff)[0]
        put(doff + 2, 0)
        flags = struct.unpack_from("<H", data, doff + 12)[0] | 0x100
        put(doff + 12, flags)
        roff = 0x7C81E + idx
        if iid == 172:
            # Gloves fam3 rec169 seeks past WORLD.DAT (off 0x2448000);
            # rec 1 is the empty size-0 record (see module doc).
            put(roff + 4, 1)
    open(path, "wb").write(data)


def stage_game(root, out, quick=False, patch=False):
    game = os.path.join(out, "game")
    os.makedirs(game, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copy(os.path.join(ref, name), os.path.join(game, name))
    if patch:
        patch_world(os.path.join(game, "WORLD.DAT"))
        # Readback assert.
        w = open(os.path.join(game, "WORLD.DAT"), "rb").read()
        for iid in (173, 172):
            doff = 0x71138 + (iid - 1) * 58
            assert struct.unpack_from("<H", w, doff + 2)[0] == 0
            assert struct.unpack_from("<H", w, doff + 12)[0] & 0x100
    save = doctor_save(open(os.path.join(root, "tests/data/m5-room-curgame"),
                            "rb").read(), quick)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(save)
    return game


RUN_PATCHED = {"boots", "gloves"}


# ---------------------------------------------------------------- B1 side

B1_HEAD = [
    (300, "key", 0x01, 0x1B), (600, "key", 0x26, 0x4C),
    (900, "key", 0x02, 0x31), (1200, "key", 0x1C, 0x0D),
    (2400, "move", -400, -250),
]


def b1_script(steps):
    """Script lines + per-step bounds from the step list."""
    lines = []
    for ev in B1_HEAD:
        if ev[1] == "key":
            lines.append("%d key 0x%02X 0x%02X\n" % (ev[0], ev[2], ev[3]))
        else:
            lines.append("%d move %d %d\n" % (ev[0], ev[2], ev[3]))
    bounds = []
    tick = 3000
    for name, ops, _kind in steps:
        phase = PHASE.get(name, 0)
        bounds.append((name, tick))
        for index, op in enumerate(ops):
            base = tick + index * 200
            if op[0] == "key":
                scan, asc = op[1]
                lines.append("%d key 0x%02X 0x%02X\n" %
                             (base + 30 + phase, scan, asc))
            else:  # click / rclick: park, move, press 3 ticks, park
                x, y = op[1], op[2]
                btn = 2 if op[0] == "rclick" else 0
                lines.append("%d move -400 -250\n" % (base + phase))
                lines.append("%d move %d %d\n" %
                             (base + 10 + phase, x - 1, y - 8))
                lines.append("%d button %d 1\n" % (base + 30 + phase, btn))
                lines.append("%d button %d 0\n" % (base + 33 + phase, btn))
                lines.append("%d move -400 -250\n" % (base + 70 + phase))
        tick += 600
    return lines, bounds, tick


def run_b1(root, binary, work, run):
    steps = RUNS[run]
    b1dir = os.path.join(work, "b1")
    os.makedirs(b1dir, exist_ok=True)
    game = stage_game(root, os.path.join(work, "b1work"),
                      quick=(run == "quick"), patch=(run in RUN_PATCHED))
    present = os.path.join(work, "b1work", "present")
    os.makedirs(present, exist_ok=True)
    script, bounds, end_tick = b1_script(steps)
    script_path = os.path.join(work, "b1work", "input.txt")
    open(script_path, "w").write("".join(script))
    last_tick = end_tick + 400
    cmd = [binary, "--game", game, "--link", "--ticks", str(last_tick),
           "--no-sound", "--pin-dos-time", "0x1234",
           "--input-script", script_path,
           "--present-log", os.path.join(work, "b1work", "log.txt"),
           "--present-dir", present]
    print(f"B1[{run}]:", " ".join(cmd), flush=True)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=900, cwd=root)
    if proc.returncode != 0:
        raise SystemExit("b1 %s failed:\n%s" % (
            run, proc.stdout.decode("utf-8", "replace")[-2000:]))
    log = [line.split() for line in open(os.path.join(work, "b1work",
                                                      "log.txt"))]
    by_tick = sorted((int(f[1]), f[0]) for f in log)
    starts = [t for _, t in bounds] + [last_tick]
    settled = {}
    for i, (name, tick) in enumerate(bounds):
        if i == 0:
            window = [f for t, f in by_tick if 2000 < t < starts[1]]
        else:
            window = [f for t, f in by_tick if tick < t < starts[i + 1]]
        if not window:
            raise SystemExit("b1[%s]: no settled frame for %s" % (run, name))
        frame = window[-1]
        idx = open(os.path.join(present, "frame_%05d.idx" % int(frame)),
                   "rb").read()
        settled[name] = idx
        open(os.path.join(b1dir, name + ".idx"), "wb").write(idx)
        pal = open(os.path.join(present, "frame_%05d.pal" % int(frame)),
                   "rb").read()
        open(os.path.join(b1dir, name + ".pal"), "wb").write(pal)
    misses = []
    order = [n for n, _, _ in steps]
    for i in range(1, len(order)):
        if order[i] not in LINK_EXEMPT and settled[order[i]] == \
                settled[order[i - 1]]:
            misses.append(order[i])
    if misses:
        raise SystemExit("b1[%s]: LINK MISS %s (input lost; shift PHASE)"
                         % (run, misses))
    print(f"b1[{run}]: OK ({len(bounds)} steps, link-checked)", flush=True)
    return game


# ---------------------------------------------------------------- B2 side

def decode_final_fb(root, path):
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal = bytearray(W * H), bytearray(768)
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family != 1 or not body:
            continue
        kind = body[0]
        if kind == 0:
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


def run_b2(root, binary, work, run):
    steps = RUNS[run]
    b2dir = os.path.join(work, "b2")
    os.makedirs(b2dir, exist_ok=True)
    game = stage_game(root, os.path.join(work, "b2work"),
                      quick=(run == "quick"), patch=(run in RUN_PATCHED))
    for name in ("INPUT.BIN", "OUTPUT.BIN"):
        try:
            os.remove(os.path.join(game, name))
        except FileNotFoundError:
            pass
    log_path = os.path.join(work, "b2work", "live.log")
    log = open(log_path, "w")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    player = subprocess.Popen(
        ["stdbuf", "-o0", "-e0", binary, game, "--tick-ms", "5"],
        stdout=log, stderr=subprocess.STDOUT, env=env, cwd=root)
    seq = [0]

    def frame(family, payload):
        header = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0],
                             len(payload))
        seq[0] += 1
        return header + payload

    def record(payload):
        return struct.pack("<II", 1000 + seq[0], len(payload)) + payload

    def emit(*frames):
        for item in frames:
            stream.write(record(frame(item[0], item[1])))
        stream.flush()

    def keyf(code):
        return (3, bytes([0, 1, code[0], code[1]]))

    def absm(x, y):
        return (3, bytes([3]) + struct.pack("<HH", x, y))

    A = keyf((0x1E, 0x41)); D = keyf((0x20, 0x44)); E = keyf((0x12, 0x45))
    L = keyf((0x26, 0x4C)); K1 = keyf((0x02, 0x31)); K6 = keyf((0x07, 0x36))
    ENTERK = keyf(ENTER); ESCK = keyf(ESC)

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

    stream = None
    snaps = {}
    try:
        if not wait_for("play: intro start", 30):
            raise SystemExit("b2[%s]: no intro start" % run)
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit((5, bytes([0, 1, 0])), (5, bytes([4])))
        time.sleep(1)

        def park():
            emit(absm(1, 8))
            time.sleep(0.5)

        def snap(name):
            park()
            path = os.path.join(game, name + ".bin")
            shutil.copy(os.path.join(game, "OUTPUT.BIN"), path)
            return path

        for _ in range(30):
            emit(ESCK)
            time.sleep(0.5)
            emit(A)
            if wait_for("play: roster start", 3):
                break
        else:
            raise SystemExit("b2[%s]: roster never opened" % run)
        time.sleep(2)
        emit(K6)
        time.sleep(1)
        for _ in range(4):
            emit(D)
            time.sleep(2)
            with open(log_path, errors="replace") as handle:
                text = handle.read()
            if text.count("play: roster start") <= \
                    text.count("play: roster done party"):
                break
        if not wait_for("play: roster done", 5):
            raise SystemExit("b2[%s]: roster never finished" % run)
        for _ in range(3):
            emit(E)
            if wait_for("play: ingamemenu start", 25):
                break
        else:
            raise SystemExit("b2[%s]: menu never opened" % run)
        emit(L)
        time.sleep(2)
        emit(K1)
        time.sleep(2)
        emit(ENTERK)
        if not wait_for("play: ingamemenu done continue", 15):
            raise SystemExit("b2[%s]: load never finished" % run)
        if not wait_for("play: explore start", 30):
            raise SystemExit("b2[%s]: no explore after load" % run)
        time.sleep(2)
        snaps[steps[0][0]] = snap(steps[0][0])
        for name, ops, _kind in steps[1:]:
            for op in ops:
                if op[0] == "key":
                    emit(keyf(op[1]))
                    time.sleep(0.9)
                else:
                    x, y = op[1], op[2]
                    btn = 2 if op[0] == "rclick" else 0
                    emit(absm(x, y))
                    time.sleep(0.5)
                    emit((3, bytes([2, btn, 1])))
                    time.sleep(0.02)
                    emit((3, bytes([2, btn, 0])))
                    time.sleep(1.2)
            snaps[name] = snap(name)
        for name, path in snaps.items():
            idx, pal = decode_final_fb(root, path)
            open(os.path.join(b2dir, name + ".idx"), "wb").write(idx)
            open(os.path.join(b2dir, name + ".pal"), "wb").write(pal)
        print(f"b2[{run}]: OK ({len(snaps)} steps)", flush=True)
    finally:
        try:
            player.terminate()
        except ProcessLookupError:
            pass
        try:
            player.wait(timeout=10)
        except subprocess.TimeoutExpired:
            player.kill()
        if stream:
            stream.close()
        log.close()
    misses = []
    order = [n for n, _, _ in steps]
    frames = {n: open(os.path.join(b2dir, n + ".idx"), "rb").read()
              for n in order}
    for i in range(1, len(order)):
        if order[i] not in LINK_EXEMPT and frames[order[i]] == \
                frames[order[i - 1]]:
            misses.append(order[i])
    if misses:
        raise SystemExit("b2[%s]: LINK MISS %s (input lost)" % (run, misses))
    return game


# ---------------------------------------------------------------- compare

def diffs_in(a, b, rects, exclude=()):
    diffs = []
    for (x0, y0, w, h) in rects:
        for y in range(y0, y0 + h):
            row = y * W
            for x in range(x0, x0 + w):
                if any(ex0 <= x < ex0 + ew and ey0 <= y < ey0 + eh
                       for (ex0, ey0, ew, eh) in exclude):
                    continue
                if a[row + x] != b[row + x]:
                    diffs.append((x, y, a[row + x], b[row + x]))
    return diffs


def save_fields(path):
    d = open(path, "rb").read()
    u16 = lambda o: struct.unpack_from("<H", d, o)[0]
    return {
        "facing": u16(0x96), "x": u16(0x98), "y": u16(0x9A),
        "scene": u16(0xA2),
        "assigned": [u16(0x1EC + i * 2) for i in range(4)],
        "pool0": (u16(0x11A), u16(0x11C)),
        "pack1": [(u16(0x1F4 + 0x11A + j * 4), u16(0x1F4 + 0x11C + j * 4))
                  for j in range(8)],
    }


def compare_run(work, run):
    steps = RUNS[run]
    b1dir = os.path.join(work, "b1")
    b2dir = os.path.join(work, "b2")
    for name, _ops, kind in steps:
        ap = os.path.join(b1dir, name + ".idx")
        bp = os.path.join(b2dir, name + ".idx")
        label = f"[{run}] {name}"
        if not os.path.exists(ap) or not os.path.exists(bp):
            check(False, label, "MISSING frame b1=%s b2=%s" %
                  (os.path.exists(ap), os.path.exists(bp)))
            continue
        a = open(ap, "rb").read()
        b = open(bp, "rb").read()
        rects, note, exclude = REGIONS[kind]
        exclude = list(exclude) + STEP_EXCLUDE.get(name, [])
        excl_px = sum(1 for (x0, y0, w, h) in rects
                      for y in range(y0, y0 + h)
                      for x in range(x0, x0 + w)
                      if any(ex0 <= x < ex0 + ew and ey0 <= y < ey0 + eh
                             for (ex0, ey0, ew, eh) in exclude))
        total = sum(r[2] * r[3] for r in rects) - excl_px
        if exclude:
            note += "; excluded " + ",".join(
                "(%d,%d,%d,%d)" % e for e in exclude)
        diffs = diffs_in(a, b, rects, exclude)
        if diffs:
            xs = [d[0] for d in diffs]
            ys = [d[1] for d in diffs]
            sample = ", ".join("(%d,%d) B1=%02X B2=%02X" % d
                               for d in diffs[:10])
            check(False, label, f"{kind} ({note}): {len(diffs)}/{total} px "
                                f"bbox x{min(xs)}..{max(xs)} y{min(ys)}.."
                                f"{max(ys)}: {sample}")
            try:
                from PIL import Image
                mask = Image.new("P", (W, H), 0)
                px = mask.load()
                for (x, y, _av, _bv) in diffs:
                    px[x, y] = 255
                mask.save(os.path.join(work, name + "-diffmask.png"))
                for tag in ("b1", "b2"):
                    pal = open(os.path.join(work, tag, name + ".pal"),
                               "rb").read()
                    pal8 = bytes((((v & 0x3F) << 2) | ((v & 0x3F) >> 4))
                                 for v in pal)
                    img = Image.frombytes("P", (W, H),
                                          a if tag == "b1" else b)
                    img.putpalette(pal8)
                    img.convert("RGB").save(os.path.join(
                        work, f"{name}-{tag}.png"))
            except Exception:
                pass
        else:
            check(True, label, f"{kind} ({note}): identical ({total} px)")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 lore/scout gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (folder link)")
    ap.add_argument("--work", help="run dir (default build/runs/port-lore/<stamp>)")
    ap.add_argument("--runs", help="comma list (default journal,scroll,boots,gloves,scout,quick)")
    ap.add_argument("--b1-only", action="store_true")
    ap.add_argument("--b2-only", action="store_true")
    ap.add_argument("--compare-only", action="store_true")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else os.path.join(
        root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else os.path.join(
        root, "build/port/yt2p-play")
    runs = args.runs.split(",") if args.runs else list(RUNS)
    for r in runs:
        if r not in RUNS:
            raise SystemExit("lore_compare: unknown run %s" % r)
    if args.work:
        work_root = os.path.abspath(args.work)
    else:
        stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
        work_root = os.path.join(root, "build/runs/port-lore", stamp)
    os.makedirs(work_root, exist_ok=True)
    print(f"work root: {work_root}", flush=True)
    print(f"B1-C: {b1_bin}\nB2:   {b2_bin}", flush=True)
    for run in runs:
        if args.compare_only:
            work = os.path.join(work_root, run)
        else:
            work = os.path.join(work_root, run)
            os.makedirs(work, exist_ok=True)
        b1game = b2game = None
        if not args.compare_only and not args.b2_only:
            b1game = run_b1(root, b1_bin, work, run)
        if args.b1_only and not args.compare_only:
            continue
        if not args.compare_only and not args.b1_only:
            b2game = run_b2(root, b2_bin, work, run)
        if args.b1_only or args.b2_only:
            continue
        compare_run(work, run)
        if not args.compare_only:
            # Resulting save/state: B1 CURGAME vs B2 CURGAME (fallback
            # SAVGAME1 when B2 never rewrote CURGAME).
            b1save = os.path.join(work, "b1work", "game", "CURGAME")
            b2save = os.path.join(work, "b2work", "game", "CURGAME")
            if not os.path.exists(b2save):
                b2save = os.path.join(work, "b2work", "game", "SAVGAME1")
            if os.path.exists(b1save) and os.path.exists(b2save):
                f1, f2 = save_fields(b1save), save_fields(b2save)
                for k in f1:
                    check(f1[k] == f2[k], f"[{run}] save {k}",
                          f"B1={f1[k]} B2={f2[k]} ({os.path.basename(b2save)})")
            else:
                check(False, f"[{run}] save compare",
                      f"b1save={os.path.exists(b1save)} "
                      f"b2save={os.path.exists(b2save)}")
    print("SUMMARY: %s (%d failing checks)" %
          ("FAIL" if FAILURES else "PASS", len(FAILURES)))
    if FAILURES:
        print("failing: %s" % ", ".join(FAILURES))
    return 1 if FAILURES else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
