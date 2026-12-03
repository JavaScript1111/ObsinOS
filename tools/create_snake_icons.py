from pathlib import Path
import math
import struct
import zlib

SCALE = 4
SIZE = 48
HI = SIZE * SCALE
BACKGROUND = (43, 56, 70)
BORDER = (76, 96, 113)
ARROW = (235, 244, 250)
ACCENT = (67, 221, 132)
OUT = Path("assets/snake")


def inside_polygon(x, y, points):
    inside = False
    j = len(points) - 1
    for i, (xi, yi) in enumerate(points):
        xj, yj = points[j]
        if ((yi > y) != (yj > y)) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


def canvas():
    pixels = bytearray(BACKGROUND * (HI * HI))
    cx = cy = HI / 2
    half = 21 * SCALE
    radius = 8 * SCALE
    for y in range(HI):
        for x in range(HI):
            qx = max(abs(x + 0.5 - cx) - (half - radius), 0)
            qy = max(abs(y + 0.5 - cy) - (half - radius), 0)
            dist = math.hypot(qx, qy)
            if abs(x + 0.5 - cx) <= half and abs(y + 0.5 - cy) <= half:
                color = BORDER if dist > radius - SCALE else BACKGROUND
                at = (y * HI + x) * 3
                pixels[at:at + 3] = bytes(color)
    return pixels


def paint_poly(pixels, points, color):
    pts = [(x * SCALE, y * SCALE) for x, y in points]
    min_x = max(0, int(min(x for x, _ in pts)) - 1)
    max_x = min(HI, int(max(x for x, _ in pts)) + 2)
    min_y = max(0, int(min(y for _, y in pts)) - 1)
    max_y = min(HI, int(max(y for _, y in pts)) + 2)
    rgb = bytes(color)
    for y in range(min_y, max_y):
        for x in range(min_x, max_x):
            if inside_polygon(x + 0.5, y + 0.5, pts):
                at = (y * HI + x) * 3
                pixels[at:at + 3] = rgb


def paint_line(pixels, a, b, color, width):
    ax, ay = a[0] * SCALE, a[1] * SCALE
    bx, by = b[0] * SCALE, b[1] * SCALE
    radius = width * SCALE / 2
    dx, dy = bx - ax, by - ay
    denom = dx * dx + dy * dy
    min_x = max(0, int(min(ax, bx) - radius - 1))
    max_x = min(HI, int(max(ax, bx) + radius + 2))
    min_y = max(0, int(min(ay, by) - radius - 1))
    max_y = min(HI, int(max(ay, by) + radius + 2))
    rgb = bytes(color)
    for y in range(min_y, max_y):
        for x in range(min_x, max_x):
            px, py = x + 0.5, y + 0.5
            t = 0 if denom == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / denom))
            if math.hypot(px - (ax + t * dx), py - (ay + t * dy)) <= radius:
                at = (y * HI + x) * 3
                pixels[at:at + 3] = rgb


def downsample(pixels):
    out = bytearray(SIZE * SIZE * 3)
    n = SCALE * SCALE
    for y in range(SIZE):
        for x in range(SIZE):
            dst = (y * SIZE + x) * 3
            for c in range(3):
                total = 0
                for sy in range(SCALE):
                    for sx in range(SCALE):
                        src = (((y * SCALE + sy) * HI) + x * SCALE + sx) * 3 + c
                        total += pixels[src]
                out[dst + c] = (total + n // 2) // n
    return out


def write_png(path, rgb):
    rows = bytearray()
    stride = SIZE * 3
    for y in range(SIZE):
        rows.append(0)
        rows.extend(rgb[y * stride:(y + 1) * stride])
    def chunk(kind, payload):
        return (struct.pack(">I", len(payload)) + kind + payload +
                struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF))
    data = b"\x89PNG\r\n\x1a\n"
    data += chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(bytes(rows), 9))
    data += chunk(b"IEND", b"")
    path.write_bytes(data)


def make_arrow(direction):
    points = [(24, 6), (42, 24), (32, 24), (32, 42),
              (16, 42), (16, 24), (6, 24)]
    for _ in range({"up": 0, "right": 1, "down": 2, "left": 3}[direction]):
        points = [(48 - y, x) for x, y in points]
    pixels = canvas()
    paint_poly(pixels, points, ARROW)
    return downsample(pixels)


def make_restart():
    pixels = canvas()
    points = [(31, 12), (35, 16), (37, 21), (36, 27), (33, 32),
              (28, 35), (22, 36), (17, 34), (13, 30), (11, 25),
              (11, 20), (13, 15), (17, 11)]
    for i in range(len(points) - 1):
        paint_line(pixels, points[i], points[i + 1], ACCENT, 4)
    paint_poly(pixels, [(29, 5), (42, 10), (31, 17)], ACCENT)
    return downsample(pixels)


def make_back():
    pixels = canvas()
    # A clear white X means close/leave; it cannot be mistaken for a plus.
    paint_line(pixels, (15, 15), (33, 33), ARROW, 7)
    paint_line(pixels, (33, 15), (15, 33), ARROW, 7)
    return downsample(pixels)


OUT.mkdir(parents=True, exist_ok=True)
for name in ("up", "right", "down", "left"):
    write_png(OUT / f"{name}.png", make_arrow(name))
write_png(OUT / "restart.png", make_restart())
write_png(OUT / "back.png", make_back())
