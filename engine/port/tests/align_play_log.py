#!/usr/bin/env python3
"""Align a decoded yt2p-play present log with the yt2p-intro log.

    align_play_log.py INTRO.LOG PLAY.LOG

Both start at the first intro emission and present once per emission,
so index alignment is exact.  Reports pixel/palette mismatches and the
tick offset per index (constant within a cycle; --tick-ms 1 stretches
it after each menu idle).  Exits 0 when every mismatch is a
cursor-bearing menu frame in INTRO.LOG (play leaves the pointer to
the client) -- identified as indices whose intro px hash is the menu
frame -- and no palette mismatches exist; prints counts either way.
"""
import sys

MENU_PX = "5B534235841C2E84"


def load(path):
    out = []
    for line in open(path):
        p = line.split()
        if not p or not p[0][0].isdigit():
            continue
        if len(p) >= 6:
            out.append((int(p[0]), int(p[1]), int(p[2]), int(p[3]), p[4], p[5]))
        elif len(p) == 4:
            out.append((int(p[0]), int(p[1]), 320, 200, p[2], p[3]))
    return out


BLANK_PX = "DD14FCC6528CAB25"


def two_cycle_end(frames):
    """Frame index just past the second menu-exit blank run (or None)."""
    menu_seen = False
    run_px, run_len, cycles = None, 0, 0
    for i, f in enumerate(frames):
        if f[4] != run_px:
            if run_px == BLANK_PX and run_len >= 5 and menu_seen:
                cycles += 1
                menu_seen = False
                if cycles == 2:
                    return i
            run_px, run_len = f[4], 0
        run_len += 1
        if f[4] == MENU_PX:
            menu_seen = True
    return None


def main():
    if len(sys.argv) != 3:
        print("usage: align_play_log.py INTRO.LOG PLAY.LOG")
        return 2
    intro, play = load(sys.argv[1]), load(sys.argv[2])
    end = two_cycle_end(intro)
    n = min(len(intro), len(play)) if end is None else min(end, len(play))
    print(f"align: two-cycle scope ends at intro frame {end}")
    px_bad, pal_bad, dim_bad = [], [], []
    tick_offsets = {}
    for i in range(n):
        a, b = intro[i], play[i]
        if a[2:4] != b[2:4]:
            dim_bad.append(i)
        if a[4] != b[4]:
            px_bad.append(i)
        if a[5] != b[5]:
            pal_bad.append(i)
        tick_offsets.setdefault(b[1] - a[1], []).append(i)
    menu_px = [i for i in px_bad if intro[i][4] == MENU_PX]
    other_px = [i for i in px_bad if intro[i][4] != MENU_PX]
    print(f"align: intro {len(intro)} play {len(play)} aligned {n}")
    print(f"align: dim mismatches {len(dim_bad)}")
    print(f"align: px mismatches {len(px_bad)} "
          f"(menu-cursor frames {len(menu_px)}, other {len(other_px)})")
    for i in other_px[:20]:
        print(f"align: px f{i} intro {intro[i][4]} play {play[i][4]}")
    print(f"align: pal mismatches {len(pal_bad)}")
    for i in pal_bad[:20]:
        print(f"align: pal f{i} intro {intro[i][5]} play {play[i][5]}")
    for off in sorted(tick_offsets):
        idx = tick_offsets[off]
        print(f"align: tick offset {off:+d} on {len(idx)} frames "
              f"(f{idx[0]}..f{idx[-1]})")
    ok = not dim_bad and not pal_bad and not other_px
    print("align: OK (only menu-cursor px differs)" if ok else
          "align: DIVERGES beyond menu-cursor frames")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
