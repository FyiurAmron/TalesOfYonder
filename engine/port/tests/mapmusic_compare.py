#!/usr/bin/env python3
"""Paired map-change music gate: native B1-C (build/c/yt2game) vs B2
(yt2p-play folder link), same doctored saves, sound on both sides.

B1 side: --link --input-script (ESC/L/1/Return load, then the scenario
op), --audio-log OPL writes, --pin-dos-time 3600.  B2 side: vanilla
boot over the folder link (roster assign, E pre-game menu, L/1/Return
load, same op), AUDIO opl_batch_timed tuples decoded from OUTPUT.BIN.

Scenarios (music words are party header +0x52 v_94A1 / +0x54 v_94A3;
sector ids come from the WORLD sector table at 0x71048, read here):
  embark          load at (166,36) (sector 24 -> track 11), words
                  6/17, scene 0x1A4: post-load sequence must be the
                  sector track, then the v_94A1 service track repeated.
  transfer-stop   load at (246,113) (sector 86 -> track 16) with words
                  6/16, SPACE transfer id45 to (307,113) (sector 87 ->
                  track 16, words 0/0) while track 16 plays: the
                  fn_10BF6 head stop fires (live id 16 == v_94A3), the
                  destination sector track restarts, and with both
                  destination words 0 the service stays silent after.
  transfer-nostop same transfer with words 6/0: live id 16 matches
                  neither word, so no stop (the sector track completes
                  uninterrupted; the destination sector play is busy-
                  lost and the 0 words keep the service silent).
  camp            load at (166,36) words 6/17, R rest: camp changes no
                  music words and does not relocate, so the sector
                  track must complete uninterrupted across the camp.

Comparison is by track segment (log start-of-play patch load to the
90h..95h=FFh silence burst), aligned in order after the load/op
boundary: the silence burst block is stripped and the remaining
(reg, value) core must be byte-identical for complete segments, or a
prefix of the other side for op-truncated / still-playing segments.
Pacing (when a key lands inside a playing track) is not compared.
Pre-load segments (B1 boot/title, B2 intro/title) are skipped by the
boundary+alignment, not asserted: their service picks legitimately
differ in pacing history.  Sector crossing on foot and the ride
modal are not covered (window-reload sector recheck is shared code
with embark/transfer relocate; see docstring of the fix in room.c).

    python3 engine/port/tests/mapmusic_compare.py [--only NAME]...
        [--b1 BIN] [--b2 BIN] [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-mapmusic;
nothing is ever deleted.  B1 defaults to build/c/yt2game in this tree
(symlink the main tree's build/c when in a scratch worktree).
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time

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
            raise SystemExit("mapmusic_compare: repo root not found")
        cur = os.path.dirname(cur)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def sector_track(world, x, y):
    idx = (y // 24) * 20 + (x // 40)
    return u16(world, 0x71048 + idx * 2), idx


# Save offsets (engine/port/src/party.c).
O_X, O_Y, O_FACING, O_SCENE = 0x98, 0x9A, 0x96, 0xA2
O_MUSIC, O_HDR54, O_SOUND, O_TF = 0x52, 0x54, 0x86, 0x1A
O_POOL, O_ASSIGNED = 0x11A, 0x1EC
SLOT_BASE, SLOT_SIZE = 0x1F4, 0x1F4
CUR, MAX = 0x3C, 0x7C
HP, MP = 0x16, 0x18

SCENARIOS = {
    "embark": dict(
        kind="idle", ticks=6500,
        mods=dict(x=166, y=36, facing=0x2000, scene=0x1A4,
                  music=6, hdr54=17, sound=0x8003),
        expect=[11, 6, 6], expect_modes=["exact", "exact", "any"]),
    "transfer-stop": dict(
        kind="transfer", ticks=5000,
        mods=dict(x=246, y=113, facing=0x4000, scene=0x1A4,
                  music=6, hdr54=16, sound=0x8003, tf=0x2007),
        expect=[16, 16],
        expect_modes=["prefix", "exact"]),
    "transfer-nostop": dict(
        kind="transfer", ticks=5000,
        mods=dict(x=246, y=113, facing=0x4000, scene=0x1A4,
                  music=6, hdr54=0, sound=0x8003, tf=0x2007),
        expect=[16],
        expect_modes=["exact"]),
    "camp": dict(
        kind="camp", ticks=5000,
        mods=dict(x=166, y=36, facing=0x2000, scene=0x1A4,
                  music=6, hdr54=17, sound=0x8003,
                  pool=[(54, 1)] * 4 + [(0, 0)] * 2,
                  members_hp=1),
        expect=[11, 6, 6], expect_modes=["exact", "exact", "any"]),
}


def stage(root, game, scen):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    world = open(os.path.join(ref, "WORLD.DAT"), "rb").read()
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(
        root, "tests/data/m5-room-curgame"), "rb").read())
    put = lambda off, v: struct.pack_into("<H", data, off, v)
    mods = scen["mods"]
    put(O_FACING, mods["facing"])
    put(O_X, mods["x"]); put(O_Y, mods["y"])
    put(O_SCENE, mods["scene"])
    put(O_MUSIC, mods["music"]); put(O_HDR54, mods["hdr54"])
    put(O_SOUND, mods["sound"])
    if "tf" in mods:
        put(O_TF, mods["tf"])
    for i, slot in enumerate((1, 6, 7, 8)):
        put(O_ASSIGNED + i * 2, slot)
    if "pool" in mods:
        for i, (iid, cnt) in enumerate(mods["pool"]):
            put(O_POOL + i * 4, iid); put(O_POOL + i * 4 + 2, cnt)
    if "members_hp" in mods:
        for r in (1, 6, 7, 8):
            base = SLOT_BASE + (r - 1) * SLOT_SIZE
            put(base + CUR + HP, mods["members_hp"])
            put(base + CUR + MP, 0)
            for i in range(8):  # pool is the only food source
                put(base + O_POOL + i * 4, 0)
                put(base + O_POOL + i * 4 + 2, 0)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    st, idx = sector_track(world, mods["x"], mods["y"])
    check(u16(data, O_MUSIC) == mods["music"] and
          u16(data, O_HDR54) == mods["hdr54"] and
          u16(data, O_SOUND) == mods["sound"],
          f"stage readback {os.path.basename(os.path.dirname(game))}",
          f"pos=({mods['x']},{mods['y']}) sector{idx}->track{st} "
          f"music={mods['music']} hdr54={mods['hdr54']}")
    return world


# --- segment handling -------------------------------------------------------
def is_burst(writes, i):
    """(90,FF)..(95,FF) consecutive at i."""
    return (i + 6 <= len(writes) and
            all(writes[i + k][1] == 0x90 + k and writes[i + k][2] == 0xFF
                for k in range(6)))


def segments(writes):
    """Split (pit,reg,val[,off]) writes into play segments.

    A segment runs from after the previous silence burst to its own
    burst inclusive; the trailing partial segment (still playing) has
    burst=False.  core = (reg,val) writes before the burst block."""
    segs, start = [], 0
    for i in range(len(writes) - 5):
        prev_tail = (i > start and writes[i - 1][1] == 0x95 and
                     writes[i - 1][2] == 0xFF)
        if is_burst(writes, i) and not prev_tail:
            seg = writes[start:i + 6]
            segs.append(dict(writes=seg, burst=True,
                             core=[(r, v) for _p, r, v, *_ in seg[:-6]],
                             end_off=seg[-1][3] if len(seg[-1]) > 3 else None))
            start = i + 6
    if start < len(writes):
        seg = writes[start:]
        segs.append(dict(writes=seg, burst=False,
                         core=[(r, v) for _p, r, v, *_ in seg],
                         end_off=seg[-1][3] if len(seg[-1]) > 3 else None))
    for s in segs:
        s["keyons"] = sum(1 for r, v in s["core"]
                          if 0xB0 <= r <= 0xB8 and v & 0x20)
    return segs


def common_prefix(a, b):
    n = min(len(a), len(b))
    k = next((i for i in range(n) if a[i] != b[i]), n)
    return k


def strip_silence(core):
    """Drop a trailing stop-silence block from a segment core.  The
    driver's silence writes per voice, descending: (8x,13h) plus
    (Ax,Bx) freq writes for voices still sounding, then BDh.  An op
    stop lands at a pacing-dependent musical position, so the
    silence suffix sits at different core offsets per side; the
    note stream before it is the comparable part.  Consume groups
    backward from the end (voices 0,1,2,... in reverse order)."""
    i = len(core)
    if i and core[i - 1][0] == 0xBD:
        i -= 1
    expect = 0
    while i > 0:
        if (i >= 3 and core[i - 3][1] == 0x13 and
                0x80 <= core[i - 3][0] <= 0x88 and
                core[i - 3][0] - 0x80 == expect and
                core[i - 2][0] == core[i - 3][0] + 0x20 and
                core[i - 1][0] == core[i - 3][0] + 0x30):
            i -= 3
            expect += 1
            continue
        if (core[i - 1][1] == 0x13 and 0x80 <= core[i - 1][0] <= 0x88 and
                core[i - 1][0] - 0x80 == expect):
            i -= 1
            expect += 1
            continue
        break
    return core[:i] if expect >= 2 else core


def cores_match(s1, s2):
    """Alignment match: identical cores, or one a long prefix of the
    other (op-truncated / still-playing segment)."""
    a, b = s1["core"], s2["core"]
    if a == b:
        return True
    a, b = strip_silence(a), strip_silence(b)
    if a == b:
        return True
    k = common_prefix(a, b)
    return k == min(len(a), len(b)) and k >= 100


# --- B1 side ------------------------------------------------------------------
LOAD_KEYS = [(300, "0x01", "0x1B"), (600, "0x26", "0x4C"),
             (900, "0x02", "0x31"), (1200, "0x1C", "0x0D")]
OP_KEYS = {"transfer": [(1500, "0x39", "0x20")],
           "camp": [(1600, "0x13", "0x52")], "idle": []}


def run_b1(root, binary, work, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen)
    keys = LOAD_KEYS + OP_KEYS[scen["kind"]]
    script = os.path.join(work, "script.txt")
    open(script, "w").write(
        "".join(f"{t} key {s} {a}\n" for t, s, a in keys))
    audio = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--audio-log", audio, "--ticks", str(scen["ticks"]),
           "--pin-dos-time", "3600"]
    print("B1:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=900, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, "B1 run expires", "timeout")
        return []
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    check(m is not None, "B1 run summary", out.strip()[-120:])
    writes = []
    for line in open(audio, errors="replace"):
        f = line.split()
        if len(f) == 4 and f[0] == "W":
            writes.append((int(f[1], 16), int(f[2], 16), int(f[3], 16)))
    return writes


# --- B2 side ------------------------------------------------------------------
def parse_b2_audio(path):
    """(pit, reg, val, end_offset) for every AUDIO OPL write."""
    data = open(path, "rb").read()
    hdr = struct.Struct("<HBBBBII")
    out, off = [], 0
    timed = data[:4] == b"YT2B"
    if timed:
        off = struct.calcsize("<4sHHIB3x")
    while off + 8 <= len(data):
        if timed:
            _stamp, size = struct.unpack_from("<II", data, off)
            frame = off + 8
        else:
            size = hdr.size + struct.unpack_from("<I", data, off + 12)[0]
            frame = off
        if size < hdr.size or frame + size > len(data):
            break
        _magic, _v, fam, _f, _codec, _s, length = hdr.unpack_from(data, frame)
        body = data[frame + hdr.size:frame + hdr.size + length]
        end = frame + size
        kind = body[0] if body else None
        if fam == 2 and kind == 3:  # opl_batch_timed
            for i in range(body[3]):
                pit, reg, val = struct.unpack_from("<IBB", body, 4 + i * 6)
                out.append((pit, reg, val, end))
        elif fam == 2 and kind == 0:  # opl_write
            _port, reg, val = struct.unpack_from("<HBB", body, 1)
            out.append((0, reg, val, end))
        elif fam == 2 and kind == 1:  # opl_batch
            for i in range(body[1]):
                _port, reg, val = struct.unpack_from("<HBB", body, 2 + i * 4)
                out.append((0, reg, val, end))
        off = end
    return out


def run_b2(root, binary, work, scen, want_segments):
    game = os.path.join(work, "game")
    stage(root, game, scen)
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
    boundary = [0]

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

    def wait(marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text():
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def out_size():
        p = os.path.join(game, "OUTPUT.BIN")
        return os.path.getsize(p) if os.path.exists(p) else 0

    def post_segments():
        writes = parse_b2_audio(os.path.join(game, "OUTPUT.BIN"))
        segs = segments(writes)
        return [s for s in segs if s["end_off"] is not None and
                s["end_off"] > boundary[0]]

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
            ok = wait("play: explore start", 30)
            check(ok, "B2 explore start", f"ok={ok}")
        if ok:
            boundary[0] = out_size()
            if scen["kind"] == "transfer":
                time.sleep(0.3)
                boundary[0] = out_size()
                key(0x39, 0x20)  # SPACE: transfer search
            elif scen["kind"] == "camp":
                time.sleep(0.3)
                boundary[0] = out_size()
                key(0x13, 0x52)  # R: rest
            # Poll until the expected post-op segments are complete
            # (burst-terminated) or the deadline passes.  The idle
            # (embark) boundary also passes the title-track stop
            # burst, hence the +1 there; transfer/camp boundaries
            # are taken at the op key, after that burst.
            complete_want = sum(1 for m in scen["expect_modes"]
                                if m in ("exact", "prefix"))
            if scen["kind"] == "idle":
                complete_want += 1
            deadline = time.time() + 180
            while time.time() < deadline:
                segs = post_segments()
                done = sum(1 for s in segs if s["burst"])
                if done >= complete_want:
                    break
                if proc.poll() is not None:
                    break
                time.sleep(2)
            # Settle: let a still-playing trailing segment accumulate
            # and any unwanted service segment start (due is 20 ticks).
            time.sleep(4)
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
        return [], 0
    writes = parse_b2_audio(os.path.join(game, "OUTPUT.BIN"))
    return writes, boundary[0]


# --- comparison ---------------------------------------------------------------
def compare(name, scen, w1, w2, boundary):
    s1, s2 = segments(w1), segments(w2)
    for label, segs in (("B1", s1), ("B2", s2)):
        print(f"  {label} segments: " + "; ".join(
            f"#{i} len={len(s['writes'])} core={len(s['core'])} "
            f"keyons={s['keyons']} burst={s['burst']}"
            for i, s in enumerate(segs)), flush=True)
    # B1: skip boot track + title track (playing at the load key);
    # the embark sector segment is the first post-load segment.
    i1 = 2 if len(s1) > 2 else 0
    # B2: first segment ending at/after the boundary (the segment
    # playing at the op is included; alignment skips extras).
    i2 = next((i for i, s in enumerate(s2)
               if s["end_off"] is not None and s["end_off"] > boundary), 0)
    print(f"  align start B1 seg#{i1} B2 seg#{i2} (boundary off={boundary})",
          flush=True)
    pairs = []
    while i1 < len(s1) and i2 < len(s2) and len(pairs) < len(scen["expect"]):
        if cores_match(s1[i1], s2[i2]):
            pairs.append((i1, i2))
            i1 += 1; i2 += 1
        elif i2 + 1 < len(s2) and cores_match(s1[i1], s2[i2 + 1]):
            i2 += 1  # extra B2 segment (e.g. title track tail)
        elif i1 + 1 < len(s1) and cores_match(s1[i1 + 1], s2[i2]):
            i1 += 1  # extra B1 segment
        else:
            break
    check(len(pairs) == len(scen["expect"]),
          f"{name}: post-op segment alignment",
          f"paired={len(pairs)} want={len(scen["expect"])} "
          f"(B1 next #{i1}, B2 next #{i2})")
    for pos, ((a, b), tid, mode) in enumerate(
            zip(pairs, scen["expect"], scen["expect_modes"])):
        sa, sb = s1[a], s2[b]
        ca, cb = sa["core"], sb["core"]
        k = common_prefix(ca, cb)
        exact = ca == cb
        prefix = k == min(len(ca), len(cb))
        if mode == "exact":
            ok = exact and sa["burst"] and sb["burst"]
            detail = (f"track {tid}: cores B1={len(ca)} B2={len(cb)} "
                      f"common={k} equal={exact} burst={sa['burst']}/{sb['burst']}")
        elif mode == "prefix":
            sa_core, sb_core = strip_silence(ca), strip_silence(cb)
            ks = common_prefix(sa_core, sb_core)
            ok = ks == min(len(sa_core), len(sb_core)) and ks >= 100
            detail = (f"track {tid}: stripped cores B1={len(sa_core)} "
                      f"B2={len(sb_core)} common={ks}")
        else:  # any: complete-equal or prefix (still playing at run end)
            ok = exact or prefix
            detail = (f"track {tid}: cores B1={len(ca)} B2={len(cb)} "
                      f"common={k} equal={exact} prefix={prefix}")
        label = f"{name}: segment {pos} (track {tid}, {mode})"
        if not ok and k < min(len(ca), len(cb)):
            ra1, rv1 = ca[k]
            ra2, rv2 = cb[k]
            detail += (f" FIRST DIFF core[{k}]: B1 reg {ra1:02X}={rv1:02X} "
                       f"vs B2 reg {ra2:02X}={rv2:02X}")
        check(ok, label, detail)
    # No extra segments after the paired sequence (the transfer
    # scenarios end in service silence: destination words are 0/0).
    # A single trailing partial segment is allowed only when the
    # last expected segment is a still-playing repeat ("any").
    allow_partial = scen["expect_modes"][-1] == "any"
    for label, segs, last in (("B1", s1, pairs[-1][0] if pairs else -1),
                              ("B2", s2, pairs[-1][1] if pairs else -1)):
        extra = segs[last + 1:]
        ok_extra = (not extra or
                    (allow_partial and len(extra) == 1 and
                     not extra[0]["burst"]))
        check(ok_extra, f"{name}: {label} no extra segments after paired",
              f"extra={[(len(s['core']), s['keyons'], s['burst']) for s in extra]}")


def run_scenario(root, b1_bin, b2_bin, work_root, name):
    scen = SCENARIOS[name]
    work = os.path.join(work_root, name)
    os.makedirs(work)
    print(f"=== {name} ===", flush=True)
    w1 = run_b1(root, b1_bin, os.path.join(work, "b1"), scen)
    w2, boundary = run_b2(root, b2_bin, os.path.join(work, "b2"), scen,
                          len(scen["expect"]))
    if w1 and w2:
        compare(name, scen, w1, w2, boundary)
    else:
        check(False, f"{name}: both sides produced writes",
              f"B1={len(w1)} B2={len(w2)}")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 map-change music gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-mapmusic)")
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
            raise SystemExit(f"mapmusic_compare: {label} missing: {path}")
    names = args.only or list(SCENARIOS)
    for name in names:
        if name not in SCENARIOS:
            raise SystemExit(f"mapmusic_compare: unknown scenario {name}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-mapmusic")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    print(f"B1 oracle: {b1_bin}\nB2 candidate: {b2_bin}", flush=True)
    for name in names:
        run_scenario(root, b1_bin, b2_bin, run_dir, name)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: post-load/op track segments (sector play, relocate "
          "stop, service word picks) compared on burst-stripped "
          "(reg,val) cores; pacing and pre-load title tracks are not "
          "asserted. Foot/window-reload sector crossing shares the "
          "relocate tail with embark/transfer.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
