#!/usr/bin/env python3
"""Paired camp-rest gate: native B1-C (build/c/yt2game) vs B2 (yt2p-play).

Same doctored save (tests/data/m5-room-curgame) per scenario, same keys:
boot ESC, L/1/Return load, R = rest (B1 tbl_KeyDispatch 0x52 ->
fn_0E7B2; README.DOC '"R" rest'), then D/S/2/CAMP/Enter/Y menu-save to
slot 2 so both sides flush CURGAME/SAVGAME2 from live state (neither
side writes the party block to disk on camp alone).  The ZZZ mouse icon
is covered by the Z-key probe in 'full': B1 ignores the Z *key*
(tbl entry loc_00817) while the icon click rests.

Scenarios:
  full     Z probe (ignored), R rest, 4 pool food cells -> 8 hours,
           4 eaten, percent-100 heal.
  sick     R rest with pool stack (54 x4 in one cell), two sick-arm
           members (0x8280 drains, 0x8000 only), two normal members,
           scene 0x500 day 30/12/5 (midnight + Dec rollover in camp).
  denied   transfer bit 2 set: R -> YOU CAN NOT / REST HERE, no fade,
           no clock/food change.
  interrupt  R rest doctored to (166,38), one cell east of the WORKER
           ANT spawn at (165,38); the hourly monster turn engages and
           must produce the INTERRUPTED panel and the formal-entry
           tail on both sides (formal D-menu mask 0x5E has SAVE
           disabled on both sides, so no slot save is made; presents
           + the on-disk load snapshot are compared).

Comparison: campfire-template run (group-8 pic 8 at 277,67), fade
palette endpoints (entries 0-207; 208-255 reported), panel run fb in
the side-panel rect, formal-entry run for interrupt, SFX 1 (campfire)
and 3 (denied buzz), and SAVGAME2/CURGAME fields (scene within idle
drift tolerance, day/month/year, pool/pack food, per-member
status/HP/MP + strength restore).  Viewport pixels outside the side
panel are reported, not asserted (torch/sky animation phase is a
timing artefact the porting bar excludes).

    python3 engine/port/tests/camp_compare.py [--b1 BIN] [--b2 BIN]
        [--work DIR] [--only NAME] [--b2-only]

--b2-only runs just the B2 side against the B1-semantics expectations
below (fast driver check; not the gate).  Work defaults to a fresh
unique subdir of build/runs/port-camp; nothing is ever deleted.
"""

import argparse
import difflib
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
SCENE_TOL = 80  # idle-clock drift units between the two pacings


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
            raise SystemExit("camp_compare: repo root not found")
        cur = os.path.dirname(cur)


# --- doctored-save layout (party block offsets, engine/port/src/party.c) ---
SLOT = lambda r: 0x1F4 + (r - 1) * 0x1F4  # roster slot 1..9 base
CUR, MAX = 0x3C, 0x7C                  # stats block offsets in a slot
HP, MP, STR = 0x16, 0x18, 0x00
ASSIGNED = (1, 6, 7, 8)

SCENARIOS = {
    "full": dict(
        kind="full", zprobe=True,
        pool=[(54, 1)] * 4 + [(0, 0)] * 2,
        members={1: dict(status=0, hp=1, mp=0), 6: dict(status=0, hp=1, mp=0),
                 7: dict(hp=1, mp=0), 8: dict(hp=1, mp=0)},
        scene=0x1A4, day=4, month=11, year=546, transfer=0,
        expect=dict(hours=8, eaten=4, scene=0x384, day=4, month=11, year=546,
                    hp={1: 13, 6: 15, 7: 12, 8: 12},
                    mp={1: 0, 6: 0, 7: 12, 8: 14},
                    status={1: 0, 6: 0, 7: 0x20, 8: 0x4},
                    pool=[(0, 0)] * 6)),
    "sick": dict(
        kind="full", zprobe=False,
        pool=[(54, 4)] + [(0, 0)] * 5,
        members={
            1: dict(status=0xA280, hp=90, mp=70, maxhp=100, maxmp=80, str=5),
            6: dict(status=0x8000, hp=10, mp=7, maxhp=100, maxmp=50),
            7: dict(hp=10, mp=0, maxhp=100, maxmp=50),
            8: dict(hp=10, mp=20, maxhp=100, maxmp=50)},
        scene=0x500, day=30, month=12, year=5, transfer=0,
        # B1: pool stack 54x4 is non-stackable (fn_179C4 param word2 &1
        # clear) so one eat clears the cell; eaten=1, percent=25.
        # Sick arm drains from the *preserved* HP/MP (sub_0EAAB copy
        # skips the HP/MP words): r1 90-0x24=54, 70-0x30=22.
        # Camp date wrap (loc_0E8AE) increments year at month 13 but
        # does not reset month (unlike fn_10073): month stays 13.
        expect=dict(hours=8, eaten=1, scene=0x140, day=1, month=13, year=6,
                    hp={1: 54, 6: 10, 7: 35, 8: 35},
                    mp={1: 22, 6: 7, 7: 13, 8: 33},
                    status={1: 0x2080, 6: 0, 7: 0x20, 8: 0x4},
                    pool=[(0, 0)] * 6)),
    "denied": dict(
        kind="denied", zprobe=False,
        pool=[(54, 4)] + [(0, 0)] * 5,
        members={1: dict(status=0, hp=1, mp=0), 6: dict(status=0, hp=1, mp=0),
                 7: dict(hp=1, mp=0), 8: dict(hp=1, mp=0)},
        scene=0x1A4, day=4, month=11, year=546, transfer=2,
        expect=dict(hours=0, eaten=0, scene=0x1A4, day=4, month=11, year=546,
                    hp={1: 1, 6: 1, 7: 1, 8: 1},
                    mp={1: 0, 6: 0, 7: 0, 8: 0},
                    status={1: 0, 6: 0, 7: 0x20, 8: 0x4},
                    pool=[(54, 4)] + [(0, 0)] * 5)),
    "interrupt": dict(
        kind="interrupt", zprobe=False,
        # One cell east of the WORKER ANT spawn at (165,38): the hourly
        # monster turn engages on the first turn (probe-verified).
        x=166, y=38,
        pool=[(54, 1)] * 4 + [(0, 0)] * 2,
        members={1: dict(status=0, hp=1, mp=0), 6: dict(status=0, hp=1, mp=0),
                 7: dict(hp=1, mp=0), 8: dict(hp=1, mp=0)},
        scene=0x1A4, day=4, month=11, year=546, transfer=0,
        expect=None),  # engage hour is probed from the presents
}


def stage(root, game, scen):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(root, "tests/data/m5-room-curgame"), "rb").read())
    put = lambda off, v: struct.pack_into("<H", data, off, v)
    for i, slot in enumerate(ASSIGNED):
        put(0x1EC + i * 2, slot)
    put(0x1A, u16(data, 0x1A) | scen["transfer"])
    put(0x96, u16(data, 0x96))
    if "x" in scen:
        put(0x98, scen["x"])
    if "y" in scen:
        put(0x9A, scen["y"])
    put(0x9C, scen["day"]); put(0x9E, scen["month"]); put(0xA0, scen["year"])
    put(0xA2, scen["scene"])
    for i in range(6):
        put(0x11A + i * 4, scen["pool"][i][0]); put(0x11A + i * 4 + 2, scen["pool"][i][1])
    for r in ASSIGNED:
        base = SLOT(r)
        m = scen["members"][r]
        # clear pack so the pool is the only food source
        for i in range(8):
            put(base + 0x11A + i * 4, 0); put(base + 0x11A + i * 4 + 2, 0)
        if "status" in m:
            put(base + 0x1C, m["status"])
        put(base + CUR + HP, m["hp"]); put(base + CUR + MP, m["mp"])
        if "maxhp" in m:
            put(base + MAX + HP, m["maxhp"])
        if "maxmp" in m:
            put(base + MAX + MP, m["maxmp"])
        if "str" in m:
            put(base + CUR + STR, m["str"])
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    return bytes(data)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def save_fields(path):
    data = open(path, "rb").read()
    out = dict(scene=u16(data, 0xA2), day=u16(data, 0x9C), month=u16(data, 0x9E),
               year=u16(data, 0xA0),
               pool=[(u16(data, 0x11A + i * 4), u16(data, 0x11A + i * 4 + 2))
                     for i in range(6)],
               members={})
    for r in ASSIGNED:
        b = SLOT(r)
        out["members"][r] = dict(
            status=u16(data, b + 0x1C), hp=u16(data, b + CUR + HP),
            mp=u16(data, b + CUR + MP), maxhp=u16(data, b + MAX + HP),
            maxmp=u16(data, b + MAX + MP), str=u16(data, b + CUR + STR),
            pack=[(u16(data, b + 0x11A + i * 4), u16(data, b + 0x11A + i * 4 + 2))
                  for i in range(8)])
    return out


# --- B1 side -------------------------------------------------------------
KEYS_BASE = [(300, "0x01", "0x1B"), (600, "0x26", "0x4C"),
             (900, "0x02", "0x31"), (1200, "0x1C", "0x0D")]
KEY_R = (2600, "0x13", "0x52")
KEY_Z = (2000, "0x2C", "0x5A")
MENU_SAVE = [(3600, "0x20", "0x44"), (3900, "0x1F", "0x53"),
             (4200, "0x03", "0x32"), (4500, "0x2E", "0x43"),
             (4800, "0x1E", "0x41"), (5100, "0x32", "0x4D"),
             (5400, "0x19", "0x50"), (5700, "0x1C", "0x0D"),
             (6000, "0x15", "0x59")]
MENU_FORMAL = [(3600, "0x20", "0x44"), (3900, "0x1F", "0x53"),
               (4200, "0x01", "0x1B")]


def run_b1(root, binary, work, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen)
    present = os.path.join(work, "present")
    os.makedirs(present)
    keys = list(KEYS_BASE)
    if scen["zprobe"]:
        keys.append(KEY_Z)
    keys.append(KEY_R)
    keys += MENU_FORMAL if scen["kind"] == "interrupt" else MENU_SAVE
    script = os.path.join(work, "script.txt")
    open(script, "w").write("".join(f"{t} key {s} {a}\n" for t, s, a in keys))
    audio = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", audio, "--ticks", "7500",
           "--pin-dos-time", "3600"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=300, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "B1-C run", f"{scen['kind']} timeout")
        return [], [], [], []
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None, "B1-C run summary", out.strip()[-120:])
    presents = []
    for name in sorted(os.listdir(present)):
        if name.endswith(".idx"):
            stem = name[:-4]
            presents.append((open(os.path.join(present, name), "rb").read(),
                             open(os.path.join(present, stem + ".pal"), "rb").read()))
    ticks = []
    logp = os.path.join(work, "present.log")
    if os.path.exists(logp):
        for line in open(logp, errors="replace"):
            parts = line.split()
            if len(parts) >= 2:
                ticks.append(int(parts[1]))
    samples = []
    if os.path.exists(audio):
        samples = [int(p[2], 16) for p in
                   (l.split() for l in open(audio, errors="replace"))
                   if len(p) == 4 and p[0] == "P"]
    return presents, ticks, samples, game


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
                            stdout=log, stderr=subprocess.STDOUT, env=env, cwd=root)
    seq = [0]
    stream = None
    r_offset = [None]

    def emit(family, payload):
        hdr = struct.pack("<HBBBBII", 0x5954, 0, family, 0, 0, seq[0], len(payload))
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

    def wait(marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text():
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def wait_count(marker, want, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if text().count(marker) >= want:
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def out_size():
        p = os.path.join(game, "OUTPUT.BIN")
        return os.path.getsize(p) if os.path.exists(p) else 0

    def wait_camp_done(timeout=40):
        """Camp runs synchronously inside the R key handler; poll the
        decoded OUTPUT until the campfire run (template match past
        r_offset) is followed by a panel run faded up to lit."""
        template = campfire_template(root)
        end = time.time() + timeout
        while time.time() < end:
            if proc.poll() is not None:
                return False
            try:
                presents, _s = decode_b2(root, os.path.join(game, "OUTPUT.BIN"))
            except Exception:
                presents = []
            runs = runs_of(presents)
            for i, r in enumerate(runs):
                if has_campfire(r["fb"], template) and \
                        r["markers"][0] > (r_offset[0] or 0):
                    for j in range(i + 1, min(i + 5, len(runs))):
                        if len(runs[j]["pals"]) >= 8 and \
                                sum(runs[j]["pals"][-1]) > 10000:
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
        if ok and scen["zprobe"]:
            key(0x2C, 0x5A)  # Z: B1 ignores the key
            time.sleep(1.5)
        if ok:
            r_offset[0] = out_size()
            key(0x13, 0x52)  # R: rest
            if scen["kind"] == "denied":
                time.sleep(2.5)  # repaint is synchronous; margin only
                ok = out_size() > r_offset[0] + 500
            else:
                ok = check(wait_camp_done(), "B2 camp settles",
                           f"kind={scen['kind']}")
        if ok and scen["kind"] == "interrupt":
            menu0 = text().count("play: ingamemenu start")
            key(0x20, 0x44)  # D: formal menu (mask 0x5E, no SAVE)
            if wait_count("play: ingamemenu start", menu0 + 1, 20):
                key(0x1F, 0x53)  # S: disabled buzz
                time.sleep(1)
                key(0x01, 0x1B)  # ESC: continue
                wait_count("play: ingamemenu done continue",
                           text().count("play: ingamemenu done continue") + 1, 15)
            else:
                check(False, "B2 formal menu opens", "D timeout")
        elif ok:
            if wait("play: ingamemenu start", 1):
                pass  # already counted below via count target
            menu0 = text().count("play: ingamemenu start")
            done0 = text().count("play: ingamemenu done continue")
            key(0x20, 0x44)  # D: explore menu
            if wait_count("play: ingamemenu start", menu0 + 1, 20):
                key(0x1F, 0x53); time.sleep(1)          # S save list
                key(0x03, 0x32); time.sleep(1)          # slot 2 -> editor
                for scan, asc in ((0x2E, 0x43), (0x1E, 0x41),
                                  (0x32, 0x4D), (0x19, 0x50)):
                    key(scan, asc); time.sleep(0.8)     # CAMP
                key(0x1C, 0x0D); time.sleep(1)          # Enter accepts
                key(0x15, 0x59)                          # Y confirms save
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
    if not ok:
        return [], [], [], game, r_offset[0]
    presents, samples = decode_b2(root, os.path.join(game, "OUTPUT.BIN"))
    return presents, samples, text().splitlines(), game, r_offset[0]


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
        magic, _v, family, _f, codec, _s, length = hdr.unpack_from(data, body0)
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
                    fb[(y + r) * vw + x:(y + r) * vw + x + w] = rows[r * w:(r + 1) * w]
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
                    fb[dy * vw:] = fb[:(vh - dy) * vw]; fb[:dy * vw] = bytes(dy * vw)
                elif dy < 0:
                    fb[:(vh + dy) * vw] = fb[-dy * vw:]; fb[(vh + dy) * vw:] = bytes(-dy * vw)
        off = end
    return presents, samples


# --- checkpoint extraction -------------------------------------------------
def campfire_template(root):
    """Group-8 pic 8 pixels (215x? no: 16x16 group) from PICTURES.VGA."""
    shapes = [(318, 198, 23), (210, 105, 101), (140, 155, 215),
              (190, 110, 162), (224, 74, 18), (224, 62, 12),
              (56, 136, 55), (32, 32, 270), (16, 16, 510), (8, 8, 576)]
    off = sum(w * h * c for w, h, c in shapes[:8]) + 8 * 16 * 16
    data = open(os.path.join(root, "_ref/orig-bin/YT2/PICTURES.VGA"), "rb").read()
    pic = data[off:off + 256]
    return [(dx, dy, pic[dy * 16 + dx]) for dy in range(16) for dx in range(16)
            if pic[dy * 16 + dx] != 0xFF]


def has_campfire(fb, template):
    return all(fb[(67 + dy) * W + 277 + dx] == v for dx, dy, v in template)


def runs_of(presents):
    """presents: [(fb, pal, marker)] -> fb runs with pal lists + first marker."""
    runs = []
    for fb, pal, marker in presents:
        h = hashlib.md5(fb).digest()
        if runs and runs[-1]["hash"] == h:
            runs[-1]["pals"].append(pal)
            runs[-1]["markers"].append(marker)
        else:
            runs.append({"hash": h, "fb": fb, "pals": [pal], "markers": [marker]})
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
    return sum(1 for a, b in zip(p1[n:n + count * 3], p2[n:n + count * 3]) if a != b)


def find_camp_runs(runs, template, marker0):
    """Return (campfire_idx, panel_idx, fadeup_idx).

    Panel candidates are runs after the campfire run whose text rect
    gained the panel glyphs.  The panel run is the first candidate,
    shifted to a later candidate only when it differs solely in the
    digit cells (the digit-overpaint present).  B1 may emit a short
    explore-repaint run at black first (blank text rect: not a
    candidate); B2's interrupt fade-up run can be formal-coalesced by
    the folder presenter, leaving the 1-present repaint run as the
    true panel frame.  fadeup_idx is the first dark-to-lit run (the
    fade-in), whatever frame it carries."""
    for i, r in enumerate(runs):
        if has_campfire(r["fb"], template) and r["markers"][0] is not None \
                and (marker0 is None or r["markers"][0] > marker0):
            cands = [j for j in range(i + 1, min(i + 6, len(runs)))
                     if rect_diff(runs[j]["fb"], r["fb"], 240, 96, 312, 156) > 50]
            fadeup = next((j for j in range(i + 1, min(i + 6, len(runs)))
                           if len(runs[j]["pals"]) >= 2 and
                           sum(runs[j]["pals"][0]) < 2000 and
                           sum(runs[j]["pals"][-1]) > 10000), None)
            if not cands:
                return i, None, fadeup
            # Prefer the fade-up run itself (digit/recolor overpaint
            # rides on it); otherwise the first candidate (the black
            # repaint present, when the fade-up frame coalesced into
            # the following formal frame on the B2 side).
            panel = cands[0]
            if fadeup is not None and fadeup in cands:
                panel = fadeup
            return i, panel, fadeup
    return None, None, None


def side_rects(fb):
    return fb[87 * W:163 * W]  # compass + side panel rows (x cropped below)


def side_diff(fb1, fb2):
    return rect_diff(fb1, fb2, 240, 87, 320, 163)


TEXT_RECT = (240, 96, 312, 156)      # fn_06F86 text panel (72x60 at 240,96)
COMPASS_RECT = (241, 87, 313, 93)    # fn_06F86 compass strip (72x6 at 241,87)
CAMPFIRE_RECT = (277, 67, 293, 83)   # group-8 pic 8 at (277,67)


def find_formal(runs, panel_idx):
    """First run after the panel whose text rect is replaced (formal
    monster tags), advanced past presenter-coalesced transition
    frames until the text rect stabilises.  B1's pre-formal poll can
    emit dozens of same-text runs, so the scan is unbounded."""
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


def compare_scenario(name, scen, b1, b1_ticks, b1_samples, b1_game,
                     b2, b2_samples, b2_log, b2_game, b2_r_offset, template,
                     b2_only=False):
    exp = scen["expect"]
    r1 = runs_of([(fb, pal, b1_ticks[i] if i < len(b1_ticks) else None)
                  for i, (fb, pal) in enumerate(b1)]) if b1 and not b2_only else []
    r2 = runs_of(b2) if b2 else []
    if scen["kind"] == "denied":
        # panel run: first run starting at/after the R marker whose side
        # rect differs from the previous run; no campfire, no fade-to-black.
        def denied_idx(runs, marker, is_b1):
            for i in range(1, len(runs)):
                m = runs[i]["markers"][0]
                if m is None or (is_b1 and m < 2600) or \
                        (not is_b1 and marker is not None and m <= marker):
                    continue
                if side_diff(runs[i]["fb"], runs[i - 1]["fb"]) > 0:
                    return i
            return None
        c1 = denied_idx(r1, None, True) if r1 else None
        c2 = denied_idx(r2, b2_r_offset, False) if r2 else None
        check(c2 is not None and (b2_only or c1 is not None),
              f"{name}: denied panel run found", f"B1={c1} B2={c2}")
        if c1 is not None and c2 is not None:
            d = side_diff(r1[c1]["fb"], r2[c2]["fb"])
            check(d == 0, f"{name}: denied panel side rect identical",
                  f"diff={d}px")
            check(not any(has_campfire(r["fb"], template) for r in r2),
                  f"{name}: B2 no campfire on denied", "")
            fade_b2 = any(len(r["pals"]) >= 10 and
                          all(v == 0 for v in r["pals"][-1]) and
                          sum(r["pals"][0]) > 10000
                          for r in r2[max(0, c2 - 2):c2])
            check(not fade_b2, f"{name}: B2 no fade-to-black on denied", "")
        check(3 in b2_samples or any("sfx 3" in ln for ln in b2_log),
              f"{name}: B2 denied buzz sfx 3", f"samples={b2_samples[:12]}")
        if not b2_only:
            check(3 in b1_samples, f"{name}: B1 denied buzz sfx 3",
                  f"samples={b1_samples[:12]}")
    else:
        c1, p1, _f1up = (find_camp_runs(r1, template, 1500) if r1
                         else (None, None, None))
        c2, p2, f2up = find_camp_runs(r2, template, b2_r_offset)
        check(c1 is not None and c2 is not None or b2_only,
              f"{name}: campfire run found", f"B1={c1} B2={c2}")
        check(p2 is not None and (b2_only or p1 is not None),
              f"{name}: panel fade-up run found", f"B1={p1} B2={p2}")
        if c2 is not None and p2 is not None and p2 < len(r2):
            camp2, panel2 = r2[c2], r2[p2]
            sums2 = [sum(p) for p in camp2["pals"]]
            # B2 anim-segment rotation during the fade can bump the
            # palsum slightly; assert the descent shape, not strict
            # monotonicity (B1's DAC buffer descent is strict).
            check(len(camp2["pals"]) >= 8 and sums2[0] > 10000 and sums2[-1] == 0 and
                  sums2[len(sums2) // 2] < sums2[0] // 2,
                  f"{name}: B2 fade-down to black",
                  f"pals={len(camp2['pals'])} sums={sums2[:4]}..{sums2[-2:]}")
            fade2 = r2[f2up] if f2up is not None else panel2
            check(sum(fade2["pals"][-1]) > 10000,
                  f"{name}: B2 fade-up ends lit", f"pals={len(fade2['pals'])}")
            if scen["kind"] == "interrupt":
                check(find_formal(r2, p2) is not None,
                      f"{name}: B2 formal-entry tail run", f"after panel idx={p2}")
        if r1 and c1 is not None and c2 is not None:
            camp1, camp2 = r1[c1], r2[c2]
            # Viewport index diffs are anim-segment rotation phase (a
            # timing artefact); the campfire blit and the fn_06F86
            # cleared rects are the camp-owned pixels.
            check(rect_diff(camp1["fb"], camp2["fb"], *CAMPFIRE_RECT) == 0,
                  f"{name}: campfire rect identical", "")
            check(rect_diff(camp1["fb"], camp2["fb"], *TEXT_RECT) == 0,
                  f"{name}: campfire text rect cleared identical",
                  f"diff={rect_diff(camp1['fb'], camp2['fb'], *TEXT_RECT)}px")
            check(rect_diff(camp1["fb"], camp2["fb"], *COMPASS_RECT) == 0,
                  f"{name}: campfire compass strip cleared identical",
                  f"diff={rect_diff(camp1['fb'], camp2['fb'], *COMPASS_RECT)}px")
            vp = rect_diff(camp1["fb"], camp2["fb"], 0, 0, 240, 167)
            print(f"  {name}: campfire viewport diff (reported)={vp}px", flush=True)
            # Fade step counts differ (B1 presents every DAC pass; the
            # B2 folder presenter coalesces within a tick), so assert
            # the shared shape: monotonic palsum descent to black on
            # both sides (porting bar: no per-frame equivalence).
            sums1 = [sum(p) for p in camp1["pals"]]
            sums2 = [sum(p) for p in camp2["pals"]]
            check(len(sums1) >= 8 and sums1[-1] == 0 and
                  all(sums1[i] >= sums1[i + 1] for i in range(len(sums1) - 1)),
                  f"{name}: B1 fade-down monotonic to black",
                  f"pals={len(sums1)}")
            check(all(v == 0 for v in camp1["pals"][-1]) and
                  all(v == 0 for v in camp2["pals"][-1]),
                  f"{name}: fade-down ends black both sides", "")
            if p1 is not None and p1 < len(r1) and p2 is not None and p2 < len(r2):
                panel1, panel2 = r1[p1], r2[p2]
                if scen["kind"] == "interrupt":
                    # Engage hour may differ by one hesitation roll
                    # (RNG streams are pacing-seeded): the digit glyph
                    # cell (x240-245) is tolerated, the rest of the
                    # panel text must match.
                    d = rect_diff(panel1["fb"], panel2["fb"], 246, 96, 312, 156)
                    total = rect_diff(panel1["fb"], panel2["fb"], *TEXT_RECT)
                    check(d == 0 and total <= 48,
                          f"{name}: interrupt panel text identical (digit tol)",
                          f"diff_ex_digit={d}px total={total}px")
                else:
                    d = rect_diff(panel1["fb"], panel2["fb"], *TEXT_RECT)
                    check(d == 0, f"{name}: panel text rect identical (food/hours)",
                          f"diff={d}px")
                # Compass icons at the panel are repainted explore
                # chrome (panel_paint scope, not camp): reported only.
                d = rect_diff(panel1["fb"], panel2["fb"], *COMPASS_RECT)
                print(f"  {name}: panel compass diff (reported)={d}px", flush=True)
                vp = rect_diff(panel1["fb"], panel2["fb"], 0, 0, 240, 167)
                print(f"  {name}: panel viewport diff (reported)={vp}px", flush=True)
                d207 = pal_diff(panel1["pals"][-1], panel2["pals"][-1], 0, 208)
                check(d207 == 0, f"{name}: fade-up final palette entries 0-207",
                      f"diffbytes={d207} (208-255: "
                      f"{pal_diff(panel1['pals'][-1], panel2['pals'][-1], 208, 48)})")
                if scen["kind"] == "interrupt":
                    j1, j2 = find_formal(r1, p1), find_formal(r2, p2)
                    check(j1 is not None and j2 is not None,
                          f"{name}: B1+B2 formal-entry tail runs",
                          f"B1={j1} B2={j2}")
                    if j1 is not None and j2 is not None:
                        d = rect_diff(r1[j1]["fb"], r2[j2]["fb"], *TEXT_RECT)
                        check(d == 0, f"{name}: formal text rect identical",
                              f"diff={d}px")
        if not b2_only:
            check(1 in b1_samples, f"{name}: B1 campfire sfx 1",
                  f"samples={b1_samples[:16]}")
        check(1 in b2_samples or any("sfx 1" in ln for ln in (b2_log or [])),
              f"{name}: B2 campfire sfx 1", f"samples={b2_samples[:16]}")

    # --- resulting save bytes ---
    b2_save = os.path.join(b2_game, "SAVGAME2") if b2_game else None
    if scen["kind"] == "interrupt":
        # No slot save exists in formal (mask 0x5E SAVE off, both sides);
        # compare the on-disk load snapshot fields that must not change.
        for label, game in (("B1", b1_game), ("B2", b2_game)):
            if game and os.path.exists(os.path.join(game, "CURGAME")):
                f = save_fields(os.path.join(game, "CURGAME"))
                check(f["pool"][:4] == [(54, 1)] * 4 and
                      all(f["members"][r]["hp"] == 1 for r in ASSIGNED),
                      f"{name}: {label} on-disk snapshot food/HP untouched",
                      f"pool={f['pool'][:2]} day={f['day']}")
        return
    if not b2_save or not os.path.exists(b2_save):
        check(False, f"{name}: B2 SAVGAME2 written", str(b2_save))
        return
    f2 = save_fields(b2_save)
    targets = [("B2", f2)]
    if not b2_only:
        b1_save = os.path.join(b1_game, "SAVGAME2")
        if not os.path.exists(b1_save):
            check(False, f"{name}: B1 SAVGAME2 written", b1_save)
            return
        f1 = save_fields(b1_save)
        targets.insert(0, ("B1", f1))
        check(abs(f1["scene"] - f2["scene"]) <= SCENE_TOL,
              f"{name}: save scene B1==B2 within drift",
              f"B1={f1['scene']} B2={f2['scene']}")
        for fld in ("day", "month", "year"):
            check(f1[fld] == f2[fld], f"{name}: save {fld} B1==B2",
                  f"B1={f1[fld]} B2={f2[fld]}")
        check(f1["pool"] == f2["pool"], f"{name}: save pool food B1==B2",
              f"B1={f1['pool']} B2={f2['pool']}")
        for r in ASSIGNED:
            for fld in ("status", "hp", "mp"):
                check(f1["members"][r][fld] == f2["members"][r][fld],
                      f"{name}: save r{r} {fld} B1==B2",
                      f"B1={f1['members'][r][fld]} B2={f2['members'][r][fld]}")
    if exp:
        for label, f in targets:
            check(f["day"] == exp["day"] and f["month"] == exp["month"] and
                  f["year"] == exp["year"],
                  f"{name}: {label} date rollover",
                  f"{f['day']}/{f['month']}/{f['year']} exp "
                  f"{exp['day']}/{exp['month']}/{exp['year']}")
            check(abs(f["scene"] - exp["scene"]) <= SCENE_TOL,
                  f"{name}: {label} scene advance {exp['hours']}h",
                  f"scene={f['scene']} exp~{exp['scene']}")
            check(f["pool"] == exp["pool"], f"{name}: {label} pool food",
                  f"{f['pool']}")
            for r in ASSIGNED:
                m = f["members"][r]
                check(m["hp"] == exp["hp"][r] and m["mp"] == exp["mp"][r] and
                      m["status"] == exp["status"][r],
                      f"{name}: {label} r{r} hp/mp/status",
                      f"hp={m['hp']}(exp {exp['hp'][r]}) mp={m['mp']}(exp {exp['mp'][r]}) "
                      f"status={m['status']:#x}(exp {exp['status'][r]:#x})")
            if name == "sick":
                check(f["members"][1]["str"] == 100 or f["members"][1]["str"] > 5,
                      f"{name}: {label} r1 strength restored from max",
                      f"str={f['members'][1]['str']}")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 camp-rest gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-camp)")
    ap.add_argument("--only", help="one scenario: full|sick|denied|interrupt")
    ap.add_argument("--b2-only", action="store_true",
                    help="B2 side only, against B1-semantics expectations")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if label == "B1-C" and args.b2_only:
            continue
        if not os.path.exists(path):
            raise SystemExit(f"camp_compare: {label} binary missing: {path}")
    names = [args.only] if args.only else list(SCENARIOS)
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-camp")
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
        b2, b2_samples, b2_log, b2_game, r_off = run_b2(
            root, b2_bin, os.path.join(run_dir, name, "b2"), scen)
        compare_scenario(name, scen, b1, b1_ticks, b1_samples, b1_game,
                         b2, b2_samples, b2_log, b2_game, r_off, template,
                         b2_only=args.b2_only)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
