#!/usr/bin/env python3
"""Paired executable-B1 vs B2 gate: translator picker + speaker tiers.

Both engines run from the same doctored save (fixture
tests/data/m5-room-curgame; assigned 1/6/7/8) and the same step
script.  Patterns: lore_compare.py (pack lore runs) and
dialogue_compare.py (talk runs); B1 is build/c/yt2game (oracle
only), B2 is the candidate yt2p-play over the folder link.

Lore tiers (fn_1BBF0/sub_1BF6E; param-row word2 bits 2/4/8 select
banks 2/3/1 with linguistics thresholds 85/90/95/105,
75/80/85/90, 65/70/75/80): shipped translator items are BOOK OF
MAGIC 644 (0x4008, fam 0 rec 4), OGRE POETRY 657 (0x4002, fam 0
rec 6) and the 0x2008 scrolls.  No shipped item carries bit 4, so
bit4 runs patch one word2 bit in the staged WORLD.DAT copy (both
sides identical; base item 637 WIZARD GUILD SCROLL fam 1 rec 1,
word2 |= 4).  Bands covered per tier: all-alien (below first
threshold), a zeros=2 band, and plain (at/above top) where listed.

Dialogue tiers (fn_0CBFD; speaker 2/6/4 -> banks 1/3/2,
thresholds 65/70/75/80, 75/80/85/90, 85/90/95/105): natural
speaker-4 NPC 64 (player at (145,110) facing WEST, talk cell
(144,110)).  No shipped header carries speaker 6, so speaker-2/6
runs patch NPC 64's header speaker word in the staged WORLD.DAT
(same synthetic-patch pattern as dialogue_compare's pay arms).

Picker paths (fn_0A834 dialog 11, F-keys): no saved translator ->
picker -> F-pick; saved fit translator -> direct open; saved dead
translator (status & 0x1C40) -> buzz + picker; pick a dead member
-> buzz, picker stays; picker ESC cancels.  Saved translator is
party active[3] (save +0xAA).

Comparison: settled presents per step (lore: full frame for
pack/lore/picker steps, UI regions for explore steps, viewport
excluded there; talk: dialogue rect + side strip + palette
0-207, picker steps side strip only, close steps modal-left
assert).  Resulting SAVGAME1 fields after a shared D/S/1/LIVE
menu-save tail are compared (quest words, active/assigned,
position, per-slot linguistics/status/pack), plus per-scenario
absolute expectations on both saves.

    python3 engine/port/tests/translator_compare.py
        [--only NAME]... [--b1 BIN] [--b2 BIN] [--work DIR]

Timeouts are failures, never passes.  Nothing is ever deleted.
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

ESC = (0x01, 0x1B)
ENTER = (0x1C, 0x0D)
SPACE = (0x39, 0x20)
PKEY = (0x19, 0x50)
XKEY = (0x2D, 0x58)
WEST = 0x2000
CELL1 = (17, 17)  # pack pane 1, cell 1 centre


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
            raise SystemExit("translator_compare: repo root not found")
        cur = os.path.dirname(cur)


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


def scan_of(code):
    if code == "ESC":
        return ESC
    if code == "ENTER":
        return ENTER
    if code == "SPACE":
        return SPACE
    if code.startswith("F") and code[1:].isdigit():
        return (0x3A + int(code[1:]), 0x00)
    return SCAN[code]


def bcd_bytes(value):
    pairs = [(value // 10 ** 6) % 100, (value // 10 ** 4) % 100,
             (value // 100) % 100, value % 100]
    return bytes(((p // 10) << 4) | (p % 10) for p in pairs)


def bcd_value(raw):
    v = 0
    for b in raw:
        v = v * 100 + (b >> 4) * 10 + (b & 15)
    return v


# ---------------------------------------------------------------- stage

def stage(root, game, spec):
    os.makedirs(game, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    world = bytearray(open(os.path.join(ref, "WORLD.DAT"), "rb").read())
    # Synthetic speaker word (NPC 64 header at +2).
    if spec.get("world_speaker") is not None:
        npc, value = spec["world_speaker"]
        at = 0x167822 + npc * 40 + 2
        struct.pack_into("<H", world, at, value)
    # Synthetic lore tier bit on an item's param row (word2).
    if spec.get("world_lore_bit") is not None:
        iid, bit = spec["world_lore_bit"]
        doff = 0x71138 + (iid - 1) * 58
        idx0 = struct.unpack_from("<H", world, doff)[0]
        flags = struct.unpack_from("<H", world, doff + 12)[0]
        assert flags & 0x100, flags
        roff = 0x7D502 + idx0
        cur = struct.unpack_from("<H", world, roff + 2)[0]
        struct.pack_into("<H", world, roff + 2, cur | bit)
    open(os.path.join(game, "WORLD.DAT"), "wb").write(world)
    shutil.copyfile(os.path.join(ref, "PICTURES.VGA"),
                    os.path.join(game, "PICTURES.VGA"))
    data = bytearray(open(os.path.join(root, "tests/data/m5-room-curgame"),
                          "rb").read())

    def put(off, v):
        struct.pack_into("<H", data, off, v)

    if spec.get("pos"):
        x, y, facing = spec["pos"]
        put(0x96, facing); put(0x98, x); put(0x9A, y); put(0xA2, 0x1A4)
    for i, slot in enumerate((1, 6, 7, 8)):
        put(0x1EC + i * 2, slot)
    active = spec.get("active", (1, 0, 0, 0))
    for i, v in enumerate(active):
        put(0xA4 + i * 2, v)
    if spec.get("mapping40"):
        for slot in (1, 6, 7, 8):
            put(0x1F4 + (slot - 1) * 0x1F4 + 0x3C + 0x28, 40)
    for slot, patch in spec.get("slots", {}).items():
        base = 0x1F4 + (slot - 1) * 0x1F4
        if "ling" in patch:
            put(base + 0x3C + 0x32, patch["ling"])
            put(base + 0x7C + 0x32, patch["ling"])
        if "status" in patch:
            put(base + 0x1C, patch["status"])
        for i, (item, count) in enumerate(patch.get("pack", ())):
            put(base + 0x11A + i * 4, item)
            put(base + 0x11A + i * 4 + 2, count)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    # Readback asserts.
    u16 = lambda off: struct.unpack_from("<H", data, off)[0]
    check(u16(0xAA) == active[3], f"{spec['name']} stage active3",
          f"active3={u16(0xAA)} want {active[3]}")
    for slot, patch in spec.get("slots", {}).items():
        base = 0x1F4 + (slot - 1) * 0x1F4
        if "ling" in patch:
            assert u16(base + 0x3C + 0x32) == patch["ling"]
    return data


def parse_save(path):
    d = open(path, "rb").read()
    u16 = lambda off: struct.unpack_from("<H", d, off)[0]
    out = {
        "quest": [u16(0xD2 + i * 2) for i in range(36)],
        "gold": bcd_value(d[0xB4:0xB8]),
        "ore": bcd_value(d[0xB8:0xBC]),
        "nuore": bcd_value(d[0xBC:0xC0]),
        "facing": u16(0x96), "x": u16(0x98), "y": u16(0x9A),
        "assigned": [u16(0x1EC + i * 2) for i in range(4)],
        "active": [u16(0xA4 + i * 2) for i in range(4)],
        "slots": {},
    }
    for slot in range(1, 10):
        base = 0x1F4 + (slot - 1) * 0x1F4
        if not d[base]:
            continue
        out["slots"][slot] = {
            "status": u16(base + 0x1C),
            "ling_cur": u16(base + 0x3C + 0x32),
            "ling_max": u16(base + 0x7C + 0x32),
            "pack": [(u16(base + 0x11A + i * 4),
                      u16(base + 0x11A + i * 4 + 2)) for i in range(8)],
            "cur": [u16(base + 0x3C + i * 2) for i in range(32)],
            "max": [u16(base + 0x7C + i * 2) for i in range(32)],
        }
    return out


def ling_of(save, slot):
    s = save["slots"].get(slot)
    return s["ling_cur"] if s else None


# --------------------------------------------------------------- save tail

def tail_steps(kind):
    """Menu-save tail (dialogue_compare pattern).  Frames are
    informational; the saved fields are the assertion."""
    out = []
    for i, code in enumerate(("D", "S", "1", "L", "I", "V", "E")):
        out.append((f"tail-{code.lower()}{i}", [("key", scan_of(code))],
                    "info"))
    out.append(("tail-enter1", [("key", ENTER)], "info"))
    out.append(("tail-enter2", [("key", ENTER)], "info"))
    return out


def compare_saves(spec, save1, save2):
    name = spec["name"]
    diffs = []
    if save1["quest"][:30] != save2["quest"][:30]:
        diffs.append("quest words differ")
    for f in ("gold", "ore", "nuore", "facing", "x", "y", "assigned",
              "active"):
        if save1[f] != save2[f]:
            diffs.append(f"{f} B1={save1[f]} B2={save2[f]}")
    for slot in sorted(set(save1["slots"]) | set(save2["slots"])):
        s1, s2 = save1["slots"].get(slot), save2["slots"].get(slot)
        if s1 != s2:
            keys = [k for k in (s1 or s2) if (s1 or {}).get(k) !=
                    (s2 or {}).get(k)]
            diffs.append(
                f"slot{slot} {keys}: B1="
                f"{ {k: (s1 or {}).get(k) for k in keys} } B2="
                f"{ {k: (s2 or {}).get(k) for k in keys} }")
    check(not diffs, f"{name} save fields equal",
          "; ".join(diffs) or "all compared fields equal")
    for label, fn in spec.get("expect", ()):
        check(bool(fn(save1)), f"{name} B1 expect {label}", "")
        check(bool(fn(save2)), f"{name} B2 expect {label}", "")


# ------------------------------------------------------------------ lore

def lore_steps(spec):
    steps = list(spec["steps"])
    # Tail runs from explore: scenarios must close the pack first.
    steps += tail_steps("lore")
    return steps


LORE_EXEMPT = {"tail-enter1", "tail-enter2"}


def lore_b1_script(steps):
    lines = ["300 key 0x01 0x1B\n", "600 key 0x26 0x4C\n",
             "900 key 0x02 0x31\n", "1200 key 0x1C 0x0D\n",
             "2400 move -400 -250\n"]
    bounds = []
    tick = 3000
    for name, ops, _kind in steps:
        bounds.append((name, tick))
        for index, op in enumerate(ops):
            base = tick + index * 200
            if op[0] == "key":
                scan, asc = op[1]
                lines.append("%d key 0x%02X 0x%02X\n" % (base + 30, scan, asc))
            else:
                x, y = op[1], op[2]
                lines.append("%d move -400 -250\n" % base)
                lines.append("%d move %d %d\n" % (base + 10, x - 1, y - 8))
                lines.append("%d button 2 1\n" % (base + 30))
                lines.append("%d button 2 0\n" % (base + 33))
                lines.append("%d move -400 -250\n" % (base + 70))
        tick += 600
    return lines, bounds, tick


def run_lore_b1(root, binary, work, spec):
    steps = lore_steps(spec)
    game = os.path.join(work, "game")
    stage(root, game, spec)
    present = os.path.join(work, "present")
    os.makedirs(present)
    lines, bounds, end_tick = lore_b1_script(steps)
    script_path = os.path.join(work, "input.txt")
    open(script_path, "w").write("".join(lines))
    last_tick = end_tick + 400
    cmd = [binary, "--game", game, "--link", "--ticks", str(last_tick),
           "--no-sound", "--pin-dos-time", "0x1234",
           "--input-script", script_path,
           "--present-log", os.path.join(work, "log.txt"),
           "--present-dir", present]
    print(f"B1 lore[{spec['name']}]:", " ".join(cmd), flush=True)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=900, cwd=root)
    if proc.returncode != 0:
        raise SystemExit("b1 lore %s failed:\n%s" % (
            spec["name"], proc.stdout.decode("utf-8", "replace")[-2000:]))
    log = [line.split() for line in open(os.path.join(work, "log.txt"))]
    by_tick = sorted((int(f[1]), f[0]) for f in log)
    starts = [t for _, t in bounds] + [last_tick]
    settled = {}
    for i, (name, tick) in enumerate(bounds):
        if i == 0:
            window = [f for t, f in by_tick if 2000 < t < starts[1]]
        else:
            window = [f for t, f in by_tick if tick < t < starts[i + 1]]
        if not window:
            raise SystemExit("b1 lore[%s]: no settled frame for %s"
                             % (spec["name"], name))
        frame = window[-1]
        idx = open(os.path.join(present, "frame_%05d.idx" % int(frame)),
                   "rb").read()
        settled[name] = idx
        pal = open(os.path.join(present, "frame_%05d.pal" % int(frame)),
                   "rb").read()
        open(os.path.join(work, name + ".idx"), "wb").write(idx)
        open(os.path.join(work, name + ".pal"), "wb").write(pal)
    misses = []
    order = [n for n, _, _ in steps]
    exempt = LORE_EXEMPT | set(spec.get("link_exempt", ()))
    for i in range(1, len(order)):
        if order[i] not in exempt and order[i].startswith("tail-"):
            continue
        if order[i] not in exempt and settled[order[i]] == \
                settled[order[i - 1]]:
            misses.append(order[i])
    if misses:
        raise SystemExit("b1 lore[%s]: LINK MISS %s" % (spec["name"], misses))
    print(f"b1 lore[{spec['name']}]: OK ({len(bounds)} steps)", flush=True)
    return settled, parse_save(os.path.join(game, "SAVGAME1"))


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
        raise SystemExit("b2 lore: final mode %dx%d != 320x200" % (vw, vh))
    return bytes(fb), bytes(pal)


def run_lore_b2(root, binary, work, spec):
    steps = lore_steps(spec)
    game = os.path.join(work, "game")
    stage(root, game, spec)
    for name in ("INPUT.BIN", "OUTPUT.BIN"):
        try:
            os.remove(os.path.join(game, name))
        except FileNotFoundError:
            pass
    log_path = os.path.join(work, "live.log")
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

    stream = None
    snaps = {}
    try:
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

        if not wait_for("play: intro start", 30):
            raise SystemExit("b2 lore[%s]: no intro start" % spec["name"])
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
            emit(keyf(ESC)); time.sleep(0.5); emit(keyf(scan_of("A")))
            if wait_for("play: roster start", 3):
                break
        else:
            raise SystemExit("b2 lore[%s]: roster never opened" % spec["name"])
        time.sleep(2)
        for code in ("6", "7", "8"):
            emit(keyf(SCAN[code])); time.sleep(1)
        for _ in range(4):
            emit(keyf(scan_of("D"))); time.sleep(2)
            with open(log_path, errors="replace") as handle:
                text = handle.read()
            if text.count("play: roster start") <= \
                    text.count("play: roster done party"):
                break
        if not wait_for("play: roster done", 5):
            raise SystemExit("b2 lore[%s]: roster never finished" % spec["name"])
        for _ in range(3):
            emit(keyf(scan_of("E")))
            if wait_for("play: ingamemenu start", 25):
                break
        else:
            raise SystemExit("b2 lore[%s]: menu never opened" % spec["name"])
        emit(keyf(scan_of("L"))); time.sleep(2)
        emit(keyf(SCAN["1"])); time.sleep(2)
        emit(keyf(ENTER))
        if not wait_for("play: ingamemenu done continue", 15):
            raise SystemExit("b2 lore[%s]: load never finished" % spec["name"])
        if not wait_for("play: explore start", 30):
            raise SystemExit("b2 lore[%s]: no explore" % spec["name"])
        time.sleep(2)
        snaps[steps[0][0]] = snap(steps[0][0])
        for name, ops, _kind in steps[1:]:
            for op in ops:
                if op[0] == "key":
                    emit(keyf(op[1])); time.sleep(0.9)
                else:
                    x, y = op[1], op[2]
                    emit(absm(x, y)); time.sleep(0.5)
                    emit((3, bytes([2, 2, 1])))
                    time.sleep(0.02)
                    emit((3, bytes([2, 2, 0])))
                    time.sleep(1.2)
            snaps[name] = snap(name)
        settled = {}
        for name, path in snaps.items():
            idx, pal = decode_final_fb(root, path)
            settled[name] = idx
            open(os.path.join(work, name + ".idx"), "wb").write(idx)
            open(os.path.join(work, name + ".pal"), "wb").write(pal)
        print(f"b2 lore[{spec['name']}]: OK ({len(snaps)} steps)", flush=True)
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
    exempt = LORE_EXEMPT | set(spec.get("link_exempt", ()))
    for i in range(1, len(order)):
        if order[i] in exempt or order[i].startswith("tail-"):
            continue
        if settled[order[i]] == settled[order[i - 1]]:
            misses.append(order[i])
    if misses:
        raise SystemExit("b2 lore[%s]: LINK MISS %s" % (spec["name"], misses))
    return settled, parse_save(os.path.join(game, "SAVGAME1"))


# lore step kinds: full (full frame), explore (UI regions)
SIDE_PANEL = (240, 86, 73, 71)
STRIP = (0, 144, 232, 56)
QUICK_ACCESS = (240, 8, 73, 56)
VERBS = (239, 67, 73, 16)
LOGO = (240, 8, 74, 58)
LORE_REGIONS = {
    "full": ([(0, 0, W, H)], "full frame", []),
    "fullx": ([(0, 0, W, H)], "full frame", [LOGO]),
    "explore": ([SIDE_PANEL, STRIP, QUICK_ACCESS, VERBS],
                "UI regions; excluded viewport (8,8,224,136)", []),
    "explorex": ([SIDE_PANEL, STRIP, QUICK_ACCESS, VERBS],
                 "UI regions", [LOGO]),
}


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


def compare_lore(spec, work, settled1, settled2, save1, save2):
    steps = lore_steps(spec)
    for name, _ops, kind in steps:
        label = f"[{spec['name']}] {name}"
        if kind == "info":
            a, b = settled1.get(name), settled2.get(name)
            d = (sum(1 for x, y in zip(a, b) if x != y)
                 if a and b and len(a) == len(b) else -1)
            print(f"INFO {label} fulldiff={d}", flush=True)
            continue
        a, b = settled1.get(name), settled2.get(name)
        if a is None or b is None:
            check(False, label, "missing settled frame")
            continue
        rects, note, exclude = LORE_REGIONS[kind]
        diffs = diffs_in(a, b, rects, exclude)
        total = sum(r[2] * r[3] for r in rects)
        if diffs:
            xs = [d[0] for d in diffs]; ys = [d[1] for d in diffs]
            sample = ", ".join("(%d,%d) B1=%02X B2=%02X" % d
                               for d in diffs[:10])
            check(False, label, f"{kind} ({note}): {len(diffs)}/{total} px "
                                f"bbox x{min(xs)}..{max(xs)} y{min(ys)}.."
                                f"{max(ys)}: {sample}")
        else:
            check(True, label, f"{kind} ({note}): identical ({total} px)")
    compare_saves(spec, save1, save2)


# ------------------------------------------------------------------ talk

def talk_steps(spec):
    steps = list(spec["steps"])
    steps += [(f"tail-{i}", ("key", scan_of(c)), "info")
              for i, c in enumerate(("D", "S", "1", "L", "I", "V", "E"))]
    steps += [("tail-enter1", ("key", ENTER), "info"),
              ("tail-enter2", ("key", ENTER), "info")]
    return steps


def run_talk_b1(root, binary, work, spec):
    steps = talk_steps(spec)
    game = os.path.join(work, "game")
    stage(root, game, spec)
    present = os.path.join(work, "present")
    os.makedirs(present)
    lines = ["300 key 0x01 0x1B\n", "600 key 0x26 0x4C\n",
             "900 key 0x02 0x31\n", "1200 key 0x1C 0x0D\n",
             "1800 abs 0 0\n"]
    tick = 2500
    step_ticks = []
    for _label, op, _kind in steps:
        step_ticks.append(tick)
        scan, asc = op[1]
        lines.append(f"{tick} key 0x{scan:02X} 0x{asc:02X}\n")
        tick += 400
    script_path = os.path.join(work, "script.txt")
    open(script_path, "w").write("".join(lines))
    total = tick + 1200
    plog = os.path.join(work, "present.log")
    alog = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script_path,
           "--present-dir", present, "--present-log", plog,
           "--audio-log", alog, "--ticks", str(total),
           "--pin-dos-time", "0x1234"]
    print("B1 talk:", " ".join(cmd), flush=True)
    proc = subprocess.run(cmd, capture_output=True, text=True,
                          timeout=1200, cwd=root)
    out = proc.stdout + proc.stderr
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None and int(m.group(1)) >= tick,
          f"{spec['name']} B1 completed ticks", out.strip()[-120:])
    frames = []
    ticks_of = {}
    for line in open(plog):
        parts = line.split()
        if len(parts) >= 2:
            ticks_of[int(parts[0])] = int(parts[1])
    for idx in sorted(ticks_of):
        fb = open(os.path.join(present, f"frame_{idx:05d}.idx"), "rb").read()
        pal = open(os.path.join(present, f"frame_{idx:05d}.pal"), "rb").read()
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
            if (int(p[1], 16) >> 16) >= 2500:
                sfx.append(int(p[2], 16))
    return snaps, sfx, parse_save(os.path.join(game, "SAVGAME1"))


TIMED_HDR = struct.Struct("<4sHHIB3x")
TIMED_EVT = struct.Struct("<II")
FRAME_HDR = struct.Struct("<HBBBBII")


def decode_runs(data, width, height):
    root = find_root()
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    return replay.decode_runs(data, width, height)


class B2Decoder:
    def __init__(self):
        self.fb = bytearray(W * H)
        self.pal = bytearray(768)
        self.vw = self.vh = None
        self.off = TIMED_HDR.size
        self.presents = []
        self.samples = []

    def rect_hash(self):
        if (self.vw, self.vh) != (W, H):
            return b""
        return hashlib.md5(
            b"".join(self.fb[y * W + 17:y * W + 223]
                     for y in range(32, 126))).digest()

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
    dec = B2Decoder()
    dec.sync(open(path, "rb").read())
    return dec.presents, dec.samples


def run_talk_b2(root, binary, work, spec):
    steps = talk_steps(spec)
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

            for _label, op, _kind in steps:
                scan, asc = op[1]
                key(scan, asc)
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
    return snaps, sfx, parse_save(os.path.join(game, "SAVGAME1"))


def rect_bytes(fb, x0, y0, x1, y1):
    return b"".join(fb[y * W + x0:y * W + x1] for y in range(y0, y1))


def diff_count(a, b):
    return sum(1 for x, y in zip(a, b) if x != y)


def compare_talk(spec, b1, b2):
    name = spec["name"]
    if b1 is None or b2 is None:
        check(False, f"{name} both sides ran",
              f"B1={b1 is not None} B2={b2 is not None}")
        return
    (snap1, sfx1, save1), (snap2, sfx2, save2) = b1, b2
    steps = talk_steps(spec)
    n_scenario = len(spec["steps"])
    for i, (label, _op, kind) in enumerate(steps):
        fb1, pal1 = snap1[i]
        fb2, pal2 = snap2[i]
        if len(fb1) != W * H or len(fb2) != W * H:
            check(False, f"{name} step {label} frames present",
                  f"lens {len(fb1)} {len(fb2)}")
            continue
        if kind == "info" or i >= n_scenario:
            print(f"INFO {name} step {label}", flush=True)
            continue
        if kind == "picker":
            rects = [(236, 86, 320, 166)]
        elif kind == "close":
            changed = (fb1 != snap1[i - 1][0] and fb2 != snap2[i - 1][0])
            check(changed, f"{name} step {label}",
                  "modal left on both sides")
            continue
        else:
            rects = [(17, 32, 223, 125), (236, 92, 320, 126)]
        d = sum(diff_count(rect_bytes(fb1, *r), rect_bytes(fb2, *r))
                for r in rects)
        pd = diff_count(pal1[:208 * 3], pal2[:208 * 3]) if pal1 and pal2 else 0
        check(d == 0 and pd == 0, f"{name} step {label}",
              f"rectdiff={d} pal0-207diffbytes={pd}")
    for sid in spec.get("sfx_present", ()):
        check(sid in sfx1, f"{name} B1 sfx {sid} present", f"sfx={sfx1}")
        check(sid in sfx2, f"{name} B2 sfx {sid} present", f"sfx={sfx2}")
    compare_saves(spec, save1, save2)


# -------------------------------------------------------------- scenarios

def K(code, label, kind="dialogue"):
    return (label, ("key", scan_of(code)), kind)


def LK(code):
    return ("key", scan_of(code))


def lore_spec(name, item, active3, slots, steps, expect, link_exempt=(),
              world_lore_bit=None):
    merged = {slot: dict(patch) for slot, patch in slots.items()}
    merged.setdefault(1, {})["pack"] = [(item, 1)]
    return dict(kind="lore", name=name, item=item, active=(1, 0, 0, active3),
                mapping40=True, slots=merged,
                steps=steps, expect=expect, link_exempt=link_exempt,
                world_lore_bit=world_lore_bit)


def talk_spec(name, slots, active3, steps, expect, world_speaker=None,
              sfx_present=()):
    return dict(kind="talk", name=name, pos=(145, 110, WEST),
                active=(1, 0, 0, active3), slots=slots, steps=steps,
                expect=expect, world_speaker=world_speaker,
                sfx_present=sfx_present)


def exp_active3(slot):
    return (f"active3={slot}", lambda s, v=slot: s["active"][3] == v)


def exp_ling(slot, value):
    return (f"ling{slot}={value}",
            lambda s, a=slot, v=value: s["slots"][a]["ling_cur"] == v)


LORE_SPECS = [
    lore_spec("lore-bit8-picker-mid", 644, 0, {1: {"ling": 72}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-lore", [LK("F1")], "full"),
               ("l04-close", [LK("ESC")], "explore"),
               ("l05-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 72)]),
    lore_spec("lore-bit8-saved-plain", 644, 1, {1: {"ling": 85}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-lore", [("rclick",) + CELL1], "full"),
               ("l03-close", [LK("ESC")], "explore"),
               ("l04-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 85)]),
    lore_spec("lore-bit8-picker-low", 644, 0, {1: {"ling": 0}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-lore", [LK("F1")], "full"),
               ("l04-close", [LK("ESC")], "explore"),
               ("l05-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 0)]),
    lore_spec("lore-bit2-picker-mid", 657, 0, {1: {"ling": 92}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-lore", [LK("F1")], "full"),
               ("l04-close", [LK("ESC")], "explore"),
               ("l05-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 92)]),
    lore_spec("lore-bit2-saved-low", 657, 1, {1: {"ling": 10}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-lore", [("rclick",) + CELL1], "full"),
               ("l03-close", [LK("ESC")], "explore"),
               ("l04-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 10)]),
    lore_spec("lore-bit4-picker-mid", 637, 0, {1: {"ling": 82}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-lore", [LK("F1")], "full"),
               ("l04-close", [LK("ESC")], "explore"),
               ("l05-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 82)],
              world_lore_bit=(637, 0x0004)),
    lore_spec("lore-bit4-saved-low", 637, 1, {1: {"ling": 0}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-lore", [("rclick",) + CELL1], "full"),
               ("l03-close", [LK("ESC")], "explore"),
               ("l04-packclose", [LK("P")], "explore")],
              [exp_active3(1), exp_ling(1, 0)],
              world_lore_bit=(637, 0x0004)),
    lore_spec("lore-bit8-dead-saved", 644, 1,
              {1: {"ling": 72, "status": 0x0040}, 6: {"ling": 72}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-lore", [LK("F2")], "full"),
               ("l04-close", [LK("ESC")], "explore"),
               ("l05-packclose", [LK("P")], "explore")],
              [exp_active3(6), exp_ling(6, 72)]),
    lore_spec("lore-picker-cancel", 644, 0, {1: {"ling": 72}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-cancel", [LK("ESC")], "full"),
               ("l04-packclose", [LK("P")], "explore")],
              [exp_active3(0), exp_ling(1, 72)]),
    lore_spec("lore-picker-pick-dead", 644, 0,
              {1: {"ling": 72, "status": 0x0040}, 6: {"ling": 72}},
              [("l00-explore", [], "explore"),
               ("l01-pack", [LK("P")], "full"),
               ("l02-picker", [("rclick",) + CELL1], "full"),
               ("l03-pickdead", [LK("F1")], "full"),
               ("l04-lore", [LK("F2")], "full"),
               ("l05-close", [LK("ESC")], "explore"),
               ("l06-packclose", [LK("P")], "explore")],
              [exp_active3(6), exp_ling(6, 72)],
              link_exempt=("l03-pickdead",)),
]

TALK_SPECS = [
    talk_spec("talk-sp4-saved-mid", {1: {"ling": 90}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 90)]),
    talk_spec("talk-sp4-saved-low", {1: {"ling": 0}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 0)]),
    talk_spec("talk-sp4-saved-top", {1: {"ling": 110}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 110)]),
    talk_spec("talk-sp4-picker", {1: {"ling": 90}}, 0,
              [K("SPACE", "picker-open", "picker"), K("F1", "pick"),
               K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 90)]),
    talk_spec("talk-sp4-dead-saved", {1: {"ling": 90, "status": 0x0040},
                                      6: {"ling": 90}}, 1,
              [K("SPACE", "picker-open", "picker"), K("F2", "pick"),
               K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(6), exp_ling(6, 90)],
              sfx_present=(3,)),
    talk_spec("talk-sp4-picker-cancel", {1: {"ling": 90}}, 0,
              [K("SPACE", "picker-open", "picker"),
               K("ESC", "cancel", "close")],
              [exp_active3(0), exp_ling(1, 90)]),
    talk_spec("talk-sp2-synth-mid", {1: {"ling": 72}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 72)],
              world_speaker=(64, 2)),
    talk_spec("talk-sp6-synth-mid", {1: {"ling": 82}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 82)],
              world_speaker=(64, 6)),
    talk_spec("talk-sp6-synth-low", {1: {"ling": 0}}, 1,
              [K("SPACE", "open"), K("SPACE", "advance"),
               K("ESC", "bye"), K("SPACE", "close", "close")],
              [exp_active3(1), exp_ling(1, 0)],
              world_speaker=(64, 6)),
]

ALL_SPECS = LORE_SPECS + TALK_SPECS


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 translator gate")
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
            raise SystemExit(f"translator_compare: {label} missing: {path}")
    specs = [s for s in ALL_SPECS if not args.only or s["name"] in args.only]
    if not specs:
        raise SystemExit("translator_compare: no scenarios selected")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-translator")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    print(f"B1-C: {b1_bin}\nB2:   {b2_bin}", flush=True)
    for spec in specs:
        print(f"=== scenario {spec['name']} ({spec['kind']}) ===", flush=True)
        work = os.path.join(run_dir, spec["name"])
        if spec["kind"] == "lore":
            s1, save1 = run_lore_b1(root, b1_bin, os.path.join(work, "b1"), spec)
            s2, save2 = run_lore_b2(root, b2_bin, os.path.join(work, "b2"), spec)
            compare_lore(spec, work, s1, s2, save1, save2)
        else:
            b1 = run_talk_b1(root, b1_bin, os.path.join(work, "b1"), spec)
            b2 = run_talk_b2(root, b2_bin, os.path.join(work, "b2"), spec)
            compare_talk(spec, b1, b2)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
