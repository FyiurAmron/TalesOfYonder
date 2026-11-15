#!/usr/bin/env python3
"""Paired B1-vs-B2 gate: quick side-panel paint (fn_1755C/fn_19E12).

Oracle: B1-C `yt2game` (build/c/yt2game, symlinked into scratch trees).
Candidate: B2 `yt2p-play` over the folder link.  Pattern follows
transport_compare.py / lore_compare.py / stairs_compare.py (sshot):
same doctored save both sides, vanilla load (B1 scripted ESC/L/1/Return
keys with --present-dir; B2 roster assign, E menu, L/1/Return), same
abstract inputs, settled presents compared per step.

The assertion is the quick-access rect (240,8,73,56) with NO mask:
backdrop pic, group-6 frame pic 0x14, currency icons and quick-slot
icons must match B1 exactly at every checkpoint.  Before the fix B2
painted the embark gather before panel_paint was registered, so the
explore baseline showed the chapter logo (flags 0x3000) or bare
backdrop (quick-only flags) and idle stale renders retained it
(password-door-item explore/target: 1505 px; lore-quick q00: 1423 px).
B1 paints the quick panel raw at these checkpoints (fn_19E12 mode 1
shade table is inactive while v_5060 bit 0 is clear, as it is at
panel paints); B2's mode-1 blit applies the same gated shade table.

Scenarios:
  password  Blank Key 578 in pool slot 0, flags fixture|0x1000:
            explore baseline, quick-slot right-click (target wait),
            viewport click (door unlock).  Save: quest3 bit12,
            explore_flags, pool.
  lorequick Journal 635 in pool slot 0, quick-only flags:
            explore baseline, quick-slot right-click (lore page 1;
            only the quick rect is compared, the spread shade is
            covered by lore_compare), ESC close.  Save: flags, pool.
  formal    spider staging save, quick-only flags + Blank Key:
            explore baseline, S/S/S formal entry; quick rect compared
            in formal, side-panel region must change on both sides
            (formal link proof; spider anim phase is not asserted).

    python3 engine/port/tests/quickpane_compare.py [--only NAME]...
                                                   [--b1 BIN] [--b2 BIN]
                                                   [--work DIR]

Work defaults to a fresh subdir of build/runs/port-quickpane.
Timeouts and link misses are failures, never passes.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200
FAILURES = []

O_FLAGS = 0x20
O_POOL = 0x11A
O_ASSIGNED = 0x1EC
O_QUEST = 0xD2
O_ACTIVE = 0xA4
SLOT_BASE = 0x1F4

ESC = (0x01, 0x1B)
RET = (0x1C, 0x0D)
KEY_S = (0x1F, 0x53)
KEY1 = (0x02, 0x31)

QUICK = (240, 8, 73, 56)
SIDE = (240, 86, 73, 71)
STRIP = (0, 144, 232, 56)
VERBS = (239, 67, 73, 16)
UI = [SIDE, STRIP, QUICK, VERBS]

# Steps: (name, ops, tick_span).  ops: ("key", scan, asc, gap_after)
# or ("click", x, y, btn).  Compare mode per step name below.
SCENARIOS = {
    "password": {
        "fixture": "tests/data/m5-room-curgame",
        "mods": {"x": 164, "y": 40, "facing": 0x2000, "scene": 420,
                 "assigned": (1, 6, 7, 8), "tf": 0,
                 "flags_or": 0x1000, "pool": [(578, 1)]},
        "steps": [("explore", [], 1000),
                  ("target", [("click", 256, 35, 2)], 1000),
                  ("after", [("click", 100, 80, 0)], 1000)],
        "ui_steps": {"explore", "target", "after"},
        "save": True,
    },
    "lorequick": {
        "fixture": "tests/data/m5-room-curgame",
        "mods": {"assigned": (1, 6, 7, 8), "active0": 1,
                 "mapping40": (1, 6, 7, 8),
                 "flags_set": 0x1000, "pool": [(635, 1)],
                 "x": 166, "y": 36, "facing": 0x2000, "scene": 420},
        "steps": [("explore", [], 1000),
                  ("lore", [("click", 256, 35, 2)], 1000),
                  ("esc", [("key", ESC[0], ESC[1], 0)], 1000)],
        "ui_steps": {"explore", "esc"},
        "save": True,
    },
    "formal": {
        "fixture": "tests/port-combat/spider.sav",
        "mods": {"flags_set": 0x1000, "pool": [(578, 1)]},
        "steps": [("explore", [], 1000),
                  ("formal", [("key", KEY_S[0], KEY_S[1], 2000),
                              ("key", KEY_S[0], KEY_S[1], 2000),
                              ("key", KEY_S[0], KEY_S[1], 0)], 9000)],
        "ui_steps": {"explore"},
        "save": False,
    },
}

LOAD_TICKS = [(300, ESC), (600, (0x26, 0x4C)), (900, (0x02, 0x31)),
              (1200, RET)]
SAVE_TAIL = [("key", 0x20, 0x44), ("key", 0x1F, 0x53), ("key", 0x02, 0x31),
             ("key",) + RET, ("key",) + RET, ("key",) + ESC]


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
            raise SystemExit("quickpane_compare: repo root not found")
        cur = os.path.dirname(cur)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def stage(root, game, scen):
    os.makedirs(game)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    for name in ("WORLD.DAT", "PICTURES.VGA"):
        shutil.copyfile(os.path.join(ref, name), os.path.join(game, name))
    data = bytearray(open(os.path.join(root, scen["fixture"]), "rb").read())

    def put(off, v):
        struct.pack_into("<H", data, off, v)

    m = scen["mods"]
    if "x" in m:
        put(0x98, m["x"])
    if "y" in m:
        put(0x9A, m["y"])
    if "facing" in m:
        put(0x96, m["facing"])
    if "scene" in m:
        put(0xA2, m["scene"])
    if "tf" in m:
        put(0x1A, m["tf"])
    if "flags_or" in m:
        put(O_FLAGS, u16(data, O_FLAGS) | m["flags_or"])
    if "flags_set" in m:
        # Keep unrelated low bits; panel bits 0x7000 := the set value.
        put(O_FLAGS, (u16(data, O_FLAGS) & ~0x7000) | (m["flags_set"] & 0x7000))
    if "assigned" in m:
        for i, v in enumerate(m["assigned"]):
            put(O_ASSIGNED + i * 2, v)
    if "active0" in m:
        put(O_ACTIVE, m["active0"])
    for slot in m.get("mapping40", ()):
        put(SLOT_BASE + (slot - 1) * 0x1F4 + 0x3C + 0x28, 40)
    for i, (iid, cnt) in enumerate(m.get("pool", [])):
        put(O_POOL + i * 4, iid)
        put(O_POOL + i * 4 + 2, cnt)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)
    ok = True
    if "flags_set" in m:
        ok = ok and (u16(data, O_FLAGS) & 0x7000) == m["flags_set"]
    if "flags_or" in m:
        ok = ok and (u16(data, O_FLAGS) & m["flags_or"]) == m["flags_or"]
    if m.get("pool"):
        ok = ok and u16(data, O_POOL) == m["pool"][0][0]
    check(ok, f"stage readback {os.path.basename(os.path.dirname(game))}",
          f"flags={u16(data, O_FLAGS):#06x} pool0={u16(data, O_POOL)}")


def save_fields(path):
    d = open(path, "rb").read()
    return {
        "flags": u16(d, O_FLAGS),
        "pool0": (u16(d, O_POOL), u16(d, O_POOL + 2)),
        "pool": [(u16(d, O_POOL + i * 4), u16(d, O_POOL + i * 4 + 2))
                 for i in range(6)],
        "assigned": [u16(d, O_ASSIGNED + i * 2) for i in range(4)],
        "quest3": u16(d, O_QUEST + 3 * 2),
        "x": u16(d, 0x98), "y": u16(d, 0x9A), "facing": u16(d, 0x96),
    }


# ---------------------------------------------------------------- B1 side

def b1_events(base, ops):
    events = []
    t = base + 80
    for op in ops:
        if op[0] == "key":
            events.append((t, f"key 0x{op[1]:02X} 0x{op[2]:02X}\n"))
            t += 60 + (op[3] if len(op) > 3 else 0)
        else:  # click: park, move (x-1,y-8 guest offset), 3-tick press
            _, x, y, btn = op
            events.append((t, "move -400 -250\n"))
            events.append((t + 10, f"move {x - 1} {y - 8}\n"))
            events.append((t + 30, f"button {btn} 1\n"))
            events.append((t + 33, f"button {btn} 0\n"))
            events.append((t + 70, "move -400 -250\n"))
            t += 200
    return events


def run_b1(root, binary, work, scen):
    game = os.path.join(work, "game")
    stage(root, game, scen)
    present = os.path.join(work, "present")
    os.makedirs(present)
    events = [(tick, f"key 0x{s:02X} 0x{a:02X}\n") for tick, (s, a) in LOAD_TICKS]
    events.append((1400, "move -400 -250\n"))
    bounds = [("explore", 1500)]
    base = 2000
    for step_name, ops, span in scen["steps"][1:]:
        events += b1_events(base, ops)
        bounds.append((step_name, base))
        base += span
    save_base = base + 400
    if scen["save"]:
        t = save_base
        for op in SAVE_TAIL:
            events.append((t, f"key 0x{op[1]:02X} 0x{op[2]:02X}\n"))
            t += 180
        total = t + 900
    else:
        total = save_base + 400
    events.sort(key=lambda e: e[0])
    script = os.path.join(work, "script.txt")
    open(script, "w").write("".join(f"{tick} {line}" for tick, line in events))
    log_path = os.path.join(work, "present.log")
    cmd = [binary, "--game", game, "--link", "--no-sound",
           "--pin-dos-time", "0x1234", "--input-script", script,
           "--present-dir", present, "--present-log", log_path,
           "--ticks", str(total)]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=600,
                          cwd=root)
    out = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise SystemExit("b1 failed:\n%s" % out[-2000:])
    by_tick = []
    for line in open(log_path):
        p = line.split()
        if len(p) >= 2:
            by_tick.append((int(p[1]), int(p[0])))
    by_tick.sort()
    starts = [t for _, t in bounds] + [save_base]
    settled = {}
    for i, (name, btick) in enumerate(bounds):
        window = [f for tk, f in by_tick if btick < tk < starts[i + 1]]
        if not window:
            check(False, f"B1 step {name} settled frame", "no present")
            continue
        frame = window[-1]
        settled[name] = open(os.path.join(
            present, f"frame_{frame:05d}.idx"), "rb").read()
    return settled


# ---------------------------------------------------------------- B2 side

def decode_b2_snapshot(root, path):
    sys.path.insert(0, os.path.join(root, "tools/stream"))
    import replay
    fb, pal, last = bytearray(W * H), bytearray(768), None
    vw, vh = W, H
    for family, codec, _seq, body in replay.read_records(path)[0]:
        if family != 1 or not body:
            continue
        kind = body[0]
        if kind == 0:
            vw, vh = struct.unpack_from("<HH", body, 1)[:2]
            fb = bytearray(vw * vh)
        elif kind == 1:
            s, c = struct.unpack_from("<HH", body, 1)
            pal[s * 3:s * 3 + c * 3] = body[5:5 + c * 3]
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


def run_b2(root, binary, work, scen):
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
    settled = {}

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

    def wait(marker, timeout, since=0):
        end = time.time() + timeout
        while time.time() < end:
            if marker in text()[since:]:
                return True
            if proc.poll() is not None:
                return False
            time.sleep(0.1)
        return False

    def snap(name):
        emit(3, bytes([3]) + struct.pack("<HH", 1, 8))
        time.sleep(0.5)
        path = os.path.join(game, f"snap-{name}.bin")
        shutil.copyfile(os.path.join(game, "OUTPUT.BIN"), path)
        got = decode_b2_snapshot(root, path)
        settled[name] = got[0] if got else None

    def click(x, y, btn=0):
        emit(3, bytes([3]) + struct.pack("<HH", x, y))
        time.sleep(0.4)
        emit(3, bytes([2, btn, 1]))
        time.sleep(0.01)
        emit(3, bytes([2, btn, 0]))
        time.sleep(0.4)

    ok = True
    try:
        ok = wait("play: intro start", 30)
        stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        stream.flush()
        emit(5, bytes([0, 1, 0]))
        emit(5, bytes([4]))
        time.sleep(1)
        for _ in range(30):
            key(0x01, 0x1B)
            time.sleep(0.4)
            key(0x1E, 0x41)
            if wait("play: roster start", 3):
                break
        else:
            ok = check(False, "B2 roster open", "ESC/A loop")
        if ok:
            time.sleep(1.5)
            for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
                key(scan, asc)
                time.sleep(0.8)
            for _ in range(4):
                key(0x20, 0x44)
                time.sleep(1.5)
                if text().count("play: roster start") <= \
                        text().count("play: roster done party"):
                    break
            ok = check("play: roster done party 6 7 8 0" in text(),
                       "B2 roster assigned", "party 6 7 8 0")
        if ok:
            ok = False
            for _ in range(3):
                key(0x12, 0x45)
                if wait("play: ingamemenu start", 25):
                    ok = True
                    break
            if not ok:
                check(False, "B2 pre-game menu", "E loop")
        if ok:
            key(0x26, 0x4C)
            time.sleep(1.5)
            key(0x02, 0x31)
            time.sleep(1.5)
            key(0x1C, 0x0D)
            ok = wait("play: ingamemenu done continue", 20) and \
                wait("play: explore start", 30)
            check(ok, "B2 load+explore", f"ok={ok}")
        if ok:
            time.sleep(1.5)
            snap("explore")
            for step_name, ops, _span in scen["steps"][1:]:
                for op in ops:
                    if op[0] == "key":
                        key(op[1], op[2])
                        time.sleep(0.5 + (op[3] / 1000.0 if len(op) > 3 else 0))
                    else:
                        click(op[1], op[2], op[3])
                time.sleep(1.2)
                snap(step_name)
            if scen["save"]:
                mark = len(text())
                key(0x20, 0x44)
                ok = wait("play: ingamemenu start", 15, mark)
                check(ok, "B2 save menu open", f"ok={ok}")
                if ok:
                    time.sleep(1)
                    key(0x1F, 0x53)
                    time.sleep(1)
                    key(0x02, 0x31)
                    time.sleep(1)
                    key(0x1C, 0x0D)
                    time.sleep(1.5)
                    key(0x1C, 0x0D)
                    time.sleep(1.5)
                    key(0x01, 0x1B)
                    time.sleep(1.5)
    except (BrokenPipeError, OSError) as exc:
        check(False, "B2 run", f"io error {exc}")
        ok = False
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
    return settled if ok else {}


# ---------------------------------------------------------------- compare

def rect_diff(a, b, rect):
    x0, y0, w, h = rect
    diffs = []
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            if a[y * W + x] != b[y * W + x]:
                diffs.append((x, y, a[y * W + x], b[y * W + x]))
    return diffs


def compare_scenario(root, b1_bin, b2_bin, work_root, name):
    scen = SCENARIOS[name]
    work = os.path.join(work_root, name)
    os.makedirs(work)
    print(f"=== {name} ===", flush=True)
    b1 = run_b1(root, b1_bin, os.path.join(work, "b1"), scen)
    b2 = run_b2(root, b2_bin, os.path.join(work, "b2"), scen)
    prev1 = prev2 = None
    for step_name, _ops, _span in scen["steps"]:
        f1, f2 = b1.get(step_name), b2.get(step_name)
        label = f"{name}:{step_name}"
        if f1 is None or f2 is None:
            check(False, label + " presents exist",
                  f"B1={f1 is not None} B2={f2 is not None}")
            prev1, prev2 = f1, f2
            continue
        d = rect_diff(f1, f2, QUICK)
        check(d == [] , label + " quick rect equal (unmasked)",
              f"diff={len(d)}" + (f" sample={d[:4]}" if d else ""))
        if step_name in scen["ui_steps"]:
            du = sum(len(rect_diff(f1, f2, r)) for r in UI)
            check(du == 0, label + " UI equal", f"ui_diff={du}")
        if step_name == "formal":
            # Formal link proof: the side panel must have changed
            # from explore on both sides (formal was entered).
            for side, prev, cur in (("B1", prev1, f1), ("B2", prev2, f2)):
                ds = len(rect_diff(cur, prev, SIDE)) if prev else -1
                check(ds > 0, label + f" {side} formal link (side changed)",
                      f"side_diff_vs_explore={ds}")
        prev1, prev2 = f1, f2
    if scen["save"]:
        p1 = os.path.join(work, "b1", "game", "SAVGAME1")
        p2 = os.path.join(work, "b2", "game", "SAVGAME1")
        if os.path.exists(p1) and os.path.exists(p2):
            f1, f2 = save_fields(p1), save_fields(p2)
            for k in ("flags", "pool", "assigned", "x", "y", "facing"):
                check(f1[k] == f2[k], f"{name} save {k} B1==B2",
                      f"B1={f1[k]} B2={f2[k]}")
            if name == "password":
                check(f1["quest3"] & 0x1000 and f2["quest3"] & 0x1000,
                      "password save B1+B2 quest3 bit12 (door open)",
                      f"B1={f1['quest3']:#x} B2={f2['quest3']:#x}")
        else:
            check(False, f"{name} save compare", f"b1={os.path.exists(p1)} b2={os.path.exists(p2)}")


def main(argv):
    ap = argparse.ArgumentParser(description="B1-C vs B2 quick-panel gate")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary (candidate)")
    ap.add_argument("--work", help="runs root (default build/runs/port-quickpane)")
    ap.add_argument("--only", action="append",
                    help="scenario name (repeatable; default all)")
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = os.path.abspath(args.b1) if args.b1 else os.path.join(
        root, "build/c/yt2game")
    b2_bin = os.path.abspath(args.b2) if args.b2 else os.path.join(
        root, "build/port/yt2p-play")
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"quickpane_compare: {label} missing: {path}")
    names = args.only or list(SCENARIOS)
    for n in names:
        if n not in SCENARIOS:
            raise SystemExit(f"quickpane_compare: unknown scenario {n}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-quickpane")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    print(f"B1 oracle: {b1_bin}\nB2 candidate: {b2_bin}", flush=True)
    for name in names:
        compare_scenario(root, b1_bin, b2_bin, run_dir, name)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: settled presents, quick rect (240,8,73,56) unmasked "
          "at explore/target/after/lore/formal checkpoints; UI regions "
          "on explore-class steps; menu-save flags/pool/assigned/pos "
          "where saved. Formal asserts quick rect + side-panel link "
          "only (spider anim phase not asserted).")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
