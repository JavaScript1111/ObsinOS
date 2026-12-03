import struct
import sys
import zlib
from pathlib import Path


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode_png(path):
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Input is not a PNG")
    pos, compressed = 8, bytearray()
    width = height = bit_depth = color_type = interlace = None
    while pos < len(data):
        size = struct.unpack_from(">I", data, pos)[0]
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + size]
        pos += size + 12
        if kind == b"IHDR":
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
        elif kind == b"IDAT":
            compressed.extend(chunk)
        elif kind == b"IEND":
            break

    if bit_depth != 8 or color_type not in (2, 6) or interlace != 0:
        raise ValueError("Use a non-interlaced 8-bit RGB or RGBA PNG")
    bpp = 3 if color_type == 2 else 4
    stride = width * bpp
    raw = zlib.decompress(compressed)
    pixels = bytearray(height * stride)
    previous = bytearray(stride)
    offset = 0
    for y in range(height):
        filt = raw[offset]
        offset += 1
        row = bytearray(raw[offset:offset + stride])
        offset += stride
        for i in range(stride):
            left = row[i - bpp] if i >= bpp else 0
            up = previous[i]
            upper_left = previous[i - bpp] if i >= bpp else 0
            if filt == 1:
                row[i] = (row[i] + left) & 255
            elif filt == 2:
                row[i] = (row[i] + up) & 255
            elif filt == 3:
                row[i] = (row[i] + ((left + up) >> 1)) & 255
            elif filt == 4:
                row[i] = (row[i] + paeth(left, up, upper_left)) & 255
            elif filt != 0:
                raise ValueError("Unsupported PNG filter")
        pixels[y * stride:(y + 1) * stride] = row
        previous = row
    return pixels, width, height, bpp


def convert(source, destination, dst_w, dst_h):
    pixels, src_w, src_h, bpp = decode_png(source)
    output = bytearray(dst_w * dst_h * 4)
    scale = max(dst_w / src_w, dst_h / src_h)
    crop_w, crop_h = dst_w / scale, dst_h / scale
    crop_x, crop_y = (src_w - crop_w) / 2, (src_h - crop_h) / 2
    for y in range(dst_h):
        sy = min(src_h - 1, max(0.0, crop_y + (y + 0.5) / scale - 0.5))
        y0, y1 = int(sy), min(int(sy) + 1, src_h - 1)
        fy = sy - y0
        for x in range(dst_w):
            sx = min(src_w - 1, max(0.0, crop_x + (x + 0.5) / scale - 0.5))
            x0, x1 = int(sx), min(int(sx) + 1, src_w - 1)
            fx = sx - x0
            p00 = (y0 * src_w + x0) * bpp
            p10 = (y0 * src_w + x1) * bpp
            p01 = (y1 * src_w + x0) * bpp
            p11 = (y1 * src_w + x1) * bpp
            dst = (y * dst_w + x) * 4
            for channel in range(3):
                source_channel = 2 - channel
                top = pixels[p00 + source_channel] * (1 - fx) + pixels[p10 + source_channel] * fx
                bottom = pixels[p01 + source_channel] * (1 - fx) + pixels[p11 + source_channel] * fx
                value = top * (1 - fy) + bottom * fy
                output[dst + channel] = int(value + 0.5)
            output[dst + 3] = 255
    Path(destination).write_bytes(output)


if __name__ == "__main__":
    if len(sys.argv) != 5:
        raise SystemExit("usage: png_to_bgra.py input.png output.bgra width height")
    convert(sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]))
