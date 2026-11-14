#!/bin/sh
# Fresh-B1 intro gate: regenerate the B1 reference log with the current
# build/c/yt2game, then run check_intro.py against B2 logs from both
# yt2p-intro (the canonical checker input) and yt2p-play (decoded).
#
#   sh engine/port/tests/intro_fresh_gate.sh [--skip-play]
#
# Env: YT2GAME (default build/c/yt2game), YT2_INTRO_WORK (default
# build/tmp/m8-gap-intro-work).  Logs and staged game dirs land under
# the work dir (gitignored); nothing large is committed.
#
# B1 side: --present-log is exactly check_intro's REF.LOG format
# (`frame tick px pal`); --ticks 9000 covers two attract cycles plus
# the start of a third.  The fresh log must reproduce the committed
# intro_ref.log as a prefix, because intro_artifacts.txt is pinned to
# those frame numbers; a prefix break fails the gate loudly.
# --audio-log cannot produce check_intro's intro_audio.txt format:
# it logs raw SBFMDRV OPL writes (W/S/P/C), not the abstract
# music/music-service/music-stop triggers the checker compares, and
# no B1 option emits those (the link stream carries OPL batches too).
# The committed intro_audio.txt therefore stays the expected-audio
# pin, cross-checked against the fresh --audio-log burst alignment
# in the report this script's logs support (see decode step below).
# intro_rows_c1.txt is likewise a B2 pin (the even-pan scroll rows):
# B1's sampled present log carries only a handful of those hashes.
set -eu
PORT=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$PORT/../.." && pwd)
WORK=${YT2_INTRO_WORK:-"$ROOT/build/tmp/m8-gap-intro-work"}
B1=${YT2GAME:-"$ROOT/build/c/yt2game"}
BUILD="$ROOT/build/port"
SKIP_PLAY=no
[ "${1:-}" = "--skip-play" ] && SKIP_PLAY=yes
mkdir -p "$WORK/logs"
rm -rf "$WORK/game" "$WORK/play/game"
mkdir -p "$WORK/game" "$WORK/play/game"
cp "$ROOT/_ref/orig-bin/YT2/CURGAME" "$ROOT/_ref/orig-bin/YT2/WORLD.DAT" \
   "$ROOT/_ref/orig-bin/YT2/PICTURES.VGA" "$ROOT/_ref/orig-bin/YT2/CH2.BAT" \
   "$ROOT/_ref/orig-bin/YT2/SBFMDRV.COM" "$WORK/game/"
cp "$ROOT/_ref/orig-bin/YT2/PICTURES.VGA" "$ROOT/_ref/orig-bin/YT2/WORLD.DAT" \
   "$WORK/play/game/"
if [ ! -x "$B1" ]; then
    echo "intro-fresh: B1 executable not found at $B1 (build engine/c or set YT2GAME)" >&2
    exit 1
fi
make -C "$PORT" BUILD="$BUILD" all tools >"$WORK/logs/build.log" 2>&1 || {
    cat "$WORK/logs/build.log" >&2; exit 1; }

echo "intro-fresh: B1 reference run (ticks 9000)"
timeout 300 "$B1" --game "$WORK/game" --ticks 9000 --sound \
    --present-log "$WORK/logs/b1_fresh.log" \
    --audio-log "$WORK/logs/b1_fresh.audiolog" \
    2>"$WORK/logs/b1_fresh.stderr"
cat "$WORK/logs/b1_fresh.stderr"
REF_LINES=$(wc -l <"$PORT/tests/intro_ref.log")
head -n "$REF_LINES" "$WORK/logs/b1_fresh.log" >"$WORK/logs/b1_fresh.prefix"
if cmp -s "$WORK/logs/b1_fresh.prefix" "$PORT/tests/intro_ref.log"; then
    echo "intro-fresh: fresh B1 log reproduces committed intro_ref.log ($REF_LINES frames)"
else
    echo "intro-fresh: FAIL fresh B1 log prefix differs from intro_ref.log" >&2
    diff "$PORT/tests/intro_ref.log" "$WORK/logs/b1_fresh.prefix" | head -20 >&2 || true
    exit 1
fi

echo "intro-fresh: B2 yt2p-intro run (14000 frames)"
# Relative paths: tool_intro takes `/`-led B1 switch tokens.
(cd "$ROOT" && "$BUILD/yt2p-intro" _ref/orig-bin/YT2/PICTURES.VGA \
    _ref/orig-bin/YT2/WORLD.DAT --frames 14000) \
    >"$WORK/logs/port_intro.log" 2>"$WORK/logs/port_intro.audio"
python3 "$PORT/tests/check_intro.py" "$WORK/logs/b1_fresh.log" \
    "$WORK/logs/port_intro.log" \
    --artifacts "$PORT/tests/intro_artifacts.txt" \
    --audio "$PORT/tests/intro_audio.txt" "$WORK/logs/port_intro.audio" \
    --rows "$PORT/tests/intro_rows_c1.txt"

if [ "$SKIP_PLAY" = no ]; then
    echo "intro-fresh: B2 yt2p-play run (11000 frames, tick-ms 1)"
    rm -f "$WORK/play/game/OUTPUT.BIN" "$WORK/play/game/INPUT.BIN"
    timeout 600 "$BUILD/yt2p-play" "$WORK/play/game" --frames 11000 \
        --tick-ms 1 >"$WORK/logs/play.stdout" 2>"$WORK/logs/play.stderr" || {
        cat "$WORK/logs/play.stderr" >&2; exit 1; }
    python3 "$PORT/tests/decode_play_log.py" "$WORK/play/game/OUTPUT.BIN" \
        >"$WORK/logs/play.present.log" 2>"$WORK/logs/play.decode.log"
    cat "$WORK/logs/play.decode.log"
    # check_intro cannot consume the play log directly: play leaves
    # the menu cursor to the client, so the MENU_PX anchor frames are
    # absent.  Align instead (px/pal per index, tick offsets per cycle).
    python3 "$PORT/tests/align_play_log.py" "$WORK/logs/port_intro.log" \
        "$WORK/logs/play.present.log"
    # Audio prefix against the same pin (play stdout format matches
    # the checker's got-format: `play: audio TICK OP ID`).
    grep '^play: audio ' "$WORK/logs/play.stdout" | awk '{print $4, $5}' \
        >"$WORK/logs/play.audio.ops"
    grep -v '^#' "$PORT/tests/intro_audio.txt" | grep -v '^$' \
        >"$WORK/logs/audio_expected.ops"
    head -n "$(wc -l <"$WORK/logs/audio_expected.ops")" \
        "$WORK/logs/play.audio.ops" >"$WORK/logs/play.audio.prefix"
    if cmp -s "$WORK/logs/play.audio.prefix" "$WORK/logs/audio_expected.ops"; then
        echo "intro-fresh: play audio triggers match intro_audio.txt prefix"
    else
        echo "intro-fresh: FAIL play audio triggers differ" >&2
        diff "$WORK/logs/audio_expected.ops" "$WORK/logs/play.audio.prefix" >&2 || true
        exit 1
    fi
    echo "intro-fresh: check_intro on the play log (expected coverage note):"
    python3 "$PORT/tests/check_intro.py" "$WORK/logs/b1_fresh.log" \
        "$WORK/logs/play.present.log" \
        --artifacts "$PORT/tests/intro_artifacts.txt" \
        --audio "$PORT/tests/intro_audio.txt" "$WORK/logs/play.stdout" \
        --rows "$PORT/tests/intro_rows_c1.txt" --collect || true
fi
echo "intro-fresh: OK (logs in $WORK/logs)"
