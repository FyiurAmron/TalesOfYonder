#!/usr/bin/env python3
"""Paired executable-B1 vs B2 formal-combat edge gate (scratch, detached).

Fresh B1 quiescent goldens: native build/c/yt2game (--link,
--input-script tick keys at 800-tick spacing, --pin-dos-time
0x1234, --present-dir/log, --audio-log, --dump) from the doctored
spider-staging save (tests/port-combat/spider.sav).  Per-action
B1 snapshot = last distinct present before the next key tick;
SFX windows split by key tick (audio-log P-lines, tick = high
word of the stamp).  NOTE: yt2game's SBFMDRV emulation drops
most samples at host speed, so B1 SFX gate as subsequence-only
(the DOSBox-derived tests/port-combat goldens pin exact SFX on
the shared path).

Monster identity: B1 restores the staged spider from the
CURGAME-embedded record (spider.sav file offset 0xFE05), while
B2 spawns from the WORLD def and transplants the setup record.
Both records and the staged WORLD def are patched identically
per scenario, so both engines fight the same monster.

B2: build/port/yt2p-combat over the same doctored save and staged
WORLD, setup-text transplanting a fresh-B1 slot0 record (dump at
tick 1799 on this route, recorded below), seed=0 (B1's v_F7AC is
still 0 at the first scenario key on this route, so B1's first
roll seeds from DOS-time 0x1234 exactly like B2's create_rand
with seed 0 and time_word 0x1234; the fumble scenario uses
seed/pin 4 on both sides), render bytes from the same dump.
Damage margins are doctored >=55 so scale outcomes are
seed-insensitive; remaining rolls (queue pick, save rolls) are
part of what the pairing checks.

Comparison per action: masked video hash (sky band, embark
icon, cursor rect on steps 1-5, portrait border frame, spider
anim unions, and formal panel blocks masked per the
port-combat precedent with panel diffs reported; panel-mid
masked only where scenario-flagged), palette entries 0-207
(208-255 rotate, reported only), B1-logged SFX subsequence,
and final live bytes: B2 state.txt gear/member/purse lines vs
B1 final dgroup.bin roster slots (name-located; block base
0x944F, purse at +0xB4) and the spider record (name-located).

Scenarios:
  tank-equip  fx_base=1 (0x600 equipment leg) on a tanked spider:
              enemy turns exercise the equip arm.  KNOWN B1/B2
              divergence printed per slot (carried weight and
              the portrait icon): with monster plain staging
              (status 0), B1 leaves name/carried/HP untouched
              and blits no icon, while B2's sub_08253 strip
              zeroes the name word, drains carried by def+10,
              and blits the def icon.  The shipped event
              staging (cell-drain kind 2, status=kind offsets)
              is unchanged and covered by prior gates; this
              synthetic monster staging is not shipped-reachable.
  award-xp0   loot XP=0 with gold/nuore nonzero, ore=0: the
              fn_1345B XP gate and BCD-gated panel rows/purse.
  wipe        deterministic 40-damage enemy turns vs 30-HP
              members who always miss: death screen parity
              (the 0x70 menu + load leg runs tool_play-side;
              see wipe_play evidence in the session report).
  bolt        explore cast of spell 24 (SHRAPNEL, flags2 AoE):
              solver + sub_1DA62 second application with resist
              halving, MP/ore/nuore legs.
  cancel-esc  chest prompt cancel via ESC (port-cancel pins N).
  stat-leg    fx_base=20 (0x180 stat arm): status-mask clear
              observable on the hit member, HP untouched.
  fumble      monster group 0x400 (equipment[2] fumble arm) with
              fx_special=1 and seed/pin 4: special roll lands on
              the first monster turn with survival save 0.
  dot         POISON ARROW (spell 16) sets spider step=6 /
              cooldown=4 via the solver status path; formal
              monster turns tick it (fn_12FF7).

    python3 engine/port/tests/formal_compare.py [--only NAME]...
        [--b1 BIN] [--b2 BIN] [--work DIR]

Timeouts are failures, never passes.  Work defaults to a fresh
unique subdir of build/runs/port-formal; nothing is deleted.
"""

import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys

W, H = 320, 200
FAILURES = []

# Fresh-B1 tick-1799 dump (load route ESC@300 L@600 1@900 Ret@1200,
# pin-dos-time 0x1234): slot0 record and render bytes at the first
# scenario key (tick 2000; seed word still 0 there).
SLOT0_HEX = (
    "0a00a1002100903b23000a000100000008000000000000000000000000000000"
    "0000000000000000000000000000000000005350494445522020202020200020"
    "2020202020202020202020001e00090008000200430036000900050020002000"
    "0000000000000000490038000200000000000000000000000000000000000000"
    "00350000000100000001000000250000000019c00001008000000000")
RENDER = dict(origin_x=122, origin_y=9, sky=297, sky_step=3,
              sky_left=13, r9469=0, rotation_phase=2, speed_left=3,
              explore_flags=41984, shade_scene=441)

SCENARIOS = {}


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
            raise SystemExit("formal_compare: repo root not found")
        cur = os.path.dirname(cur)


def bcd_bytes(value):
    pairs = [(value // 10 ** 6) % 100, (value // 10 ** 4) % 100,
             (value // 100) % 100, value % 100]
    return bytes(((p // 10) << 4) | (p % 10) for p in pairs)


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def put16(data, off, value):
    struct.pack_into("<H", data, off, value & 0xFFFF)


def roster_base(slot):
    return 0x1F4 + (slot - 1) * 0x1F4


def patch_member(data, slot, hp=None, mp=None, absorption=None,
                 proj_acc=None, proj_dmg=None, battle_acc=None,
                 battle_dmg=None, casting=None, spellbook1=None,
                 wear_melee=None):
    b = roster_base(slot)
    if hp is not None:
        put16(data, b + 0x52, hp); put16(data, b + 0x92, hp)
    if mp is not None:
        put16(data, b + 0x54, mp); put16(data, b + 0x94, mp)
    if absorption is not None:
        put16(data, b + 0x50, absorption); put16(data, b + 0x90, absorption)
    if proj_acc is not None:
        put16(data, b + 0x48, proj_acc); put16(data, b + 0x88, proj_acc)
    if proj_dmg is not None:
        put16(data, b + 0x4A, proj_dmg); put16(data, b + 0x8A, proj_dmg)
    if battle_acc is not None:
        put16(data, b + 0x4C, battle_acc); put16(data, b + 0x8C, battle_acc)
    if battle_dmg is not None:
        put16(data, b + 0x4E, battle_dmg); put16(data, b + 0x8E, battle_dmg)
    if casting is not None:
        put16(data, b + 0x62, casting); put16(data, b + 0xA2, casting)
    if spellbook1 is not None:
        put16(data, b + 0xCA + 2, spellbook1)
    if wear_melee is not None:
        put16(data, b + 0xBE + 2, wear_melee)


# Spider def (WORLD 0x1A792A + 37*106) and record (+0x32) offsets.
DEF_OFF = dict(hp_max=0x1E, power=0x20, attack_base=0x22, initiative=0x24,
               defense=0x26, attack_mult=0x28, sfx_hit=0x2A, sfx_miss=0x2C,
               missile_sfx=0x30, missile_atk=0x32, missile_dmg=0x34,
               fx_base=0x3A, fx_special=0x3C, missile_fx=0x3E,
               fx_off=0x5C, fx_cap=0x5E, group=0x60, cull=0x62,
               vuln_status=0x64, vuln_resist=0x66)
REC_OFF = dict(hp=0x10, hp_max=0x50, power=0x52, attack_base=0x54,
               initiative=0x56, defense=0x58, attack_mult=0x5A,
               sfx_hit=0x5C, sfx_miss=0x5E, fx_base=0x6C,
               fx_special=0x6E, fx_off=0x8E,
               fx_cap=0x90, group=0x92, cull=0x94, vuln_status=0x96,
               vuln_resist=0x98)


def stage_world(root, path, patches, loot=None):
    world = bytearray(open(os.path.join(
        root, "_ref/orig-bin/YT2/WORLD.DAT"), "rb").read())
    spo = 0x1A792A + 37 * 106
    for name, value in patches.items():
        put16(world, spo + DEF_OFF[name], value)
    if loot is not None:
        gold, nuore, ore, xp = loot
        at = spo + 0x4C
        world[at:at + 4] = bcd_bytes(gold)
        world[at + 4:at + 8] = bcd_bytes(nuore)
        world[at + 8:at + 12] = bcd_bytes(ore)
        world[at + 12:at + 16] = bcd_bytes(xp)
    open(path, "wb").write(world)
    return world


def patched_slot0(patches, loot=None, hp=None):
    rec = bytearray(bytes.fromhex(SLOT0_HEX))
    for name, value in patches.items():
        off = REC_OFF.get(name)
        if off is not None:
            put16(rec, off, value)
    if hp is not None:
        put16(rec, 0x10, hp)
    if loot is not None:
        gold, nuore, ore, xp = loot
        rec[0x7E:0x82] = bcd_bytes(gold)
        rec[0x82:0x86] = bcd_bytes(nuore)
        rec[0x86:0x8A] = bcd_bytes(ore)
        rec[0x8A:0x8E] = bcd_bytes(xp)
    return bytes(rec).hex()


def stage_save(root, path, scenario):
    data = bytearray(open(os.path.join(
        root, "tests/port-combat/spider.sav"), "rb").read())
    scenario["save_patch"](data)
    # B1 restores the staged spider from the CURGAME-embedded
    # record (file offset 0xFE05), not from the WORLD def spawn
    # B2 uses; patch the stored record identically (record
    # offsets) so both engines fight the same monster.
    rec = 0xFE05
    for name, value in scenario["def_patches"].items():
        off = REC_OFF.get(name)
        if off is not None:
            put16(data, rec + off, value)
    if scenario.get("rec_hp") is not None:
        put16(data, rec + 0x10, scenario["rec_hp"])
    if scenario.get("loot") is not None:
        gold, nuore, ore, xp = scenario["loot"]
        data[rec + 0x7E:rec + 0x82] = bcd_bytes(gold)
        data[rec + 0x82:rec + 0x86] = bcd_bytes(nuore)
        data[rec + 0x86:rec + 0x8A] = bcd_bytes(ore)
        data[rec + 0x8A:rec + 0x8E] = bcd_bytes(xp)
    for name in ("SAVGAME1", "CURGAME"):
        open(os.path.join(path, name), "wb").write(data)
    return data


# ------------------------------------------------------------ B1 run

KEYS = {
    "S": (0x1F, 0x53), "A": (0x1E, 0x41), "C": (0x2E, 0x43),
    "SPACE": (0x39, 0x20), "ESC": (0x01, 0x1B), "UP": (0x48, 0x00),
    "L": (0x26, 0x4C), "1": (0x02, 0x31), "RET": (0x1C, 0x0D),
}
BOOT = [(300, "ESC"), (600, "L"), (900, "1"), (1200, "RET")]
FIRST_TICK = 2000
SPACING = 800


def run_b1(root, binary, work, scenario):
    game = os.path.join(work, "game")
    present = os.path.join(work, "present")
    dump = os.path.join(work, "dump")
    for d in (game, present, dump):
        os.makedirs(d, exist_ok=True)
    ref = os.path.join(root, "_ref/orig-bin/YT2")
    shutil.copyfile(scenario["world_path"],
                    os.path.join(game, "WORLD.DAT"))
    shutil.copyfile(os.path.join(ref, "PICTURES.VGA"),
                    os.path.join(game, "PICTURES.VGA"))
    stage_save(root, game, scenario)
    lines = ["1800 abs 115 162\n"]
    for tick, name in BOOT:
        scan, asc = KEYS[name]
        lines.append(f"{tick} key 0x{scan:02X} 0x{asc:02X}\n")
    key_ticks = []
    for i, name in enumerate(scenario["keys"]):
        tick = FIRST_TICK + i * SPACING
        scan, asc = KEYS[name]
        lines.append(f"{tick} key 0x{scan:02X} 0x{asc:02X}\n")
        key_ticks.append(tick)
    script = os.path.join(work, "script.txt")
    open(script, "w").write("".join(lines))
    end_tick = key_ticks[-1] + 900
    cmd = [binary, "--game", game, "--link", "--input-script", script,
           "--present-dir", present,
           "--present-log", os.path.join(work, "present.log"),
           "--audio-log", os.path.join(work, "audio.log"),
           "--pin-dos-time", str(scenario.get("pin", 4660)),
           "--ticks", str(end_tick), "--dump", dump]
    print("B1-C:", " ".join(cmd), flush=True)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=1200, cwd=root)
        out = proc.stdout + proc.stderr
    except subprocess.TimeoutExpired:
        check(False, f"{scenario['name']} B1 run", "timeout")
        return None
    m = re.search(r"ticks=(\d+) frames=(\d+)", out)
    if not m:
        check(False, f"{scenario['name']} B1 run", out[-200:])
        return None
    frames = []
    for line in open(os.path.join(work, "present.log")):
        parts = line.split()
        if len(parts) == 4:
            frames.append((int(parts[0]), int(parts[1])))
    sfx = []
    alog = os.path.join(work, "audio.log")
    if os.path.exists(alog):
        for line in open(alog, errors="replace"):
            parts = line.split()
            if len(parts) == 4 and parts[0] == "P":
                sfx.append((int(parts[1], 16) >> 16, int(parts[2], 16)))
    return dict(work=work, present=present, dump=dump, frames=frames,
                sfx=sfx, key_ticks=key_ticks, end_tick=end_tick)


def b1_snapshot(b1, tick):
    """Last distinct present with tick < given tick."""
    chosen = None
    for index, t in b1["frames"]:
        if t < tick:
            chosen = index
        else:
            break
    if chosen is None:
        return None
    fb = open(os.path.join(b1["present"],
                           f"frame_{chosen:05d}.idx"), "rb").read()
    pal = open(os.path.join(b1["present"],
                            f"frame_{chosen:05d}.pal"), "rb").read()
    return chosen, fb, pal


def b1_window_frames(b1, lo, hi):
    out = []
    for index, t in b1["frames"]:
        if lo < t < hi:
            fb = open(os.path.join(b1["present"],
                                   f"frame_{index:05d}.idx"), "rb").read()
            out.append((index, t, fb))
    return out


# ------------------------------------------------------------ B2 run

def run_b2(root, binary, work, scenario):
    os.makedirs(work, exist_ok=True)
    matrix = os.path.join(work, "matrix")
    save = os.path.join(work, "save.sav")
    data = bytearray(open(os.path.join(
        root, "tests/port-combat/spider.sav"), "rb").read())
    scenario["save_patch"](data)
    open(save, "wb").write(data)
    setup = os.path.join(work, "setup.txt")
    slot0 = patched_slot0(scenario["def_patches"],
                          scenario.get("loot"), scenario.get("rec_hp"))
    lines = ["slot0=" + slot0]
    lines.append("seed=%d" % scenario.get("seed", 0))
    lines.append("f5062=0")
    lines.append("f5064=1")
    for key in ("origin_x", "origin_y", "sky", "sky_step", "sky_left",
                "r9469", "rotation_phase", "speed_left", "explore_flags",
                "shade_scene"):
        lines.append(f"{key}={RENDER[key]}")
    lines.append(f"gold={bytes(data[0xB4:0xB8]).hex()}")
    lines.append(f"ore={bytes(data[0xB8:0xBC]).hex()}")
    lines.append(f"nuore={bytes(data[0xBC:0xC0]).hex()}")
    lines.append("messages=4")
    lines.append("instance_next=2")
    lines.append("mouse=115,162")
    open(setup, "w").write("\n".join(lines) + "\n")
    script = os.path.join(work, "script-b2.txt")
    smap = {"S": "S", "A": "A", "C": "C", "SPACE": " ", "UP": "F"}
    script_lines = []
    for name in scenario["keys"]:
        if name == "ESC":
            script_lines.append("\x1b")
        else:
            script_lines.append(smap[name])
    open(script, "w").write("\n".join(script_lines) + "\n")
    pframes = os.path.join(work, "pframes")
    cmd = [binary, save,
           os.path.join(root, "_ref/orig-bin/YT2/PICTURES.VGA"),
           scenario["world_path"], matrix,
           "--setup-text", setup, "--script", script,
           "--present-frames", pframes]
    print("B2:", " ".join(cmd), flush=True)
    proc = subprocess.run(cmd, capture_output=True, text=True,
                          timeout=600, cwd=root)
    if proc.returncode != 0:
        check(False, f"{scenario['name']} B2 run",
              proc.stdout[-200:] + proc.stderr[-200:])
        return None
    steps = []
    for name in sorted(os.listdir(matrix)):
        if name.startswith("A") and name[1:3].isdigit() and \
                name != "A00-setup":
            d = os.path.join(matrix, name)
            state = {}
            for line in open(os.path.join(d, "state.txt")):
                line = line.strip()
                if not line:
                    continue
                if line.startswith("frames="):
                    for part in line.split():
                        k, _, v = part.partition("=")
                        state[k] = v
                elif " " in line and "=" not in line.split(" ")[0]:
                    head, _, rest = line.partition(" ")
                    state[head] = dict(p.split("=", 1)
                                       for p in rest.split()
                                       if "=" in p)
                elif "=" in line:
                    k, _, v = line.partition("=")
                    state[k.strip()] = v.strip()
            steps.append(dict(dir=d, name=name, state=state,
                              video=open(os.path.join(d, "video.bin"),
                                         "rb").read(),
                              palette=open(os.path.join(
                                  d, "palette.bin"), "rb").read(),
                              sfx=[int(x) for x in open(
                                  os.path.join(d, "sfx.txt"))
                                  if x.strip()]))
    steps.sort(key=lambda s: s["name"])
    a00 = os.path.join(matrix, "A00-setup")
    return dict(work=work, steps=steps, pframes=pframes,
                a00_video=open(os.path.join(a00, "video.bin"), "rb").read(),
                a00_frames=int([l for l in open(os.path.join(
                    a00, "state.txt")) if l.startswith("frames=")
                ][0].split()[0].split("=")[1]))


# ------------------------------------------------------------ compare

def masked(video, step, scenario=None):
    v = bytearray(video)
    for y in range(0, 28):            # sky band (idle phase)
        for x in range(0, 236):
            v[y * W + x] = 0
    for y in range(160, 181):         # embark icon (room slice)
        for x in range(104, 125):
            v[y * W + x] = 0
    if step < 5:                      # B2 dump cursor starts step 6
        for y in range(162, 179):
            for x in range(115, 132):
                v[y * W + x] = 0
    # Portrait border frame (current-member highlight phase):
    # outer band rows plus each portrait box frame (fn_16044
    # highlight rects at room_portraits first boxes).
    for y in (160, 161, 198, 199):
        for x in range(0, 236):
            v[y * W + x] = 0
    for y in range(160, 200):
        for x in range(230, 236):
            v[y * W + x] = 0
    for bx0, bx1 in ((8, 39), (66, 96), (124, 154), (182, 212)):
        for y in range(148, 180):
            for x in (bx0, bx0 + 1, bx1 - 1, bx1):
                v[y * W + x] = 0
        for y in (148, 149, 178, 179):
            for x in range(bx0, bx1 + 1):
                v[y * W + x] = 0
    if step == 0:
        for y in range(35, 141):      # explore spider anim union
            for x in range(30, 211):
                v[y * W + x] = 0
    else:
        for y in range(25, 186):      # engaged spider anim union
            for x in range(30, 221):
                v[y * W + x] = 0
        # Formal panel blocks: port-combat pins these byte-exact
        # against B1's parked frame; here they are reported via
        # the panel-diff measurement in compare_actions.
        for y in range(0, 83):
            for x in range(236, 316):
                v[y * W + x] = 0
        for y in range(155, 200):
            for x in range(236, 316):
                v[y * W + x] = 0
    if scenario is not None and scenario.get("mask_panel_mid"):
        for y in range(83, 155):
            for x in range(236, 316):
                v[y * W + x] = 0
    return bytes(v)


def compare_actions(name, scenario, b1, b2):
    keys = scenario["keys"]
    for i in range(len(keys)):
        lo = b1["key_ticks"][i]
        hi = (b1["key_ticks"][i + 1] if i + 1 < len(keys)
              else b1["end_tick"])
        snap = b1_snapshot(b1, hi)
        if i == len(keys) - 1 and \
                scenario.get("snapshot_first") is not None:
            # Death screen: take the first present at the wipe
            # key (the 0x70 menu replaces it within ticks).
            first = [idx for idx, t in b1["frames"]
                     if t >= lo + scenario["snapshot_first"]]
            if first:
                fb = open(os.path.join(
                    b1["present"], f"frame_{first[0]:05d}.idx"),
                    "rb").read()
                pal = open(os.path.join(
                    b1["present"], f"frame_{first[0]:05d}.pal"),
                    "rb").read()
                snap = (first[0], fb, pal)
        step = b2["steps"][i]
        got = step["video"]
        want = snap[1]
        ok = (hashlib.sha256(masked(got, i, scenario)).hexdigest() ==
              hashlib.sha256(masked(want, i, scenario)).hexdigest())
        check(ok, f"{name} action{i+1} masked video",
              f"B1 frame {snap[0]}")
        ok = (hashlib.sha256(step["palette"][:624]).hexdigest() ==
              hashlib.sha256(snap[2][:624]).hexdigest())
        d208 = sum(1 for a, b in zip(step["palette"][624:],
                                     snap[2][624:]) if a != b)
        check(ok, f"{name} action{i+1} palette 0-207",
              f"entries208-255 diffbytes={d208}")
        # yt2game's driver drops most samples at host speed; the
        # ids it does log must appear in order in B2's window.
        sfx_hi = hi
        if scenario.get("snapshot_first") is not None and \
                i == len(keys) - 1:
            # Window ends at the menu blip: tool_combat has no
            # menu, so post-wipe menu SFX are out of scope here
            # (the tool_play leg covers the 0x70 menu + load).
            sfx_hi = lo + scenario["snapshot_first"] + 65
        b1_sfx = [sid for tick, sid in b1["sfx"] if lo <= tick < sfx_hi]
        prev = b2["steps"][i - 1]["sfx"] if i else []
        b2_sfx = step["sfx"][len(prev):]
        it = iter(b2_sfx)
        subseq = all(any(x == y for y in it) for x in b1_sfx)
        check(subseq, f"{name} action{i+1} sfx (B1-logged subsequence)",
              f"B1={b1_sfx} B2={b2_sfx}")
        if i >= 1:
            def panel(b):
                return b"".join(b[y * W + 236:y * W + 316]
                                for y in range(0, 83))
            d = sum(1 for a, b in zip(panel(step["video"]),
                                      panel(snap[1])) if a != b)
            print(f"  {name} action{i+1} panel-top diffbytes={d}",
                  flush=True)


def b1_roster(dgroup):
    """slot -> live fields; block base from CONAN name."""
    conan = dgroup.find(b"CONAN")
    if conan < 0:
        return {}
    block = conan - 0x1F4
    out = {}
    names = {1: b"CONAN", 6: b"SQUIRE", 7: b"DIANA", 8: b"YENDOR"}
    for slot, nm in names.items():
        # Arithmetic slot bases: the equip strip zeroes the name
        # word on both engines, so names cannot anchor the parse.
        base = block + 0x1F4 + (slot - 1) * 0x1F4
        out[slot] = dict(
            name=dgroup[base:base + 14],
            status=u16(dgroup, base + 0x1C),
            xp=dgroup[base + 0x18:base + 0x1C].hex().upper(),
            hp=struct.unpack_from("<h", dgroup, base + 0x52)[0],
            mp=struct.unpack_from("<h", dgroup, base + 0x54)[0],
            carried=u16(dgroup, base + 0x118),
            wear=[u16(dgroup, base + 0xBE + i * 2) for i in range(3)],
            equip=[u16(dgroup, base + 0x13A + i * 4) for i in range(6)],
        )
    purse = dict(gold=dgroup[block + 0xB4:block + 0xB8],
                 ore=dgroup[block + 0xB8:block + 0xBC],
                 nuore=dgroup[block + 0xBC:block + 0xC0])
    return dict(slots=out, purse=purse, block=block)


def b1_spider(dgroup):
    """Engaged/explore spider record by name (+0x32), id 10."""
    at = 0
    while True:
        at = dgroup.find(b"SPIDER", at)
        if at < 0:
            return None
        rec = at - 0x32
        if rec >= 0 and u16(dgroup, rec) == 10:
            return dict(rec=rec, x=u16(dgroup, rec + 2),
                        y=u16(dgroup, rec + 4),
                        hp=u16(dgroup, rec + 0x10),
                        flags=u16(dgroup, rec + 0x0C),
                        step=u16(dgroup, rec + 0x1C),
                        cooldown=u16(dgroup, rec + 0x1E))
        at += 1


def b2_final(b2):
    last = b2["steps"][-1]
    st = last["state"]
    gears = {}
    for i in range(4):
        g = st.get(f"gear{i}")
        if isinstance(g, dict):
            gears[i] = g
    return dict(state=st, gears=gears, purse=st.get("purse", ""))


def compare_final(name, scenario, b1, b2):
    dg = open(os.path.join(b1["dump"], "dgroup.bin"), "rb").read()
    roster = b1_roster(dg)
    fin = b2_final(b2)
    if scenario.get("expect"):
        scenario["expect"](check, roster, fin, b1_spider(dg), scenario)


def flight_runs(frames, base):
    """Cluster consecutive frames by diff-bbox overlap vs base."""
    runs = []
    for fb in frames:
        xs, ys = [], []
        for y in range(28, 160):
            row = fb[y * W:(y + 1) * W]
            brow = base[y * W:(y + 1) * W]
            if row[:236] != brow[:236]:
                for x in range(236):
                    if row[x] != brow[x]:
                        xs.append(x)
                        ys.append(y)
        if not xs:
            continue
        bbox = (min(xs), min(ys), max(xs), max(ys))
        cx, cy = (bbox[0] + bbox[2]) // 2, (bbox[1] + bbox[3]) // 2

        def overlaps(a, b):
            return not (a[2] < b[0] - 12 or b[2] < a[0] - 12 or
                        a[3] < b[1] - 12 or b[3] < a[1] - 12)
        if runs and overlaps(bbox, runs[-1][2][-1]):
            n, c = runs[-1][1], runs[-1][0]
            runs[-1][0] = ((c[0] * n + cx) // (n + 1),
                           (c[1] * n + cy) // (n + 1))
            runs[-1][1] += 1
            runs[-1][2].append(bbox)
        else:
            runs.append([(cx, cy), 1, [bbox]])
    return runs


def compare_flight(name, b1, b2):
    lo = b1["key_ticks"][0]
    hi = b1["key_ticks"][1]
    snap0 = b1_snapshot(b1, lo)
    b1_frames = [fb for _, t, fb in b1_window_frames(b1, lo, hi)
                 if t < lo + 200]
    b1_runs = flight_runs(b1_frames, snap0[1])
    a00_frames = b2["a00_frames"]
    a01_frames = None
    for line in open(os.path.join(b2["steps"][0]["dir"], "state.txt")):
        if line.startswith("frames="):
            a01_frames = int(line.split()[0].split("=")[1])
    b2_frames = []
    if a01_frames is not None and os.path.isdir(b2["pframes"]):
        for n in range(a00_frames + 1, a01_frames + 1):
            p = os.path.join(b2["pframes"], f"frame_{n:05d}.idx")
            if os.path.exists(p):
                b2_frames.append(open(p, "rb").read())
    b2_runs = flight_runs(b2_frames, b2["a00_video"])
    print(f"  {name} flight: B1 runs="
          f"{[(r[0], r[1]) for r in b1_runs]} B2 runs="
          f"{[(r[0], r[1]) for r in b2_runs]}", flush=True)
    check(len(b1_runs) == len(b2_runs) and len(b1_runs) > 0,
          f"{name} missile flight run count",
          f"B1={len(b1_runs)} B2={len(b2_runs)}")
    for i, (r1, r2) in enumerate(zip(b1_runs, b2_runs)):
        # B1's run centroid absorbs the spider flinch/anim frames
        # inside the 200-tick window; band-level equality is
        # pinned by the quiescent frames and unit tests.
        ok = abs(r1[0][0] - r2[0][0]) <= 20 and \
            abs(r1[0][1] - r2[0][1]) <= 16
        check(ok, f"{name} flight run{i} center",
              f"B1={r1[0]} B2={r2[0]}")


# ------------------------------------------------------------ scenarios

def expect_tank(check, roster, fin, spider, scenario):
    gears = fin["gears"]
    slots = roster.get("slots", {})
    for i, slot in enumerate((1, 6, 7, 8)):
        g = gears.get(i, {})
        b1m = slots.get(slot, {})
        check(str(b1m.get("hp")) == g.get("hp", "").split("/")[0],
              f"tank-equip slot{slot} hp",
              f"B1={b1m.get('hp')} B2={g.get('hp')}")
        print(f"  tank-equip carried slot{slot}: "
              f"B1={b1m.get('carried')} B2={g.get('carried')}", flush=True)
    eng = fin["state"].get("eng1", {})
    b1hp = spider["hp"] if spider else 0
    check(str(b1hp) == eng.get("hp"),
          "tank-equip spider hp",
          f"B1={spider} B2 eng={eng}")
    b2purse = fin["purse"].split()
    b1purse = [roster.get("purse", {}).get(k, b"").hex().upper()
               for k in ("gold", "ore", "nuore")]
    check(b1purse[0] == b2purse[0] if b2purse else False,
          "tank-equip purse gold", f"B1={b1purse} B2={b2purse}")


def expect_award_xp0(check, roster, fin, spider, scenario):
    b2purse = fin["purse"].split()
    b1purse = [roster.get("purse", {}).get(k, b"").hex().upper()
               for k in ("gold", "ore", "nuore")]
    check(b1purse == b2purse[:3],
          "award-xp0 purse pair", f"B1={b1purse} B2={b2purse}")
    print(f"  award-xp0 purse B1={b1purse} B2={b2purse} "
          f"(loot gold199 nuore88 ore0 xp0)", flush=True)


def expect_wipe(check, roster, fin, spider, scenario):
    gears = fin["gears"]
    dead = sum(1 for g in gears.values()
               if (int(g.get("status", "0"), 16) & 0x1C40) != 0
               or g.get("hp", "1").split("/")[0] in ("0", "-1"))
    print(f"  wipe B2 gears={gears} B1 slots="
          f"{ {k: (v['hp'], hex(v['status'])) for k, v in roster.get('slots', {}).items()} }",
          flush=True)
    check(dead >= 1, "wipe B2 member deaths observed", f"dead={dead}")


def expect_bolt(check, roster, fin, spider, scenario):
    b1m = roster.get("slots", {}).get(7, {})
    g2 = fin["gears"].get(2, {})
    check(str(b1m.get("mp")) == g2.get("mp"),
          "bolt DIANA mp", f"B1={b1m.get('mp')} B2={g2.get('mp')}")
    st = fin["state"]
    obj = st.get("obj", {})
    print(f"  bolt spider B1={spider} B2 obj={obj}", flush=True)
    if spider is not None and obj:
        check(str(spider["hp"]) == obj.get("hp", "").split("/")[0],
              "bolt spider hp", f"B1={spider['hp']} B2={obj.get('hp')}")
    b2purse = fin["purse"].split()
    b1purse = [roster.get("purse", {}).get(k, b"").hex().upper()
               for k in ("gold", "ore", "nuore")]
    check(b1purse == b2purse[:3], "bolt purse pair",
          f"B1={b1purse} B2={b2purse}")


def expect_cancel(check, roster, fin, spider, scenario):
    st = fin["state"]
    chest = st.get("chest", {})
    check(chest.get("prompt") == "0" and chest.get("open") == "0",
          "cancel-esc prompt closed B2", f"B2 chest={chest}")


def expect_stat(check, roster, fin, spider, scenario):
    gears = fin["gears"]
    slots = roster.get("slots", {})
    for i, slot in enumerate((1, 6, 7, 8)):
        g = gears.get(i, {})
        b1m = slots.get(slot, {})
        check(b1m.get("status") == int(g.get("status", "0"), 16),
              f"stat-leg slot{slot} status",
              f"B1={b1m.get('status')} B2={g.get('status')}")
        check(str(b1m.get("hp")) == g.get("hp", "").split("/")[0],
              f"stat-leg slot{slot} hp",
              f"B1={b1m.get('hp')} B2={g.get('hp')}")


def expect_fumble(check, roster, fin, spider, scenario):
    st = fin["state"]
    slots = roster.get("slots", {})
    for i, slot in enumerate((1, 6, 7, 8)):
        e2 = st.get(f"equip{i}_2", {})
        b1m = slots.get(slot, {})
        b1e2 = b1m.get("equip", [])[2] if b1m else None
        check(str(b1e2) == e2.get("id"),
              f"fumble slot{slot} equip2",
              f"B1={b1e2} B2={e2.get('id')}")
    print(f"  fumble equip2 B2="
          f"{[st.get(f'equip{i}_2', {}).get('id') for i in range(4)]} "
          f"B1={[slots.get(s, {}).get('equip', [])[2] if slots.get(s) else None for s in (1, 6, 7, 8)]}",
          flush=True)


def expect_dot(check, roster, fin, spider, scenario):
    # KNOWN DIVERGENCE (unfixed): B1 applies 4 poison ticks in this
    # action sequence (hp 209, flags 0001); B2 applies 5 (hp 203,
    # flags 8001).  The cast->volley queue interaction differs:
    # live B1 S volleys do not advance the member queue the way
    # yt2p-combat's shoot round does.  Needs fn_06382 queue trace.
    st = fin["state"]
    eng = st.get("eng1", {})
    print(f"  dot spider B1={spider} B2 eng={eng}", flush=True)
    if spider is not None and eng:
        check(str(spider["hp"]) == eng.get("hp"),
              "dot spider hp", f"B1={spider['hp']} B2={eng.get('hp')}")
        check(spider["flags"] == int(eng.get("flags", "0"), 16),
              "dot spider flags",
              f"B1={spider['flags']:04X} B2={eng.get('flags')}")


def mk_scenario(name, keys, def_patches, save_patch, loot=None,
                rec_hp=None, expect=None, flight=False, **extra):
    SCENARIOS[name] = dict(name=name, keys=keys, def_patches=def_patches,
                           save_patch=save_patch, loot=loot,
                           rec_hp=rec_hp, expect=expect, flight=flight,
                           **extra)


def patch_all_members(hp=None, absorption=None, proj_acc=None,
                      proj_dmg=None, battle_acc=None, battle_dmg=None,
                      mp=None):
    def fn(data):
        for slot in (1, 6, 7, 8):
            patch_member(data, slot, hp=hp, absorption=absorption,
                         proj_acc=proj_acc, proj_dmg=proj_dmg,
                         battle_acc=battle_acc, battle_dmg=battle_dmg,
                         mp=mp)
    return fn


mk_scenario(
    "tank-equip", ["S", "S"] + ["A"] * 9,
    dict(hp_max=100, fx_base=1, attack_base=200, attack_mult=5),
    patch_all_members(hp=90, absorption=0, proj_acc=200, proj_dmg=1,
                      battle_acc=200, battle_dmg=5),
    rec_hp=100, expect=expect_tank, flight=True, mask_panel_mid=True)

mk_scenario(
    "award-xp0", ["S", "A"],
    dict(hp_max=8),
    patch_all_members(proj_acc=200, proj_dmg=5),
    loot=(199, 88, 0, 0), rec_hp=8, expect=expect_award_xp0)

mk_scenario(
    "wipe", ["S", "S"] + ["A"] * 7,
    dict(hp_max=500, fx_base=2, attack_base=200, attack_mult=20),
    lambda data: [patch_member(data, s, hp=30, absorption=0,
                               battle_acc=0, battle_dmg=5)
                  for s in (1, 6, 7, 8)],
    rec_hp=500, expect=expect_wipe, mask_panel_mid=True,
    snapshot_first=-5)


def patch_bolt(data):
    for slot in (1, 6):
        patch_member(data, slot, mp=0)
    patch_member(data, 7, mp=100, casting=200, spellbook1=0x0100)
    put16(data, roster_base(7) + 0xCA, 0)  # clear HEAL/FEET bits
    data[0xB8:0xBC] = bcd_bytes(99)         # ore
    data[0xBC:0xC0] = bcd_bytes(99)         # nuore


mk_scenario(
    "bolt", ["C", "SPACE"],
    dict(hp_max=200, vuln_resist=0x2000),
    patch_bolt,
    rec_hp=200, expect=expect_bolt)


def patch_cancel(data):
    for slot in (1, 6, 7, 8):
        patch_member(data, slot, proj_acc=200, proj_dmg=5)


mk_scenario(
    "cancel-esc", ["S", "UP", "UP", "UP", "SPACE", "ESC"],
    dict(hp_max=8),
    patch_cancel,
    rec_hp=8, expect=expect_cancel)


def patch_tank_survival0(data):
    patch_all_members(hp=90, absorption=0, proj_acc=200, proj_dmg=1,
                      battle_acc=200, battle_dmg=5)(data)
    for slot in (1, 6, 7, 8):
        b = roster_base(slot)
        put16(data, b + 0x58, 0)
        put16(data, b + 0x98, 0)


mk_scenario(
    "stat-leg", ["S", "S"] + ["A"] * 6,
    dict(hp_max=100, fx_base=20, attack_base=200, attack_mult=5),
    patch_all_members(hp=90, absorption=0, proj_acc=200, proj_dmg=1,
                      battle_acc=200, battle_dmg=5),
    rec_hp=100, expect=expect_stat, mask_panel_mid=True)


mk_scenario(
    "fumble", ["S", "S"] + ["A"] * 9,
    dict(hp_max=100, fx_base=2, fx_special=1, group=0xC411,
         attack_base=200, attack_mult=5),
    patch_tank_survival0,
    rec_hp=100, expect=expect_fumble, seed=4, pin=4, mask_panel_mid=True)


def patch_dot(data):
    for slot in (1, 6):
        patch_member(data, slot, mp=0, proj_acc=0, battle_acc=0,
                     absorption=0, hp=90)
    patch_member(data, 8, proj_acc=0, battle_acc=0, absorption=0, hp=90)
    b = roster_base(7)
    put16(data, b + 0xCA, 0x0001)  # spell 16 bit only
    patch_member(data, 7, mp=100, casting=200, proj_acc=0, battle_acc=0,
                 absorption=0, hp=90)
    data[0xB8:0xBC] = bcd_bytes(99)
    data[0xBC:0xC0] = bcd_bytes(99)


mk_scenario(
    "dot", ["C", "SPACE", "S", "S"] + ["A"] * 12,
    dict(hp_max=300, vuln_status=0, fx_base=2, attack_base=200,
         attack_mult=5),
    patch_dot,
    rec_hp=300, expect=expect_dot, mask_panel_mid=True)


def main(argv):
    ap = argparse.ArgumentParser(description="B1 vs B2 formal edge gate")
    ap.add_argument("--b1", default="build/c/yt2game")
    ap.add_argument("--b2", default="build/port/yt2p-combat")
    ap.add_argument("--work", default=None)
    ap.add_argument("--only", action="append", default=[])
    args = ap.parse_args(argv)
    root = find_root()
    b1_bin = args.b1 if os.path.isabs(args.b1) else \
        os.path.join(root, args.b1)
    b2_bin = args.b2 if os.path.isabs(args.b2) else \
        os.path.join(root, args.b2)
    for label, path in (("B1-C", b1_bin), ("B2", b2_bin)):
        if not os.path.exists(path):
            raise SystemExit(f"formal_compare: {label} binary missing: {path}")
    import time
    stamp = time.strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
    work_root = os.path.abspath(args.work) if args.work else \
        os.path.join(root, "build/runs/port-formal")
    run_dir = os.path.join(work_root, stamp)
    os.makedirs(run_dir)
    print(f"run dir: {run_dir}", flush=True)
    only = args.only or list(SCENARIOS)
    for name in only:
        scenario = SCENARIOS[name]
        work = os.path.join(run_dir, name)
        os.makedirs(work)
        scenario["world_path"] = os.path.join(work, "WORLD.DAT")
        stage_world(root, scenario["world_path"],
                    scenario["def_patches"], scenario.get("loot"))
        b1 = run_b1(root, b1_bin, os.path.join(work, "b1"), scenario)
        if not b1:
            continue
        b2 = run_b2(root, b2_bin, os.path.join(work, "b2"), scenario)
        if not b2:
            continue
        if len(b2["steps"]) != len(scenario["keys"]):
            check(False, f"{name} B2 step count",
                  f"got {len(b2['steps'])} want {len(scenario['keys'])}")
            continue
        compare_actions(name, scenario, b1, b2)
        compare_final(name, scenario, b1, b2)
        if scenario.get("flight"):
            compare_flight(name, b1, b2)
    print(f"SUMMARY: {'FAIL' if FAILURES else 'PASS'} "
          f"({len(FAILURES)} failing checks: {FAILURES})")
    return 1 if FAILURES else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
