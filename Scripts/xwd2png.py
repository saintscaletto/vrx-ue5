#!/usr/bin/env python3
"""Convert an XWD dump to PNG without ImageMagick.

Usage: xwd2png.py <input.xwd> <output.png>
Supports the 24/32-bit TrueColor dumps produced by `xwd -root` on modern Xorg.
"""

import struct
import sys
import zlib


def read_xwd(path):
    with open(path, "rb") as handle:
        data = handle.read()

    header_size = struct.unpack(">I", data[0:4])[0]
    file_version = struct.unpack(">I", data[4:8])[0]
    if file_version != 7:
        raise SystemExit("unsupported XWD version {}".format(file_version))

    pixmap_width = struct.unpack(">I", data[8:12])[0]
    pixmap_height = struct.unpack(">I", data[12:16])[0]
    xoffset = struct.unpack(">i", data[16:20])[0]
    byte_order = struct.unpack(">I", data[20:24])[0]
    bitmap_unit = struct.unpack(">I", data[24:28])[0]
    bitmap_bit_order = struct.unpack(">I", data[28:32])[0]
    bitmap_pad = struct.unpack(">I", data[32:36])[0]
    bits_per_pixel = struct.unpack(">I", data[36:40])[0]
    bytes_per_line = struct.unpack(">I", data[40:44])[0]
    visual_class = struct.unpack(">I", data[44:48])[0]

    # The header we need is a fixed-point format; header_size is authoritative.
    pixels = data[header_size:]
    return {
        "width": pixmap_width,
        "height": pixmap_height,
        "xoffset": xoffset,
        "byte_order": byte_order,
        "bitmap_unit": bitmap_unit,
        "bitmap_bit_order": bitmap_bit_order,
        "bitmap_pad": bitmap_pad,
        "bits_per_pixel": bits_per_pixel,
        "bytes_per_line": bytes_per_line,
        "visual_class": visual_class,
        "pixels": pixels,
    }


def to_rgb(info):
    width = info["width"]
    height = info["height"]
    bpl = info["bytes_per_line"]
    bpp = info["bits_per_pixel"]
    big_endian = info["byte_order"] == 1
    pixels = info["pixels"]

    if info["visual_class"] not in (4, 5):  # TrueColor, DirectColor
        raise SystemExit("unsupported visual class {}".format(info["visual_class"]))

    rows = []
    for y in range(height):
        start = y * bpl
        line = pixels[start:start + width * (bpp // 8)]
        if not big_endian:
            # Little-endian dump: bytes inside each pixel are BGRA.
            line = b"".join(line[i:i + bpp // 8][::-1] for i in range(0, len(line), bpp // 8))
        rows.append(line)
    return rows


def write_png(path, width, height, rows):
    raw = bytearray()
    for row in rows:
        raw.append(0)  # filter type: none
        for x in range(width):
            pixel = row[x * 4:x * 4 + 4]
            b, g, r = pixel[0], pixel[1], pixel[2]
            raw.extend((r, g, b))

    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload
                + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    png += chunk(b"IEND", b"")

    with open(path, "wb") as handle:
        handle.write(png)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    info = read_xwd(sys.argv[1])
    rows = to_rgb(info)
    write_png(sys.argv[2], info["width"], info["height"], rows)
    print("wrote {} ({}x{})".format(sys.argv[2], info["width"], info["height"]))


if __name__ == "__main__":
    main()
