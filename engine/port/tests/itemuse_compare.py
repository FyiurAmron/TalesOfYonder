#!/usr/bin/env python3
"""Paired B1-C vs B2 gate for the fn_19B42 item-use branches.

Same doctored save, same semantic inputs per scenario, both sides:
  potions (heal/MP/cure, fn_1AFF2), scrolls 54/70 (fn_1AF47),
  spell item 680 dialog-32 LEARN + USE (fn_1DC94), second-row
  stat-leg item 21 (fn_1AEAE), broken-weapon repair picker
  item 529 (fn_1C64A), thrown potion 25 (fn_1AFF2 &1 target wait),
  Brown Potion temple exchange 28 (loc_1B124 + dialog 23), and
  toll equip/consume 8<->9 (fn_10B7E/fn_10AEE).

Entry is the pack right-press examine (loc_08A7A) in both games:
P opens the pack, a right-press on the pack cell dispatches
fn_19B42, picker confirms are F1/F3/F4, dialog rows are left clicks
at x250.  B1 (build/c/yt2game --link --input-script) is driven by
guest-tick events: 300-tick button holds for pack presses (the
link drops shorter presses no guest poll falls inside; the tick
phase after P is per-scenario, open_gap) and short-press trains
for dialog rows, per tests/sshot/b1.py.  B2 (yt2p-play folder
link) gets the same semantic events over INPUT.BIN.  After the
scenario both sides save through the in-game menu
(D/S/1/Return) and the resulting SAVGAME1 party fields are
compared field by field (volatile clock/ward/lamp countdowns
excluded; the spell-USE ward slot is asserted set), the settled
side-panel indices before the menu tail are compared, and the
scenario SFX are checked as a subsequence of each side's full
audio log.

The thrown-potion object's HP is not compared: the gate roll is
seeded from live time on both sides (B1 pinned DOS time does not
pin its PIT seed; B2 seeds at embark), so only the party consume
and the flight/hit SFX are deterministic.  The weapon scenario
uses repair 96 (tier 16, ax-base 0 band [0,100]) so the repaired
outcome is roll-independent.

    python3 engine/port/tests/itemuse_compare.py [--only a,b]
        [--b1 BIN] [--b2 BIN] [--work DIR]

Work defaults to build/runs/port-itemuse/<stamp>/; nothing is
ever deleted.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time

W, H = 320, 200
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
            raise SystemExit("itemuse_compare: repo root not found")
        cur = os.path.dirname(cur)


ROOT = find_root()
WORLD = open(os.path.join(ROOT, "_ref/orig-bin/YT2/WORLD.DAT"), "rb").read()


def def_weight(item_id):
    if item_id <= 699:
        off = 0x71138 + (item_id - 1) * 58
    else:
        off = 0x7AF96 + (item_id - 1 - 699) * 58
    return struct.unpack_from("<H", WORLD, off + 10)[0]


def put(data, off, v):
    struct.pack_into("<H", data, off, v)


def slot_base(roster_slot):
    return 0x1F4 + (roster_slot - 1) * 0x1F4


def pack_put(data, roster_slot, idx, item_id, count):
    """Doctor a pack cell and credit its weight like a real save."""
    b = slot_base(roster_slot)
    put(data, b + 0x11A + idx * 4, item_id)
    put(data, b + 0x11A + idx * 4 + 2, count)
    w = struct.unpack_from("<H", data, b + 0x118)[0]
    put(data, b + 0x118, w + def_weight(item_id))


def stage(game, data):
    os.makedirs(game, exist_ok=True)
    for name in ("WORLD.DAT", "PICTURES.VGA", "CH2.BAT"):
        shutil.copyfile(os.path.join(ROOT, "_ref/orig-bin/YT2", name),
                        os.path.join(game, name))
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(game, name), "wb").write(data)


def base_doctor(data):
    for i, s in enumerate((1, 6, 7, 8)):
        put(data, 0x1EC + i * 2, s)
    return data


# ---- save-field extraction -------------------------------------------------

def bcd4(raw):
    v = 0
    for b in raw:
        v = v * 100 + (b >> 4) * 10 + (b & 15)
    return v


def extract(data):
    u16 = lambda o: struct.unpack_from("<H", data, o)[0]
    out = {
        "transfer": u16(0x1A), "keyring": u16(0x22),
        "equip_counts": tuple(u16(o) for o in (0x26, 0x2A, 0x2C)),
        "gold": bcd4(data[0xB4:0xB8]), "ore": bcd4(data[0xB8:0xBC]),
        "nuore": bcd4(data[0xBC:0xC0]),
        "ward": tuple(u16(0x34 + i * 2) for i in range(6)),
        "pool": tuple((u16(0x11A + i * 4), u16(0x11A + i * 4 + 2))
                      for i in range(6)),
        "assigned": tuple(u16(0x1EC + i * 2) for i in range(4)),
        "pos": (u16(0x96), u16(0x98), u16(0x9A)),
    }
    for slot in (1, 6, 7, 8):
        b = slot_base(slot)
        p = f"s{slot}."
        out[p + "level"] = u16(b + 0x16)
        out[p + "status"] = u16(b + 0x1C)
        out[p + "hp"] = u16(b + 0x52)
        out[p + "mp"] = u16(b + 0x54)
        out[p + "maxhp"] = u16(b + 0x92)
        out[p + "maxmp"] = u16(b + 0x94)
        out[p + "str"] = u16(b + 0x3C)
        out[p + "str_max"] = u16(b + 0x7C)
        out[p + "carry"] = u16(b + 0x56)
        out[p + "carry_max"] = u16(b + 0x96)
        out[p + "chem"] = u16(b + 0x70)
        out[p + "repair"] = u16(b + 0x6A)
        out[p + "weight"] = u16(b + 0x118)
        out[p + "wear"] = tuple(u16(b + 0xBE + i * 2) for i in range(3))
        out[p + "xp"] = data[b + 0x18:b + 0x1C].hex()
        out[p + "spellbook0"] = u16(b + 0xCA)
        out[p + "pack"] = tuple((u16(b + 0x11A + i * 4),
                                  u16(b + 0x11A + i * 4 + 2)) for i in range(8))
    return out


VOLATILE = {"ward"}  # countdowns tick at live rate on both sides


# ---- B1 driver -------------------------------------------------------------

class B1Script:
    def __init__(self):
        self.lines = []
        self.tick = 2500
        self.tail_tick = None
        self.key(300, 0x01, 0x1B)
        self.key(600, 0x26, 0x4C)
        self.key(900, 0x02, 0x31)
        self.key(1200, 0x1C, 0x0D)
        self.lines.append("2000 abs 1 8\n")

    def key(self, tick, scan, asc):
        self.lines.append(f"{tick} key 0x{scan:02X} 0x{asc:02X}\n")

    def key_ev(self, scan, asc, gap=700):
        self.key(self.tick, scan, asc)
        self.tick += gap

    def click(self, x, y, button, train=3, gap=90):
        # One 300-tick hold per click: short presses are dropped
        # by the link whenever no guest poll falls inside the
        # press window (the tests/sshot/b1.py phase problem).
        # A long hold guarantees a poll sees the button down;
        # the release edge is ignored by the modal pickers, and
        # no repeat press can cancel an opened picker.
        self.lines.append(f"{self.tick} abs {x} {y}\n")
        self.lines.append(f"{self.tick + 10} button {button} 1\n")
        self.lines.append(f"{self.tick + 310} button {button} 0\n")
        self.tick += 700

    # semantic ops (shared vocabulary with the B2 driver)
    def open_pack(self):
        # Click shortly after P, while the pack loop is still in
        # its first paint iterations (present-rich phase; clicks
        # sampled in the settled idle loop are dropped).  The
        # exact tick phase is per-scenario (open_gap): B1's link
        # drops presses no guest poll falls inside, and which
        # phase lands depends on the pack contents painted.
        self.key_ev(0x19, 0x50, getattr(self, "open_gap", 200))

    def close_pack(self):
        self.key_ev(0x19, 0x50)

    def right_slot(self, idx):
        self.click(17 + idx * 18, 17, 2)

    def fkey(self, n):
        self.key_ev(0x3B + n - 1, 0x00)

    def dialog_click(self, y):
        # Short-press train (tests/sshot/b1.py clicks): dialog
        # row selection is edge-triggered and 300-tick holds land
        # unreliably here; presses after the dialog closes land
        # on the side panel, which both games ignore.
        for _ in range(6):
            self.lines.append(f"{self.tick} abs 250 {y}\n")
            self.lines.append(f"{self.tick + 10} button 0 1\n")
            self.lines.append(f"{self.tick + 13} button 0 0\n")
            self.tick += 60
        self.tick += 400

    def viewport_click(self, x, y):
        # single press: repeats would step the party after resolve
        self.click(x, y, 0, train=1, gap=90)

    def menu_save_tail(self):
        # Park the cursor outside the compared side panel first.
        self.lines.append(f"{self.tick} abs 1 8\n")
        self.tick += 300
        self.tail_tick = self.tick
        self.key_ev(0x20, 0x44, 400)   # D
        self.key_ev(0x1F, 0x53, 400)   # S
        self.key_ev(0x02, 0x31, 400)   # 1
        self.key_ev(0x1C, 0x0D, 400)
        self.key_ev(0x1C, 0x0D, 400)
        self.key_ev(0x01, 0x1B, 600)


def run_b1(work, data, build_script):
    game = os.path.join(work, "game")
    stage(game, data)
    present = os.path.join(work, "present")
    os.makedirs(present)
    script = B1Script()
    build_script(script)
    script.menu_save_tail()
    script_path = os.path.join(work, "script.txt")
    open(script_path, "w").write("".join(script.lines))
    audio = os.path.join(work, "audio.log")
    cmd = [os.path.join(ROOT, "build/c/yt2game"), "--game", game, "--link",
           "--ticks", str(script.tick + 1200), "--pin-dos-time", "0x1234",
           "--input-script", script_path, "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", audio]
    if B1_BIN:
        cmd[0] = B1_BIN
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=900, cwd=ROOT)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        return None, [], None
    m = re.search(r"ticks=(\d+) frames=(\d+) exited=(\d) code=(-?\d+)", out)
    if not m:
        print(out[-500:])
        return None, [], None
    samples = []
    if os.path.exists(audio):
        for line in open(audio, errors="replace"):
            p = line.split()
            if len(p) == 4 and p[0] == "P":
                samples.append(int(p[2], 16))
    # settled final frame before the menu tail
    settled = None
    logp = os.path.join(work, "present.log")
    if os.path.exists(logp) and script.tail_tick is not None:
        frames = []
        for line in open(logp):
            p = line.split()
            if len(p) >= 2:
                frames.append((int(p[0]), int(p[1])))
        cand = [f for f, t in frames if t < script.tail_tick]
        if cand:
            settled = open(os.path.join(present, "frame_%05d.idx" % cand[-1]),
                           "rb").read()
    save = None
    for name in ("SAVGAME1", "CURGAME"):
        p = os.path.join(game, name)
        if os.path.exists(p):
            blob = open(p, "rb").read()
            if blob != bytes(data):
                save = blob
                break
    return save, samples, settled


# ---- B2 driver -------------------------------------------------------------

class B2Driver:
    def __init__(self, game):
        self.game = game
        self.seq = [0]
        self.stream = None
        self.proc = None
        self.log_path = os.path.join(game, "live.log")
        self.snap_size = 0

    def _frame(self, fam, payload):
        h = struct.pack("<HBBBBII", 0x5954, 0, fam, 0, 0, self.seq[0],
                        len(payload))
        self.seq[0] += 1
        return h + payload

    def emit(self, *items):
        for fam, pay in items:
            body = self._frame(fam, pay)
            self.stream.write(struct.pack("<II", 1000 + self.seq[0], len(body)) + body)
        self.stream.flush()

    def key(self, scan, asc, pause=1.2):
        self.emit((3, bytes([0, 1, scan, asc])))
        time.sleep(pause)

    def click(self, x, y, button, pause=2.0):
        self.emit((3, bytes([3]) + struct.pack("<HH", x, y)))
        time.sleep(0.4)
        self.emit((3, bytes([2, button, 1])))
        time.sleep(0.05)
        self.emit((3, bytes([2, button, 0])))
        time.sleep(pause)

    def text(self):
        try:
            return open(self.log_path, errors="replace").read()
        except FileNotFoundError:
            return ""

    def wait(self, marker, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if marker in self.text():
                return True
            if self.proc.poll() is not None:
                return False
            time.sleep(0.1)
        return marker in self.text()

    # semantic ops
    def open_pack(self):
        self.key(0x19, 0x50, 1.5)

    def close_pack(self):
        self.key(0x19, 0x50, 1.5)

    def right_slot(self, idx):
        self.click(17 + idx * 18, 17, 2, 2.5)

    def fkey(self, n):
        self.key(0x3B + n - 1, 0x00, 2.5)

    def dialog_click(self, y):
        self.click(250, y, 0, 1.5)
        self.click(250, y, 0, 2.0)

    def viewport_click(self, x, y):
        self.click(x, y, 0, 3.0)

    def snapshot(self):
        # Park the cursor outside the compared side panel first.
        self.emit((3, bytes([3]) + struct.pack("<HH", 1, 8)))
        time.sleep(1.5)
        outp = os.path.join(self.game, "OUTPUT.BIN")
        self.snap_size = os.path.getsize(outp) if os.path.exists(outp) else 0
        time.sleep(0.5)

    def menu_save_tail(self):
        before = self.text().count("play: ingamemenu start")
        self.key(0x20, 0x44, 1.5)          # D
        end = time.time() + 25
        while time.time() < end and \
                self.text().count("play: ingamemenu start") <= before:
            time.sleep(0.1)
        time.sleep(1)
        self.key(0x1F, 0x53, 1.5)          # S
        self.key(0x02, 0x31, 1.5)          # 1
        self.key(0x1C, 0x0D, 1.5)
        self.key(0x1C, 0x0D, 1.5)
        before2 = self.text().count("play: ingamemenu done continue")
        end = time.time() + 25
        while time.time() < end and \
                self.text().count("play: ingamemenu done continue") <= before2:
            time.sleep(0.1)


def decode_last_present(path, limit=None):
    sys.path.insert(0, os.path.join(ROOT, "tools/stream"))
    import replay
    if limit is not None:
        data = open(path, "rb").read()[:limit]
        tmp = path + ".snap"
        open(tmp, "wb").write(data)
        path = tmp
    fb, pal, last = bytearray(W * H), bytearray(768), None
    vw, vh = W, H
    try:
        records = replay.read_records(path)[0]
    except SystemExit:
        return None
    for family, codec, _seq, body in records:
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
                    last = bytes(fb)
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


def run_b2(work, data, build_script):
    game = os.path.join(work, "game")
    stage(game, data)
    # B2 vanilla boot reads SAVGAME1 through the menu; CURGAME is
    # written fresh by the boot, so drop the staged copy like
    # tests/sshot/b2.py does.
    os.remove(os.path.join(game, "CURGAME"))
    drv = B2Driver(game)
    env = {k: v for k, v in os.environ.items()
           if k not in ("YT2_MODE", "SOUND", "BLASTER")}
    if "YT2_MODE" in env:
        del env["YT2_MODE"]
    log = open(drv.log_path, "w")
    drv.proc = subprocess.Popen(
        ["stdbuf", "-o0", "-e0", B2_BIN, game, "--tick-ms", "5"],
        stdout=log, stderr=subprocess.STDOUT, env=env, cwd=ROOT)
    ok = True
    try:
        if not drv.wait("play: intro start", 30):
            print(drv.text()[-1500:])
            return None, [], None
        drv.stream = open(os.path.join(game, "INPUT.BIN"), "wb")
        drv.stream.write(struct.pack("<4sHHIB3x", b"YT2B", 1, 16, 1193182, 1))
        drv.stream.flush()
        drv.emit((5, bytes([0, 1, 0])), (5, bytes([4])))
        time.sleep(1)
        for _ in range(30):
            drv.key(0x01, 0x1B, 0.5)
            drv.key(0x1E, 0x41, 0.5)
            if "play: roster start" in drv.text():
                break
        else:
            return None, [], None
        time.sleep(2)
        for scan, asc in ((0x07, 0x36), (0x08, 0x37), (0x09, 0x38)):
            drv.key(scan, asc, 1.0)
        for _ in range(4):
            drv.key(0x20, 0x44, 2.0)
            if drv.text().count("play: roster start") <= \
                    drv.text().count("play: roster done party"):
                break
        if not drv.wait("play: roster done", 20):
            return None, [], None
        for _ in range(3):
            before = drv.text().count("play: ingamemenu start")
            drv.key(0x12, 0x45, 0.5)
            end = time.time() + 25
            while time.time() < end and \
                    drv.text().count("play: ingamemenu start") <= before:
                time.sleep(0.1)
            if drv.text().count("play: ingamemenu start") > before:
                break
        else:
            return None, [], None
        drv.key(0x26, 0x4C, 2.0)       # L
        drv.key(0x02, 0x31, 2.0)       # slot 1
        drv.key(0x1C, 0x0D, 1.0)       # Return
        if not drv.wait("play: explore start", 40):
            return None, [], None
        time.sleep(2)
        drv.click(1, 8, 0, 1.0)
        build_script(drv)
        drv.snapshot()
        settled = decode_last_present(os.path.join(game, "OUTPUT.BIN"),
                                      drv.snap_size)
        drv.menu_save_tail()
        time.sleep(2)
    finally:
        if drv.stream:
            drv.stream.close()
        if drv.proc.poll() is None:
            drv.proc.terminate()
            try:
                drv.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                drv.proc.kill()
        log.close()
    samples = [int(m) for m in re.findall(r"sfx (\d+)", drv.text())]
    save = None
    for name in ("SAVGAME1", "CURGAME"):
        p = os.path.join(game, name)
        if os.path.exists(p):
            blob = open(p, "rb").read()
            if blob != bytes(data):
                save = blob
                break
    return save, samples, settled


# ---- scenarios -------------------------------------------------------------

def sc_potion(drv):
    drv.open_pack(); drv.right_slot(0); drv.fkey(1)
    drv.right_slot(1); drv.fkey(1)
    drv.right_slot(2); drv.fkey(1)
    drv.close_pack()


def sc_scroll(drv):
    drv.open_gap = 700
    drv.open_pack(); drv.right_slot(0); drv.fkey(1)
    drv.right_slot(1); drv.fkey(4)
    drv.close_pack()


def sc_spell_learn(drv):
    drv.open_pack(); drv.right_slot(0); drv.dialog_click(134); drv.fkey(3)


def sc_spell_use(drv):
    drv.open_pack(); drv.right_slot(0); drv.dialog_click(122)


def sc_statleg(drv):
    drv.open_pack(); drv.right_slot(0); drv.fkey(1); drv.close_pack()


def sc_weapon(drv):
    drv.open_pack(); drv.right_slot(0); drv.fkey(1); drv.close_pack()


def sc_thrown(drv):
    drv.open_pack(); drv.right_slot(0); drv.viewport_click(120, 80)


def sc_brown(drv):
    drv.open_pack(); drv.right_slot(0); drv.fkey(1)
    drv.dialog_click(122); drv.close_pack()


def sc_toll(drv):
    drv.open_pack(); drv.right_slot(0)
    drv.open_pack(); drv.right_slot(0)


def doctor_potion(data):
    b = slot_base(1)
    put(data, b + 0x52, 4); put(data, b + 0x92, 40)
    put(data, b + 0x54, 2); put(data, b + 0x94, 20)
    put(data, b + 0x1C, struct.unpack_from("<H", data, b + 0x1C)[0] | 0x8000)
    pack_put(data, 1, 0, 18, 1)
    pack_put(data, 1, 1, 29, 1)
    pack_put(data, 1, 2, 24, 1)
    return data


def doctor_scroll(data):
    b1 = slot_base(1)
    put(data, b1 + 0x52, 4); put(data, b1 + 0x92, 40)
    put(data, b1 + 0x54, 5); put(data, b1 + 0x94, 20)
    b8 = slot_base(8)
    put(data, b8 + 0x54, 0); put(data, b8 + 0x94, 20)
    pack_put(data, 1, 0, 54, 1)
    pack_put(data, 1, 1, 70, 1)
    return data


def doctor_spell_learn(data):
    # LEARN target: DIANA (assigned[2], fixture status 0x20 meets
    # spell 6's w9a&3F status gate; level doctored to 5 >= req 3).
    # CONAN's status bit 4 is cleared by B1 on load, which would
    # grey him out in B1's learn picker.
    put(data, slot_base(7) + 0x16, 5)
    pack_put(data, 1, 0, 680, 1)
    return data


def doctor_spell_use(data):
    b = slot_base(1)
    put(data, b + 0x54, 50); put(data, b + 0x94, 50)
    pack_put(data, 1, 0, 680, 1)
    return data


def doctor_statleg(data):
    pack_put(data, 1, 0, 21, 1)
    return data


def doctor_weapon(data):
    b = slot_base(1)
    put(data, b + 0x6A, 96); put(data, b + 0xAA, 96)
    pack_put(data, 1, 0, 529, 412)
    return data


def doctor_thrown(data):
    for slot in (1, 6, 7, 8):
        b = slot_base(slot)
        put(data, b + 0x52, 100); put(data, b + 0x92, 100)
    pack_put(data, 1, 0, 25, 1)
    return data


def doctor_brown(data):
    b = slot_base(1)
    put(data, b + 0x70, 100); put(data, b + 0xB0, 100)
    data[0xB8:0xBC] = bytes([0, 0, 0, 0x50])
    data[0xBC:0xC0] = bytes([0, 0, 0, 0])
    pack_put(data, 1, 0, 28, 1)
    return data


def doctor_toll(data):
    # Count 3: the lit slot's count word is the burn timer
    # (sub_0FFD5 decrements it per timer tick), one candle burns
    # out before the consume click lands at live pace on B2.
    pack_put(data, 1, 0, 8, 3)
    return data


EMPTY_PACK = ((0, 0),) * 8
SCENARIOS = [
    # name, base, doctor, steps, expected fields, sfx subsequence
    ("potion", "m5", doctor_potion, sc_potion,
     {"s1.hp": 14, "s1.mp": 12, "s1.status": 0, "s1.weight": 19,
      "s1.pack": ((0, 0), (0, 0), (0, 0)) + ((0, 0),) * 5}, []),
    ("scroll", "m5", doctor_scroll, sc_scroll,
     {"s1.hp": 10, "s1.mp": 5, "s1.weight": 19, "s8.mp": 2, "s8.hp": 12,
      "s1.pack": EMPTY_PACK[:1] + ((0, 0),) * 7}, []),
    ("spell-learn", "m5", doctor_spell_learn, sc_spell_learn,
     {"s7.spellbook0": 0xA400, "s1.weight": 19, "s1.pack": EMPTY_PACK}, [1]),
    ("spell-use", "m5", doctor_spell_use, sc_spell_use,
     {"s1.mp": 50, "s1.weight": 19, "s1.pack": EMPTY_PACK}, [1]),
    ("statleg", "m5", doctor_statleg, sc_statleg,
     {"s1.str": 60, "s1.carry": 600, "s1.weight": 19,
      "s1.pack": EMPTY_PACK}, []),
    ("weapon", "m5", doctor_weapon, sc_weapon,
     {"s1.repair": 96, "s1.weight": 30,
      "s1.pack": ((412, 0),) + ((0, 0),) * 7}, [7]),
    ("thrown", "spider", doctor_thrown, sc_thrown,
     {"s1.hp": 100, "s1.weight": 19, "s1.pack": EMPTY_PACK}, [1, 30]),
    ("brown", "m5", doctor_brown, sc_brown,
     {"ore": 0, "nuore": 12, "s1.weight": 19, "s1.pack": EMPTY_PACK}, [7]),
    ("toll", "m5", doctor_toll, sc_toll,
     {"s1.weight": 25, "equip_counts": (0, 0, 0),
      "s1.pack": ((8, 3),) + ((0, 0),) * 7}, [9]),
]

# fix scroll expected pack (both cells consumed)
SCENARIOS[1] = SCENARIOS[1][:4] + ({
    "s1.hp": 10, "s1.mp": 5, "s1.weight": 19, "s8.mp": 2, "s8.hp": 12,
    "s1.pack": EMPTY_PACK}, SCENARIOS[1][5])

SIDE_RECT = (240, 96, 72, 48)


def rect_bytes(fb, rect):
    x0, y0, w, h = rect
    return b"".join(fb[y * W + x0:y * W + x0 + w] for y in range(y0, y0 + h))


def subseq(needle, haystack):
    it = iter(haystack)
    return all(any(x == y for y in it) for x in needle)


B1_BIN = None
B2_BIN = None


def main(argv):
    global B1_BIN, B2_BIN
    ap = argparse.ArgumentParser(description="B1-C vs B2 fn_19B42 item-use gate")
    ap.add_argument("--only", help="comma-separated scenario names")
    ap.add_argument("--b1", help="B1-C yt2game binary")
    ap.add_argument("--b2", help="B2 yt2p-play binary")
    ap.add_argument("--work", help="runs root (default build/runs/port-itemuse)")
    args = ap.parse_args(argv)
    B1_BIN = os.path.abspath(args.b1) if args.b1 else \
        os.path.join(ROOT, "build/c/yt2game")
    B2_BIN = os.path.abspath(args.b2) if args.b2 else \
        os.path.join(ROOT, "build/port/yt2p-play")
    for label, path in (("B1-C", B1_BIN), ("B2", B2_BIN)):
        if not os.path.exists(path):
            raise SystemExit(f"itemuse_compare: {label} binary missing: {path}")
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(ROOT, "build/runs/port-itemuse")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    bases = {
        "m5": open(os.path.join(ROOT, "tests/data/m5-room-curgame"), "rb").read(),
        "spider": open(os.path.join(ROOT, "tests/port-combat/spider.sav"),
                       "rb").read(),
    }
    only = args.only.split(",") if args.only else None
    for name, base, doctor, steps, expected, sfx_want in SCENARIOS:
        if only and name not in only:
            continue
        print(f"=== scenario {name} ===", flush=True)
        data = doctor(base_doctor(bytearray(bases[base])))
        if base == "spider":
            pass  # assigned already [1,6,7,8] in spider.sav
        work1 = os.path.join(run_dir, name, "b1")
        work2 = os.path.join(run_dir, name, "b2")
        os.makedirs(work1); os.makedirs(work2)
        save1, sfx1, frame1 = run_b1(work1, data, steps)
        save2, sfx2, frame2 = run_b2(work2, data, steps)
        if save1 is None or save2 is None:
            check(False, f"{name}: both sides produced a saved game",
                  f"B1={'ok' if save1 else 'missing'} B2={'ok' if save2 else 'missing'}")
            continue
        f1, f2 = extract(save1), extract(save2)
        if name == "toll":
            # Pack counts on lit timer slots are burn timers ticking
            # at live rate on both sides; compare ids only.
            for f in (f1, f2):
                for k in list(f):
                    if k.endswith(".pack"):
                        f[k] = tuple(i for i, _c in f[k])
            expected = {k: (tuple(i for i, _c in v)
                            if k.endswith(".pack") else v)
                        for k, v in expected.items()}
        diffs = []
        for k in sorted(set(f1) | set(f2)):
            if k in VOLATILE:
                continue
            if name == "thrown" and (k in ("gold", "ore", "nuore") or
                                     k.endswith(".xp")):
                # Kill credit (XP split, loot BCDs) hinges on the
                # gate roll, seeded from live time on both sides:
                # B1 may kill where B2 misses.  Consume + flight
                # are the deterministic thrown effects.
                continue
            if f1.get(k) != f2.get(k):
                diffs.append(f"{k}: B1={f1.get(k)!r} B2={f2.get(k)!r}")
        check(not diffs, f"{name}: save fields B1==B2",
              "; ".join(diffs[:12]) if diffs else "all compared fields equal")
        bad = [f"{k}: want {v!r} B1={f1.get(k)!r} B2={f2.get(k)!r}"
               for k, v in expected.items()
               if f1.get(k) != v or f2.get(k) != v]
        check(not bad, f"{name}: expected field values",
              "; ".join(bad[:8]) if bad else "all expected values hold")
        if name == "spell-learn":
            check(f1["s7.spellbook0"] & 0x0400 and
                  f2["s7.spellbook0"] & 0x0400,
                  "spell-learn: LEARN spellbook bit 0x0400 both sides",
                  f"B1={f1['s7.spellbook0']:04X} B2={f2['s7.spellbook0']:04X}")
        if name == "spell-use":
            # Ward countdown ticks at live rate on both sides;
            # assert set-and-not-expired (<=15, >0), not exact ticks.
            check(0 < f1["ward"][2] <= 15 and 0 < f2["ward"][2] <= 15,
                  "spell-use: USE ward timer 3 set both sides",
                  f"B1={f1['ward']} B2={f2['ward']}")
        if sfx_want:
            check(subseq(sfx_want, sfx1), f"{name}: B1 SFX subsequence {sfx_want}",
                  f"seen={sfx1[:24]}")
            check(subseq(sfx_want, sfx2), f"{name}: B2 SFX subsequence {sfx_want}",
                  f"seen={sfx2[:24]}")
        if name == "thrown":
            print("NOTE thrown: settled side-panel not compared "
                  "(kill-award text hinges on the live-seed gate roll)",
                  flush=True)
        elif frame1 is not None and frame2 is not None:
            d = sum(1 for a, b in zip(rect_bytes(frame1, SIDE_RECT),
                                      rect_bytes(frame2, SIDE_RECT)) if a != b)
            check(d == 0, f"{name}: settled side-panel indices",
                  f"diffpixels={d}")
        else:
            check(False, f"{name}: settled frames captured",
                  f"B1={'ok' if frame1 is not None else 'none'} "
                  f"B2={'ok' if frame2 is not None else 'none'}")
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    print("Scope: fn_19B42 potion/scroll/spell-item/stat-leg/weapon/"
          "thrown/Brown/toll branches via pack right-press, F-key "
          "pickers and dialog rows; save fields, side-panel settled "
          "indices and SFX subsequences compared. Thrown object HP "
          "and kill credit excluded (live RNG seeds); ward/lamp "
          "countdowns asserted set, not exact ticks (live rate).")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
