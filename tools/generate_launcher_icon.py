import math
import struct
import sys
import zlib
from pathlib import Path

WIDTH = 106
HEIGHT = 128
SCALE = 4


class Canvas:
    def __init__(self, width, height, background):
        self.width = width
        self.height = height
        self.pixels = bytearray([background]) * (width * SCALE * height * SCALE)

    def set(self, x, y, value):
        if 0 <= x < self.width * SCALE and 0 <= y < self.height * SCALE:
            self.pixels[y * self.width * SCALE + x] = value

    def rounded_rect(self, x0, y0, x1, y1, radius, value):
        left = max(0, int(x0 * SCALE))
        top = max(0, int(y0 * SCALE))
        right = min(self.width * SCALE, int(x1 * SCALE))
        bottom = min(self.height * SCALE, int(y1 * SCALE))
        r = radius * SCALE
        for y in range(top, bottom):
            for x in range(left, right):
                cx = min(max(x, left + r), right - r - 1)
                cy = min(max(y, top + r), bottom - r - 1)
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    self.set(x, y, value)

    def polygon(self, points, value):
        scaled = [(x * SCALE, y * SCALE) for x, y in points]
        left = max(0, int(min(x for x, _ in scaled)))
        right = min(self.width * SCALE, int(max(x for x, _ in scaled)) + 1)
        top = max(0, int(min(y for _, y in scaled)))
        bottom = min(self.height * SCALE, int(max(y for _, y in scaled)) + 1)
        for y in range(top, bottom):
            for x in range(left, right):
                inside = False
                previous = len(scaled) - 1
                for current in range(len(scaled)):
                    xi, yi = scaled[current]
                    xj, yj = scaled[previous]
                    if (yi > y) != (yj > y):
                        crossing = (xj - xi) * (y - yi) / (yj - yi) + xi
                        if x < crossing:
                            inside = not inside
                    previous = current
                if inside:
                    self.set(x, y, value)

    def line(self, x0, y0, x1, y1, width, value):
        x0 *= SCALE
        y0 *= SCALE
        x1 *= SCALE
        y1 *= SCALE
        radius = width * SCALE / 2
        left = max(0, int(min(x0, x1) - radius))
        right = min(self.width * SCALE, int(max(x0, x1) + radius) + 1)
        top = max(0, int(min(y0, y1) - radius))
        bottom = min(self.height * SCALE, int(max(y0, y1) + radius) + 1)
        dx = x1 - x0
        dy = y1 - y0
        length_squared = dx * dx + dy * dy
        for y in range(top, bottom):
            for x in range(left, right):
                if length_squared == 0:
                    distance_squared = (x - x0) ** 2 + (y - y0) ** 2
                else:
                    position = ((x - x0) * dx + (y - y0) * dy) / length_squared
                    position = min(1, max(0, position))
                    nearest_x = x0 + position * dx
                    nearest_y = y0 + position * dy
                    distance_squared = (x - nearest_x) ** 2 + (y - nearest_y) ** 2
                if distance_squared <= radius * radius:
                    self.set(x, y, value)

    def finish(self):
        output = bytearray(WIDTH * HEIGHT)
        for y in range(HEIGHT):
            for x in range(WIDTH):
                total = 0
                for sy in range(SCALE):
                    start = (y * SCALE + sy) * self.width * SCALE + x * SCALE
                    total += sum(self.pixels[start:start + SCALE])
                output[y * WIDTH + x] = (total + SCALE * SCALE // 2) // (SCALE * SCALE)
        return output


def star_points(cx, cy, outer, inner):
    points = []
    for index in range(10):
        angle = -math.pi / 2 + index * math.pi / 5
        radius = outer if index % 2 == 0 else inner
        points.append((cx + math.cos(angle) * radius, cy + math.sin(angle) * radius))
    return points


def make_icon(focused):
    background = 25 if focused else 245
    cover = 230 if focused else 45
    page = 35 if focused else 255
    lines = 220 if focused else 150
    star = 255 if focused else 70
    canvas = Canvas(WIDTH, HEIGHT, 255 if not focused else 0)
    canvas.rounded_rect(2, 2, 104, 126, 18, background)
    canvas.polygon(star_points(53, 21, 15, 6.5), star)
    canvas.polygon([(14, 40), (45, 45), (53, 52), (61, 45), (92, 40),
                    (92, 94), (61, 101), (53, 110), (45, 101), (14, 94)], cover)
    canvas.polygon([(19, 44), (45, 49), (45, 96), (19, 89)], page)
    canvas.polygon([(61, 49), (87, 44), (87, 89), (61, 96)], page)
    canvas.line(53, 52, 53, 106, 3, cover)
    for offset in (0, 9, 18):
        canvas.line(25, 55 + offset, 41, 58 + offset, 2, lines)
        canvas.line(65, 58 + offset, 81, 55 + offset, 2, lines)
    return canvas.finish()


def write_bmp(path, pixels):
    stride = (WIDTH + 3) & ~3
    image_size = stride * HEIGHT
    pixel_offset = 14 + 124 + 1024
    file_size = pixel_offset + image_size
    header = struct.pack('<2sIHHI', b'BM', file_size, 0, 0, pixel_offset)
    dib = struct.pack('<IiiHHIIiiII', 124, WIDTH, HEIGHT, 1, 8, 0,
                      image_size, 8722, 8722, 256, 256)
    dib += struct.pack('<IIII', 0xF800, 0x07E0, 0x001F, 0)
    dib += struct.pack('<I', 0x73524742)
    dib += bytes(36)
    dib += bytes(12)
    dib += struct.pack('<IIII', 2, 0, 0, 0)
    palette = b''.join(struct.pack('<BBBB', value, value, value, 0) for value in range(256))
    rows = bytearray()
    for y in range(HEIGHT - 1, -1, -1):
        row = pixels[y * WIDTH:(y + 1) * WIDTH]
        rows += row
        rows += bytes(stride - WIDTH)
    data = header + dib + palette + rows
    assert len(header + dib + palette) == pixel_offset
    assert len(data) == 14986
    path.write_bytes(data)


def png_chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)


def write_png(path, width, height, pixels):
    raw = b''.join(b'\x00' + pixels[y * width:(y + 1) * width] for y in range(height))
    data = b'\x89PNG\r\n\x1a\n'
    data += png_chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0))
    data += png_chunk(b'IDAT', zlib.compress(raw, 9))
    data += png_chunk(b'IEND', b'')
    path.write_bytes(data)


def main():
    root = Path(__file__).resolve().parent.parent
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else root / 'dist' / 'icons'
    output.mkdir(parents=True, exist_ok=True)
    normal = make_icon(False)
    focused = make_icon(True)
    write_bmp(output / 'pocketbook-storygraph.bmp', normal)
    write_bmp(output / 'pocketbook-storygraph_f.bmp', focused)
    preview_width = WIDTH * 2 + 10
    preview = bytearray([128]) * (preview_width * HEIGHT)
    for y in range(HEIGHT):
        preview[y * preview_width:y * preview_width + WIDTH] = normal[y * WIDTH:(y + 1) * WIDTH]
        start = y * preview_width + WIDTH + 10
        preview[start:start + WIDTH] = focused[y * WIDTH:(y + 1) * WIDTH]
    write_png(output / 'preview.png', preview_width, HEIGHT, preview)
    for name in ('pocketbook-storygraph.bmp', 'pocketbook-storygraph_f.bmp'):
        data = (output / name).read_bytes()
        assert data[:2] == b'BM'
        assert struct.unpack_from('<I', data, 10)[0] == 1162
        assert struct.unpack_from('<IiiH', data, 14) == (124, WIDTH, HEIGHT, 1)
        assert struct.unpack_from('<H', data, 28)[0] == 8
    print(output / 'pocketbook-storygraph.bmp')
    print(output / 'pocketbook-storygraph_f.bmp')
    print(output / 'preview.png')


if __name__ == '__main__':
    main()
