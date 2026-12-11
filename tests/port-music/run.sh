#!/bin/sh
# port-music gate: B1 (build/c/yt2game) vs B2 (engine/port) ordered
# music tuples for a shared scenario.
#
#   sh tests/port-music/run.sh [--no-build]
#
# B1 side: a real build/c/yt2game run with the tests/c/run.sh audio
# scenario (--game DIR --ticks 700, sound on, its --audio-log trace).
# B2 side: build/port/yt2p-tests (test_music) playing the same first
# track and dumping its emitted tuples to music.log.  check.py then
# isolates the first track segment on each measured trace (log start
# to the first stop burst) and compares the ordered tuples.  No
# other reference participates in the comparison.
#
# Artifacts land in build/runs/port-music/<stamp>/.
set -eu
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

ROOT=$(cd "$SCRIPT_DIR/../.." && pwd)

STAMP=$(date +%Y%m%d-%H%M%S)-$$
RUN="$ROOT/build/runs/port-music/$STAMP"
DO_BUILD=yes

while [ $# -gt 0 ]; do
    case "$1" in
        --no-build) DO_BUILD=no; shift ;;
        --build) DO_BUILD=yes; shift ;;
        *)
            echo "port-music: unknown option $1" >&2
            exit 2
            ;;
    esac
done

mkdir -p "$RUN/unit-tmp" "$RUN/b1-game"
if [ "$DO_BUILD" = yes ]; then
    sh "$ROOT/engine/c/tools/build.sh" >"$RUN/build-c.log" 2>&1 || {
        cat "$RUN/build-c.log" >&2
        exit 1
    }
    sh "$ROOT/engine/port/tools/build.sh" >"$RUN/build-port.log" 2>&1
fi
if [ ! -x "$ROOT/build/c/yt2game" ]; then
    echo "port-music: FAIL - no build/c/yt2game (build first or omit --no-build)" >&2
    exit 1
fi
if [ ! -x "$ROOT/build/port/yt2p-tests" ]; then
    echo "port-music: FAIL - no build/port/yt2p-tests (build first or omit --no-build)" >&2
    exit 1
fi

# --- B1: real yt2game run, tests/c/run.sh audio scenario ------------------
REF="$ROOT/_ref/orig-bin/YT2"
for file in CURGAME WORLD.DAT PICTURES.VGA CH2.BAT; do
    cp "$REF/$file" "$RUN/b1-game/$file"
done
timeout 300s "$ROOT/build/c/yt2game" --game "$RUN/b1-game" --ticks 700 \
    --audio-log "$RUN/b1-music.log" \
    >"$RUN/b1-stdout.log" 2>"$RUN/b1-stderr.log" || {
        cat "$RUN/b1-stderr.log" >&2
        echo "port-music: FAIL - yt2game run failed" >&2
        exit 1
    }
grep -q 'exited=0' "$RUN/b1-stderr.log" || {
    cat "$RUN/b1-stderr.log" >&2
    echo "port-music: FAIL - yt2game did not exit cleanly" >&2
    exit 1
}
if [ ! -s "$RUN/b1-music.log" ]; then
    echo "port-music: FAIL - empty B1 audio trace" >&2
    exit 1
fi

# --- B2: yt2p-tests, test_music emits music.log ---------------------------
# Fixture env subset mirroring engine/port/tests/run.sh: the full
# unit binary runs every test, and test_combat fails (not skips)
# without YT2_COMBAT_SAVE.  YT2_WORLD/YT2_PORT_TMP are what make
# test_music emit its log instead of returning silently.
YT2_WORLD="$REF/WORLD.DAT" YT2_PICTURES="$REF/PICTURES.VGA" \
    YT2_PORT_TMP="$RUN/unit-tmp" \
    YT2_ROOM_SAVE="$ROOT/tests/data/m5-room-curgame" \
    YT2_COMBAT_SAVE="$ROOT/tests/port-combat/spider.sav" \
    YT2_WORLD_SPELLTEXT= YT2_WORLD_SPELLTEXT_COMPLETE= \
    "$ROOT/build/port/yt2p-tests" >"$RUN/tests.log" 2>&1 || {
        cat "$RUN/tests.log" >&2
        echo "port-music: FAIL - yt2p-tests failed" >&2
        exit 1
    }
if [ ! -s "$RUN/unit-tmp/music.log" ]; then
    echo "port-music: FAIL - no B2 music.log (test_music skipped?)" >&2
    exit 1
fi

# --- measured B1 trace vs measured B2 tuples ------------------------------
CHECK="$ROOT/tests/port-music/check.py"
if ! python3 "$CHECK" "$RUN/b1-music.log" "$RUN/unit-tmp/music.log" \
        >"$RUN/check.log" 2>&1; then
    cat "$RUN/check.log" >&2
    echo "port-music: FAIL - ordered tuples differ (artifacts in $RUN)" >&2
    exit 1
fi
cat "$RUN/check.log"

echo "port-music: OK (artifacts in $RUN)"
