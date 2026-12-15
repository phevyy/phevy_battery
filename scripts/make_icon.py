"""Draws res/app.ico (a rounded green battery with a bolt) at 16-256 px. Standard library only.

    python scripts/make_icon.py
"""
import os
import struct
import zlib


def render(size):
    ss = 4  # supersampling
    n = size * ss
    px = [[(0, 0, 0, 0)] * size for _ in range(size)]

    def inside_round_rect(x, y, x0, y0, x1, y1, r):
        if x < x0 or x > x1 or y < y0 or y > y1:
            return False
        cx = min(max(x, x0 + r), x1 - r)
        cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r

    def in_bolt(x, y):
        # bolt polygon in unit coordinates of the body
        poly = [(0.56, 0.18), (0.30, 0.55), (0.47, 0.55), (0.40, 0.84), (0.68, 0.43), (0.51, 0.43), (0.60, 0.18)]
        inside = False
        j = len(poly) - 1
        for i in range(len(poly)):
            xi, yi = poly[i]
            xj, yj = poly[j]
            if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
                inside = not inside
            j = i
        return inside

    body = (0.06, 0.22, 0.86, 0.78)
    for py in range(size):
        for pxl in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    x = (pxl * ss + sx + 0.5) / n
                    y = (py * ss + sy + 0.5) / n
                    c = None
                    if inside_round_rect(x, y, 0.87, 0.40, 0.96, 0.60, 0.03):
                        c = (40, 200, 120)
                    if inside_round_rect(x, y, *body, 0.12):
                        c = (40, 200, 120)
                        bx = (x - body[0]) / (body[2] - body[0])
                        by = (y - body[1]) / (body[3] - body[1])
                        if in_bolt(bx, by):
                            c = (255, 255, 255)
                    if c:
                        acc[0] += c[0]; acc[1] += c[1]; acc[2] += c[2]; acc[3] += 255
            cnt = ss * ss
            a = acc[3] // cnt
            if a:
                k = acc[3] // 255
                px[py][pxl] = (acc[0] // k, acc[1] // k, acc[2] // k, a)
    return px


def png(size, px):
    raw = b"".join(b"\x00" + b"".join(struct.pack("BBBB", *p) for p in row) for row in px)
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    sizes = [16, 20, 24, 32, 48, 64, 256]
    images = [png(s, render(s)) for s in sizes]
    out = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    for s, img in zip(sizes, images):
        out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(img), offset)
        offset += len(img)
    out += b"".join(images)
    path = os.path.join(os.path.dirname(__file__), "..", "res", "app.ico")
    with open(path, "wb") as f:
        f.write(out)
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    main()
