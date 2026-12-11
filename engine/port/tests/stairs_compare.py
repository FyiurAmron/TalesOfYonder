#!/usr/bin/env python3
"""Semantic stairs-show gate: native B1-C vs B2, same doctored save.

Save: tracked fixture tests/data/m5-room-curgame patched to the stairs
cell (340,98) facing south, scene 0x58, quest flags 105-107 set
(word 6 at 0xDE gets 0x00E0: sub_17FA8 reversed bits 8-10), assigned
1/6/7/8 (the fixture's populated roster slots). Read back and asserted.

B1-C (build/c/yt2game): --link --input-script guest-tick keys
(ESC, L, 1, Return load; SPACE search; SPACE cards), presents via
--present-dir, SFX ids via --audio-log P-lines. Completion is detected
from its summary line (exited=1 code=0, ticks below cap).

B2 (candidate yt2p-play): vanilla boot, no /B and no launcher env
(YT2_MODE/SOUND/BLASTER are scrubbed; the candidate synthesizes the
canonical sound env when both sound vars are absent, so SFX records
are emitted). Log-driven stages: roster assign (K6 K7 K8, D), E to the
pre-game menu, L/1/Return load, explore, one SPACE trigger, wait for
the drained sfx-72 line, then SPACE per card until the process exits.
Timeouts are failures, never passes.

Comparison is by fb-run identity (border-cropped hashes, difflib
alignment), not frame indices or timing: ordered wipe/text2/grey,
mode-5 and record-4 palette endpoints on entries 0-207, SFX
subsequence 5/10/71/72, exits. The seven credits cards are detected
per side after the grey anchor (independent of alignment), paired in
order, and compared on the full framebuffer plus peak-palette spans;
per-card measurements are reported. Entries 208-255 are not asserted
(sky/rotation drift during delays).

    python3 engine/port/tests/stairs_compare.py [--b1 BIN] [--b2 BIN]
                                                [--work DIR]

Work defaults to a fresh unique subdir of build/runs/port-stairs;
nothing is ever deleted.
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
B1_SCRIPT = "".join(
    f"{tick} key {scan} {asc}\n" for tick, scan, asc in [
        (300, "0x01", "0x1B"), (600, "0x26", "0x4C"), (900, "0x02", "0x31"),
        (1200, "0x1C", "0x0D")]
    + [(tick, "0x39", "0x20") for tick in
       (2500, 5000, 6500, 8000, 9500, 11000, 12500, 14000)])
SFX_WANT = [5, 10, 71, 72]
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
            raise SystemExit("stairs_compare: repo root not found (set --work/--b1/--b2 or run in-tree)")
        cur = os.path.dirname(cur)


def stage(root, game):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(root, "tests/data/m5-room-curgame"), "rb").read())
    put = lambda off, v: struct.pack_into("<H", data, off, v)
    put(0x96, 0x4000)          # facing south
    put(0x98, 340); put(0x9A, 98); put(0xA2, 0x58)
    put(0xDE, struct.unpack_from("<H", data, 0xDE)[0] | 0x00E0)
    for i, slot in enumerate((1, 6, 7, 8)):
        put(0x1EC + i * 2, slot)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    u16 = lambda off: struct.unpack_from("<H", data, off)[0]
    check((u16(0x96), u16(0x98), u16(0x9A), u16(0xDE)) == (0x4000, 340, 98, 0x00E0),
          "doctored save readback", f"quest_word6={u16(0xDE):04X}")


def run_b1(root, binary, work):
    game = os.path.join(work, "game")
    stage(root, game)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script = os.path.join(work, "script.txt")
    open(script, "w").write(B1_SCRIPT)
    audio = os.path.join(work, "audio.log")
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--present-dir", present, "--present-log", os.path.join(work, "present.log"),
           "--audio-log", audio, "--ticks", "30000"]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=600, cwd=root)
        out = proc.stdout + proc.stderr  # summary line is on stderr
    except subprocess.TimeoutExpired:
        check(False, "B1-C exit detected", "timeout")
        return [], []
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    if not m:
        check(False, "B1-C exit detected", out[-200:])
        return [], []
    ticks, frames, exited, code = map(int, m.groups())
    check(exited == 1 and code == 0 and ticks < 30000,
          "B1-C load+credits exit detected",
          f"ticks={ticks} frames={frames} exited={exited} code={code}")
    presents = []
    for name in sorted(os.listdir(present)):
        if name.endswith(".idx"):
            stem = name[:-4]
            presents.append((open(os.path.join(present, name), "rb").read(),
                             open(os.path.join(present, stem + ".pal"), "rb").read()))
    samples = [int(p[2], 16) for p in
               (l.split() for l in open(audio, errors="replace"))
               if len(p) == 4 and p[0] == "P"]
    return presents, samples


def run_b2(root, binary, work):
    game = os.path.join(work, "game")
    stage(root, game)
    log_path = os.path.join(game, "live.log")
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    print(f"B2: {binary} {game} --tick-ms 5 (no /B, scrubbed env)", flush=True)
    log = open(log_path, "w")
    proc = subprocess.Popen(["stdbuf", "-o0", "-e0", binary, game,
                             "--tick-ms", "5"],
                            stdout=log, stderr=subprocess.STDOUT, env=env, cwd=root)
    seq = [0]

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

    def wait_stage(marker, timeout, stage_name):
        if wait(marker, timeout):
            return True
        return check(False, f"B2 {stage_name}",
                     f"no {marker!r} (rc={proc.poll()})")

    stream = None
    ok = True
    try:
        ok = wait_stage("play: intro start", 30, "boot")
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0])); emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):  # ESC skips intro; A opens the roster
            key(0x01, 0x1B); time.sleep(0.5); key(0x1E, 0x41)
            if wait("play: roster start", 3):
                break
        else:
            ok = check(False, "B2 roster open", "ESC/A loop exhausted")
        if ok:
            time.sleep(2)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):  # 6 7 8
                key(scan, asc); time.sleep(1)
            for _ in range(4):
                key(0x20, 0x44); time.sleep(2)  # D = done
                if text().count("play: roster start") <= text().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text(),
                       "B2 roster assigned", "expect party 6 7 8 0")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)  # E embark -> pre-game menu
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, "B2 pre-game menu", "E loop exhausted")
        if ok:
            key(0x26, 0x4C); time.sleep(2)   # L load
            key(0x02, 0x31); time.sleep(2)   # slot 1
            key(0x1C, 0x0D)                  # Return
            ok = wait_stage("play: ingamemenu done continue", 20, "save load") and \
                wait_stage("play: explore start", 30, "explore")
        if ok:
            key(0x39, 0x20)  # SPACE search trigger; no keys during show
            ok = wait_stage("sfx 72", 300, "show tail")
        if ok:
            out_path = os.path.join(game, "OUTPUT.BIN")
            for _ in range(80):
                if proc.poll() is not None:
                    break
                size0 = os.path.getsize(out_path) if os.path.exists(out_path) else 0
                key(0x39, 0x20)
                end = time.time() + 20
                while time.time() < end and proc.poll() is None:
                    if os.path.exists(out_path) and os.path.getsize(out_path) > size0 + 1024:
                        break
                    time.sleep(0.2)
            try:
                rc = proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                rc = None
            ok = check(rc == 0 and "play: stairs exit" in text(),
                       "B2 credits exit detected", f"rc={rc}")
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
        return [], []
    return decode_b2(root, os.path.join(game, "OUTPUT.BIN"))


def decode_b2(root, path):
    """Presents + sample ids via the tracked tools/stream/replay.py."""
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal, last, presents, samples = bytearray(W * H), bytearray(768), None, [], []
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family == 2 and body[:1] == b"\x05":
            samples.append(struct.unpack_from("<H", body, 1)[0])
        elif family == 1 and body:
            kind = body[0]
            if kind == 0:  # SET_MODE: intro may switch to VBE 640x480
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
                    fb[(y + r) * vw + x:(y + r) * vw + x + w] = rows[r * w:(r + 1) * w]
            elif kind == 3:
                if (vw, vh) == (W, H):
                    key = (bytes(fb), bytes(pal))
                    if key != last:
                        presents.append(key)
                        last = key
            elif kind == 4:
                fb[:] = b"\x00" * (vw * vh)
            elif kind == 5:
                dy = struct.unpack_from("<b", body, 1)[0]
                if dy > 0:
                    fb[dy * vw:] = fb[:(vh - dy) * vw]; fb[:dy * vw] = bytes(dy * vw)
                elif dy < 0:
                    fb[:(vh + dy) * vw] = fb[-dy * vw:]; fb[(vh + dy) * vw:] = bytes(-dy * vw)
    return presents, samples


def runs_of(presents):
    runs = []
    for fb, pal in presents:
        h = hashlib.md5(b"".join(fb[y * W + 1:y * W + W - 1]
                                  for y in range(1, H - 1))).digest()
        if runs and runs[-1]["hash"] == h:
            runs[-1]["pals"].append(pal)
        else:
            runs.append({"hash": h, "fb": fb, "pals": [pal]})
    return runs


def pal_eq(p1, p2, first, count):
    n = first * 3
    return p1[n:n + count * 3] == p2[n:n + count * 3]


def subseq(needle, haystack):
    it = iter(haystack)
    return all(any(x == y for y in it) for x in needle)


def compare(b1, b1_samples, b2, b2_samples):
    r1, r2 = runs_of(b1), runs_of(b2)

    def grey(runs):
        for k, r in enumerate(runs):
            if any(all(v == 63 for v in p[:255 * 3]) for p in r["pals"]):
                return k
        return None

    g1, g2 = grey(r1), grey(r2)
    if not check(g1 is not None and g2 is not None, "grey flash anchor present",
                 f"B1 run={g1} B2 run={g2}"):
        return
    sm = difflib.SequenceMatcher(a=[r["hash"] for r in r1],
                                 b=[r["hash"] for r in r2], autojunk=False)
    pairs = {}
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            for k in range(i2 - i1):
                pairs[i1 + k] = j1 + k

    def endpoint(label, i):
        j = pairs.get(i)
        if j is None:
            return check(False, label, f"B1 run {i} not aligned")
        d = sum(1 for a, b in zip(r1[i]["pals"][-1][:208 * 3],
                                  r2[j]["pals"][-1][:208 * 3]) if a != b)
        return check(d == 0, label,
                     f"B1 run {i} / B2 run {j} entries 0-207 diffbytes={d}")

    check(pairs.get(g1) == g2, "grey flash anchor aligned",
          f"B1 {g1} -> B2 {pairs.get(g1)} (B2 grey run {g2})")

    # Credits detection, independent of the alignment (so identical
    # cards, which align too, cannot consume the card tail): after the
    # grey anchor, a full card run has glyph pixels (index >= 224) only
    # inside the text rect (rows 84-193) and spans its lit+down fades
    # (>= 10 presents); cards share one outside-rect frame (the pic5
    # border). The card group is the candidate group holding the last
    # candidate run; the pic11 run before it is a singleton group.
    def find_cards(runs, grey_idx):
        groups = {}
        for idx in range(grey_idx + 1, len(runs)):
            r = runs[idx]
            if len(r["pals"]) < 10:
                continue
            fb = r["fb"]
            glyph_in = glyph_out = 0
            outside = bytearray()
            for y in range(H):
                row = fb[y * W:(y + 1) * W]
                if 84 <= y < 194:
                    glyph_in += sum(1 for v in row if v >= 224)
                else:
                    glyph_out += sum(1 for v in row if v >= 224)
                    outside += row
            if glyph_in and not glyph_out:
                key = hashlib.md5(bytes(outside)).hexdigest()
                groups.setdefault(key, []).append(idx)
        if not groups:
            return []
        last = max(idx for idxs in groups.values() for idx in idxs)
        return next(idxs for idxs in groups.values() if last in idxs)

    c1_idx = find_cards(r1, g1)
    c2_idx = find_cards(r2, g2)
    seven = check(len(c1_idx) == 7 and len(c2_idx) == 7,
                  "seven ordered credits detected per side "
                  "(alignment-independent)",
                  f"B1 runs={c1_idx} B2 runs={c2_idx}")
    first_card = c1_idx[0] if c1_idx else None

    # Named show endpoints: all required, none conditional.
    check(g1 >= 2 and (g1 - 2) in pairs and (g1 - 1) in pairs,
          "ordered pre-grey wipe-end/text2 runs aligned",
          f"grey={g1} pairs[g-2]={pairs.get(g1 - 2)} "
          f"pairs[g-1]={pairs.get(g1 - 1)}")
    if g1 >= 1:
        endpoint("palette endpoint text2-dim (run before grey)", g1 - 1)
    else:
        check(False, "palette endpoint text2-dim", "no run before grey")
    matched_pre = sum(1 for i in pairs if i < g1)
    check(matched_pre >= 55, "ordered wipe steps aligned before grey",
          f"matched pre-grey runs={matched_pre} (65-step wipe)")
    after = [i for i in sorted(pairs) if i > g1]
    mode5_idx = after[0] if after else None
    if mode5_idx is not None:
        endpoint("palette endpoint mode-5 (first aligned run after grey)",
                 mode5_idx)
    else:
        check(False, "palette endpoint mode-5", "no aligned run after grey")
    rec4_idx = first_card - 1 if first_card else None
    if rec4_idx is not None and mode5_idx is not None and \
            g1 < mode5_idx < rec4_idx and (pairs.get(rec4_idx) is not None):
        endpoint("palette endpoint record-4 (run before first credit)",
                 rec4_idx)
        check(g1 < mode5_idx < rec4_idx < first_card,
              "ordered show pictures grey<mode-5<record-4<cards",
              f"g={g1} mode5={mode5_idx} rec4={rec4_idx} card0={first_card}")
    else:
        check(False, "palette endpoint record-4 (run before first credit)",
              f"rec4={rec4_idx} pairs={pairs.get(rec4_idx) if rec4_idx is not None else None}")
        check(False, "ordered show pictures grey<mode-5<record-4<cards",
              f"g={g1} mode5={mode5_idx} rec4={rec4_idx} card0={first_card}")

    def flash255(runs, idx):
        pals = runs[idx]["pals"]
        for k, p in enumerate(pals):
            if all(v == 63 for v in p[:255 * 3]):
                prev = pals[k - 1] if k else (runs[idx - 1]["pals"][-1] if idx else p)
                return p[765:768], prev[765:768]
        return pals[-1][765:768], pals[-1][765:768]

    f1, p1 = flash255(r1, g1)
    f2, p2 = flash255(r2, g2)
    check(f1 == p1 and f2 == p2, "grey flash leaves entry 255 untouched per side",
          f"B1 {f1.hex()} B2 {f2.hex()}")

    for label, samples in (("B1", b1_samples), ("B2", b2_samples)):
        check(subseq(SFX_WANT, samples), f"{label} SFX subsequence {SFX_WANT}",
              f"seen={samples[:20]}")

    # Seven ordered cards pairwise: full-framebuffer diff, glyph-mask
    # equality inside the text rect, and peak-palette spans (entries
    # 0-207 and 224-239 asserted; 208-255 reported as the sky bound).
    if seven:
        all_ok = True
        for n, (i1, i2) in enumerate(zip(c1_idx, c2_idx)):
            run1, run2 = r1[i1], r2[i2]
            f1b, f2b = run1["fb"], run2["fb"]
            full_diff = sum(1 for a, b in zip(f1b, f2b) if a != b)
            bg_only = sum(1 for a, b in zip(f1b, f2b) if a == 0 and b != 0)
            other = sum(1 for a, b in zip(f1b, f2b) if a != b and a != 0)
            rect = lambda fb: b"".join(
                bytes(v >= 224 for v in fb[y * W:(y + 1) * W])
                for y in range(84, 194))
            glyph_eq = rect(f1b) == rect(f2b)
            peak = lambda r: max(r["pals"],
                                 key=lambda p: sum(p[224 * 3:240 * 3]))
            p1, p2 = peak(run1), peak(run2)
            spans_ok = pal_eq(p1, p2, 0, 208) and pal_eq(p1, p2, 224, 16)
            d208 = sum(1 for a, b in zip(p1[208 * 3:255 * 3],
                                         p2[208 * 3:255 * 3]) if a != b)
            ok = full_diff == 0 and glyph_eq and spans_ok
            all_ok = all_ok and ok
            print(f"  card {n}: full_fb_diff={full_diff} glyph_equal={glyph_eq} "
                  f"bg_only_B1zero={bg_only} other={other} "
                  f"peak_spans_equal={spans_ok} peak_208_254_diffbytes={d208}",
                  flush=True)
        check(all_ok, "credits cards identical (7 ordered pairs)",
              "known mismatch if FAIL; see per-card measurements")
    else:
        check(False, "credits cards identical (7 ordered pairs)",
              "card detection above did not yield exactly seven per side")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 stairs-show gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-stairs)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else os.path.join(root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else os.path.join(root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"stairs_compare: {label} binary missing: {path}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-stairs")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    b1, s1 = run_b1(root, b1_bin, os.path.join(run_dir, "b1"))
    b2, s2 = (run_b2(root, b2_bin, os.path.join(run_dir, "b2"))
              if b1 else ([], []))
    if b1 and b2:
        compare(b1, s1, b2, s2)
    else:
        check(False, "both sides produced presents", f"B1={len(b1)} B2={len(b2)}")
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: ordered show sequence, palette endpoints (0-207), SFX, "
          "exits and seven ordered credits cards (full fb + peak palette "
          "spans) are asserted; entries 208-255 are the sky-drift bound. "
          "A credits FAIL above is the exact known B2 mismatch, not a pass.")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
