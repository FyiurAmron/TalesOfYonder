#!/usr/bin/env python3
"""Decode a yt2p-play folder OUTPUT.BIN to a check_intro-style port log.

    decode_play_log.py OUTPUT.BIN > play.present.log

yt2p-play presents the intro over the folder link instead of printing
hashes, so this walks the raw v0 stream (VIDEO set_mode/palette/rect/
frame_end/scroll, TICK) the way check_stream.py does, additionally
tracking the DAC palette, and writes one
`frame tick W H idx-fnv pal-fnv` line per frame_end.  The hashes are
FNV-1a 64 over the index buffer and the full 768-byte 6-bit palette,
matching yt2p-intro and B1 --present-log.

Known boundary differences from yt2p-intro (see intro_fresh_gate.sh):
the live player leaves the hand cursor to the client
(engine_cursor = 0), so menu_top frames carry no engine cursor; and
with --tick-ms 1 the menu idle fuse scales to 12375 polls, stretching
tick stamps after each menu by 12150 ticks (frame sequence unchanged).
Audio records are ignored here; play's stdout carries the audio log.
"""
import struct
import sys

FNV_BASIS = 0xCBF29CE484222325
FNV_PRIME = 0x100000001B3


def fnv(data):
    h = FNV_BASIS
    for b in data:
        h = ((h ^ b) * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return h


def decode_runs(data, width, height):
    rows = []
    at = 0
    for _ in range(height):
        row = bytearray()
        previous = 0
        have = False
        while len(row) < width:
            if at >= len(data):
                return None
            op = data[at]
            at += 1
            if op == 3:
                break
            if op == 0:
                if not have or at >= len(data):
                    return None
                count = data[at]
                at += 1
                value = previous
            elif op == 1:
                if at + 1 >= len(data):
                    return None
                count = data[at]
                value = data[at + 1]
                at += 2
            elif op == 2:
                if at >= len(data):
                    return None
                count = data[at]
                at += 1
                if at + count > len(data) or len(row) + count > width:
                    return None
                row += data[at:at + count]
                at += count
                if count:
                    previous = row[-1]
                    have = True
                continue
            else:
                return None
            if count == 0 or len(row) + count > width:
                return None
            row += bytes([value]) * count
            previous = value
            have = True
        if len(row) != width:
            return None
        rows.append(bytes(row))
    return rows


def main():
    if len(sys.argv) != 2:
        print("usage: decode_play_log.py OUTPUT.BIN")
        return 2
    data = open(sys.argv[1], "rb").read()
    timed = data[:4] == b"YT2B"
    if timed:
        if len(data) < 16 or struct.unpack("<4sHHIB3x", data[:16])[1:] != \
                (1, 16, 1193182, 0):
            print("decode-play: bad YT2B header", file=sys.stderr)
            return 1
    elif data[:2] != b"\x54\x59":
        print("decode-play: neither YT2B nor raw v0", file=sys.stderr)
        return 1
    width = height = 0
    framebuffer = bytearray()
    palette = bytearray(768)
    tick = 0
    frame_no = 0
    fb_hash = pal_hash = None  # dirty caches (fade frames reuse the fb)
    out = []
    off = 16 if timed else 0
    while True:
        if timed:
            if off + 8 > len(data):
                break
            size = struct.unpack("<I", data[off + 4:off + 8])[0]
            frame = data[off + 8:off + 8 + size]
            if len(frame) != size:
                break
            off += 8 + size
        else:
            if off + 14 > len(data):
                break
            size = 14 + struct.unpack("<I", data[off + 10:off + 14])[0]
            frame = data[off:off + size]
            if len(frame) != size:
                break
            off += size
        if frame[:2] != b"\x54\x59" or frame[2] != 0:
            print(f"decode-play: bad v0 header", file=sys.stderr)
            return 1
        family, kind, codec = frame[3], frame[14], frame[5]
        payload = frame[15:]
        if family == 1 and kind == 0:
            width, height = struct.unpack("<HH", payload[:4])
            framebuffer = bytearray(width * height)
            fb_hash = None
        elif family == 1 and kind == 1:
            start, count = struct.unpack("<HH", payload[:4])
            rgb = payload[4:4 + count * 3]
            if len(rgb) != count * 3 or start * 3 + len(rgb) > 768:
                print("decode-play: bad palette record", file=sys.stderr)
                return 1
            palette[start * 3:start * 3 + len(rgb)] = rgb
            pal_hash = None
        elif family == 1 and kind == 2:
            x, y, w, h = struct.unpack("<HHHH", payload[:8])
            if codec == 0:
                pixels = payload[8:8 + w * h]
                if len(pixels) != w * h:
                    print("decode-play: bad rect", file=sys.stderr)
                    return 1
                rows = [pixels[r * w:(r + 1) * w] for r in range(h)]
            elif codec == 1:
                rows = decode_runs(payload[8:], w, h)
                if rows is None:
                    print("decode-play: bad runs rect", file=sys.stderr)
                    return 1
            else:
                print(f"decode-play: bad codec {codec}", file=sys.stderr)
                return 1
            for row in range(h):
                base = (y + row) * width + x
                framebuffer[base:base + w] = rows[row]
            fb_hash = None
        elif family == 1 and kind == 3:
            if fb_hash is None:
                fb_hash = fnv(framebuffer)
            if pal_hash is None:
                pal_hash = fnv(palette)
            out.append(f"{frame_no} {tick} {width} {height} "
                       f"{fb_hash:016X} {pal_hash:016X}")
            frame_no += 1
        elif family == 1 and kind == 5:
            dy = struct.unpack("b", payload[:1])[0]
            if dy > 0:
                framebuffer[dy * width:] = framebuffer[:len(framebuffer) - dy * width]
                framebuffer[:dy * width] = b"\x00" * (dy * width)
            elif dy < 0:
                up = -dy
                framebuffer[:len(framebuffer) - up * width] = framebuffer[up * width:]
                framebuffer[len(framebuffer) - up * width:] = b"\x00" * (up * width)
            fb_hash = None
        elif family == 4 and kind == 0:
            tick = struct.unpack("<I", payload[:4])[0]
    sys.stdout.write("\n".join(out) + ("\n" if out else ""))
    print(f"decode-play: {frame_no} frames, {off}/{len(data)} bytes",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
