#!/usr/bin/env python3
"""Report basic tonal statistics for PNG screenshots.

Used to tune weather presets objectively instead of by eye: a preset is judged by
mean luminance, how much of the frame is clipped, and how much colour separation the
image has (a monochrome silhouette has almost none).

Usage: image_stats.py <file.png> [more.png ...]
"""

import struct
import sys
import zlib


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("{}: not a PNG".format(path))

    pos = 8
    width = height = depth = colour_type = None
    idat = bytearray()
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        chunk_type = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if chunk_type == b"IHDR":
            width, height, depth, colour_type = struct.unpack(">IIBB", payload[:10])
        elif chunk_type == b"IDAT":
            idat.extend(payload)
        elif chunk_type == b"IEND":
            break

    if depth != 8:
        raise SystemExit("{}: only 8-bit PNG is supported".format(path))

    channels = {0: 1, 2: 3, 4: 2, 6: 4}[colour_type]
    raw = zlib.decompress(bytes(idat))
    stride = width * channels
    previous = bytearray(stride)
    rows = []
    offset = 0

    for _ in range(height):
        filter_type = raw[offset]
        offset += 1
        line = bytearray(raw[offset:offset + stride])
        offset += stride

        if filter_type == 1:      # Sub
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif filter_type == 2:    # Up
            for i in range(stride):
                line[i] = (line[i] + previous[i]) & 0xFF
        elif filter_type == 3:    # Average
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + previous[i]) >> 1)) & 0xFF
        elif filter_type == 4:    # Paeth
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = previous[i]
                c = previous[i - channels] if i >= channels else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                if pa <= pb and pa <= pc:
                    predictor = a
                elif pb <= pc:
                    predictor = b
                else:
                    predictor = c
                line[i] = (line[i] + predictor) & 0xFF

        rows.append(bytes(line))
        previous = line

    return width, height, channels, rows


def stats(path):
    width, height, channels, rows = read_png(path)

    total = 0
    clipped = 0
    saturated = 0
    count = width * height

    for row in rows:
        for x in range(0, len(row), channels):
            if channels >= 3:
                r, g, b = row[x], row[x + 1], row[x + 2]
            else:
                r = g = b = row[x]
            lum = (r * 299 + g * 587 + b * 114) // 1000
            total += lum
            if lum >= 250:
                clipped += 1
            chroma = max(r, g, b) - min(r, g, b)
            if chroma >= 30:
                saturated += 1

    return {
        "file": path.split("/")[-1],
        "width": width,
        "height": height,
        "mean_luminance": total / count,
        "clipped_pct": 100.0 * clipped / count,
        "coloured_pct": 100.0 * saturated / count,
    }


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)

    print("{:<26} {:>8} {:>10} {:>10}".format("file", "mean", "clipped%", "colour%"))
    for path in sys.argv[1:]:
        s = stats(path)
        print("{:<26} {:>8.1f} {:>10.2f} {:>10.1f}".format(
            s["file"], s["mean_luminance"], s["clipped_pct"], s["coloured_pct"]))


if __name__ == "__main__":
    main()
