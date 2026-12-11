#!/usr/bin/env python3
"""port-music gate: measured B1 vs B2 ordered music tuples.

    python3 tests/port-music/check.py B1_MUSIC_LOG B2_MUSIC_LOG

B1 is build/c/yt2game only: its `--audio-log` trace from the
tests/c/run.sh audio scenario (`--ticks 700`, sound on, game files
staged).  B2 is build/port/yt2p-tests (test_music): its music.log
from playing the same track through the B2 sequencer.  No other
reference is used.

Shared scenario, isolated identically on each trace: the first
track segment, from the start of the log to the first stop burst
(register 90h = FFh) inclusive.  On the B1 trace that is the title
theme the game plays at boot; the next track the music service
starts after the stop is outside the segment.  On the B2 trace it
is the direct play-to-stop run.  The write streams before the
first key-on are not compared raw (session installer/reset order
on B1 vs direct-play patch load on B2 legitimately differ in
order); instead the mapped-register chip state at the first
key-on must be identical on both sides.

Comparisons (first failure prints the exact first differing tuple
index with both sides and exits 1):
  1. mapped-register state at the first key-on (mapped = registers
     the OPL2 decodes);
  2. raw (reg, value) sequence after the first key-on through the
     stop burst, byte-for-byte in order;
  3. key-on timing: successive key-on deltas are the same integer
     number of tempo ticks on both sides (B1 stamps within
     0.02 tick), and cumulative relative ticks agree within
     0.05 tick.  The tolerance covers B1's stamp quantization:
     B1 PIT stamps are derived from its 3000 cycles/ms guest
     clock, so each sequencer tick's cycle count is truncated,
     drifting the stamps by well under a tenth of a tick over a
     whole track (observed max 0.017 tick).

Limitations: the headless B1 scenario emits no C (ctrl) tuples
(ctrl logging rides the link path, which this scenario does not
open), so ctrl lines are counted and reported but not compared.
Segment isolation by first stop burst assumes the first track is
the shared one; the key-on count/duration equality checks below
fail loudly if either trace plays something else first.
"""

from __future__ import annotations

import math
import pathlib
import sys


def fail(message: str) -> None:
    sys.stderr.write(f"port-music: {message}\n")
    raise SystemExit(1)


def mapped(reg: int) -> bool:
    """Registers the OPL2 decodes."""
    if reg in (0x01, 0xBD):
        return True
    if 0xA0 <= reg <= 0xA8 or 0xB0 <= reg <= 0xB8 or 0xC0 <= reg <= 0xC8:
        return True
    for base in (0x20, 0x40, 0x60, 0x80, 0xE0):
        offset = reg - base
        if 0 <= offset <= 0x15 and (
            offset <= 5 or 8 <= offset <= 0x0D or 0x10 <= offset <= 0x15
        ):
            return True
    return False


def key_on(reg: int, value: int) -> bool:
    return 0xB0 <= reg <= 0xB8 and (value & 0x20) != 0


def parse_log(path: pathlib.Path, label: str):
    writes = []  # (pit, reg, value, line_number)
    ctrls = 0
    with path.open() as stream:
        for number, line in enumerate(stream, 1):
            fields = line.split()
            if not fields:
                continue
            if fields[0] == "W":
                if len(fields) != 4:
                    fail(f"{label} {path}:{number}: expected 'W PIT REG VALUE'")
                try:
                    writes.append(
                        (int(fields[1], 16), int(fields[2], 16), int(fields[3], 16), number)
                    )
                except ValueError as error:
                    fail(f"{label} {path}:{number}: {error}")
            elif fields[0] == "C":
                ctrls += 1
            else:
                fail(f"{label} {path}:{number}: unknown tuple kind {fields[0]!r}")
    if not writes:
        fail(f"{label} {path}: no OPL writes (trace empty or sound disabled?)")
    return writes, ctrls


def isolate(writes, label: str):
    """(first_key_on_index, stop_index) of the first track segment."""
    first = next(
        (i for i, (_p, r, v, _n) in enumerate(writes) if key_on(r, v)), None
    )
    if first is None:
        fail(f"{label}: no key-on writes in trace")
    stop = next(
        (i for i in range(first, len(writes)) if writes[i][1] == 0x90 and writes[i][2] == 0xFF),
        None,
    )
    if stop is None:
        fail(f"{label}: no stop burst (90h=FFh) after the first key-on")
    return first, stop


def snapshot(writes, upto: int) -> dict:
    state = {}
    for _pit, reg, val, _n in writes[: upto + 1]:
        if mapped(reg):
            state[reg] = val
    return state


def main() -> int:
    if len(sys.argv) != 3:
        sys.stderr.write("usage: check.py B1_MUSIC_LOG B2_MUSIC_LOG\n")
        return 2
    b1_path, b2_path = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    b1, b1_ctrls = parse_log(b1_path, "B1")
    b2, b2_ctrls = parse_log(b2_path, "B2")
    f1, s1 = isolate(b1, "B1")
    f2, s2 = isolate(b2, "B2")

    # 1. chip state at the first key-on must agree on mapped registers
    st1, st2 = snapshot(b1, f1), snapshot(b2, f2)
    diffs = [
        (reg, st1.get(reg, 0), st2.get(reg, 0))
        for reg in sorted(set(st1) | set(st2))
        if st1.get(reg, 0) != st2.get(reg, 0)
    ]
    if diffs:
        reg, v1, v2 = diffs[0]
        detail = ", ".join(f"{r:02X} B1={a:02X} B2={b:02X}" for r, a, b in diffs[:8])
        fail(
            f"first difference: register {reg:02X} at first key-on is "
            f"B1 {v1:02X} vs B2 {v2:02X} ({len(diffs)} mapped registers "
            f"differ: {detail})"
        )

    # 2. raw ordered (reg, value) tail, first key-on -> stop burst
    tail1 = b1[f1 + 1 : s1 + 1]
    tail2 = b2[f2 + 1 : s2 + 1]
    if len(tail1) != len(tail2):
        fail(
            f"segment tail length differs: B1 {len(tail1)} writes "
            f"(segment {s1 + 1} writes from log start), B2 {len(tail2)} "
            f"(segment {s2 + 1} writes)"
        )
    for index, ((p1, r1, v1, n1), (p2, r2, v2, n2)) in enumerate(zip(tail1, tail2)):
        if (r1, v1) != (r2, v2):
            fail(
                f"first difference at segment tail write {index} "
                f"(after first key-on): B1 line {n1} pit {p1:08X} reg "
                f"{r1:02X}={v1:02X}, B2 line {n2} pit {p2:08X} reg "
                f"{r2:02X}={v2:02X}"
            )

    # 3. key-on timing.  Tempo divisor measured from the B2 stamps
    #    (exact multiples): gcd of successive key-on PIT deltas.
    kon1 = [w for w in b1[f1 : s1 + 1] if key_on(w[1], w[2])]
    kon2 = [w for w in b2[f2 : s2 + 1] if key_on(w[1], w[2])]
    if len(kon1) != len(kon2):
        index = min(len(kon1), len(kon2))
        fail(
            f"key-on count differs: B1 {len(kon1)}, B2 {len(kon2)} "
            f"(first extra key-on at index {index})"
        )
    divisor = 0
    for (pa, _r, _v, _n), (pb, _r2, _v2, _n2) in zip(kon2, kon2[1:]):
        if pb > pa:
            divisor = math.gcd(divisor, pb - pa)
    if divisor == 0:
        fail("B2: cannot measure tempo divisor from key-on stamps")
    base1, base2 = kon1[0][0], kon2[0][0]
    worst_cum = 0.0
    worst_i = 0
    for index, ((p1, r1, v1, n1), (p2, r2, v2, n2)) in enumerate(zip(kon1, kon2)):
        t1 = (p1 - base1) / divisor
        t2 = (p2 - base2) / divisor
        if index > 0:
            d1 = t1 - (kon1[index - 1][0] - base1) / divisor
            d2 = round(t2 - (kon2[index - 1][0] - base2) / divisor)
            if abs(d1 - d2) > 0.02:
                fail(
                    f"first difference at key-on {index}: successive delta "
                    f"B1 {d1:.4f} ticks vs B2 {d2} ticks (B1 line {n1} "
                    f"pit {p1:08X}, B2 line {n2} pit {p2:08X})"
                )
        if abs(t1 - t2) > worst_cum:
            worst_cum, worst_i = abs(t1 - t2), index
        if abs(t1 - t2) > 0.05:
            fail(
                f"first difference at key-on {index}: cumulative relative "
                f"tick B1 {t1:.4f} vs B2 {t2:.4f} (B1 line {n1} pit "
                f"{p1:08X}, B2 line {n2} pit {p2:08X}, reg {r2:02X}={v2:02X})"
            )
    stop_ticks_b2 = (b2[s2][0] - base2) / divisor
    stop_ticks_b1 = (b1[s1][0] - base1) / divisor
    if abs(stop_ticks_b1 - stop_ticks_b2) > 0.05:
        fail(
            f"stop burst relative tick differs: B1 {stop_ticks_b1:.4f} "
            f"vs B2 {stop_ticks_b2:.4f}"
        )

    print(
        f"port-music: B1 segment {s1 + 1} writes ({len(tail1)} after first "
        f"key-on) == B2 segment {s2 + 1} writes; snapshot {len(st1)} mapped "
        f"registers equal; {len(kon1)} key-ons in order, stop at "
        f"{stop_ticks_b2:.1f} tempo ticks (B1 stamp {stop_ticks_b1:.3f}), "
        f"max cumulative tick drift {worst_cum:.3f} at key-on {worst_i} "
        f"(divisor {divisor}); ctrl tuples B1 {b1_ctrls} / B2 {b2_ctrls} "
        f"(not compared, see docstring)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
