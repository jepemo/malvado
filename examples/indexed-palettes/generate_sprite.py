#!/usr/bin/env python3
"""Generate the tiny indexed-palettes example PNG with only Python's stdlib."""

import struct
import zlib
from pathlib import Path


WIDTH, HEIGHT = 32, 16
COLORS = {
    0: (0, 0, 0, 0),       # transparent
    1: (220, 48, 48, 255), # red
    2: (245, 205, 55, 255),# yellow
    3: (55, 100, 220, 255),# blue
}


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def main():
    rows = []
    for y in range(HEIGHT):
        row = bytearray([0])
        for x in range(WIDTH):
            frame, local_x = divmod(x, 16)
            dx, dy = local_x - 7.5, y - 7.5
            if dx * dx + (dy + frame) ** 2 < 42:
                row.extend(COLORS[1 + ((local_x // 5 + (y + frame * 2) // 5) % 3)])
            else:
                row.extend(COLORS[0])
        rows.append(row)
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">2I5B", WIDTH, HEIGHT, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
           + chunk(b"IEND", b""))
    output = Path(__file__).with_name("sprite.png")
    output.write_bytes(png)
    print(f"Wrote {output} ({len(png)} bytes)")


if __name__ == "__main__":
    main()
