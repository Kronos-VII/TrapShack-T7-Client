# Draws the camos in data/armory and gets the calling cards and emblems ready for the game.
# Those come from art/ttu, exactly as they were handed over, and from art/approved.
# Run from the project folder: .tools/venv/Scripts/python.exe art/armory.py
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
from scipy import ndimage

OUT = Path('data/armory')
ART = Path('art/approved')
TTU = Path('art/ttu')
RED, DEEP, BLACK = (229, 9, 20), (104, 4, 10), (9, 7, 8)
ASH, WHITE, STEEL = (44, 40, 42), (236, 234, 232), (168, 168, 172)
S = 4  # shapes are drawn larger and made small, so that edges are smooth
rng = np.random.default_rng(7)


# ---- shapes, as white on black masks in a square ----
def polygon(size, polygons, holes=()):
    im = Image.new('L', (size * S, size * S))
    d = ImageDraw.Draw(im)
    for p in polygons:
        d.polygon([(x * size * S, y * size * S) for x, y in p], fill=255)
    for p in holes:
        d.polygon([(x * size * S, y * size * S) for x, y in p], fill=0)
    return im.resize((size, size), Image.LANCZOS)


def leaflet(angle, length, width, teeth=9):
    right, left = [], []
    for i in range(teeth * 2 + 1):
        t = i / (teeth * 2)
        w = width * math.sin(math.pi * min(1, t ** 0.72)) ** 0.9 * (1 - 0.25 * t)
        if i % 2:  # the teeth point to the tip
            w *= 1.22
        back = 0.022 if i % 2 == 0 else -0.012
        right.append((w, length * t + (back if 0 < i < teeth * 2 else 0)))
        left.append((-w, right[-1][1]))
    a = math.radians(angle)
    turn = lambda p: (p[0] * math.cos(a) + p[1] * math.sin(a), p[0] * math.sin(a) - p[1] * math.cos(a))
    return [turn(p) for p in right + left[::-1]]


LEAFLETS = [(0, 0.62, 0.064), (33, 0.55, 0.058), (-33, 0.55, 0.058), (66, 0.42, 0.049), (-66, 0.42, 0.049),
            (102, 0.25, 0.034), (-102, 0.25, 0.034)]
CENTRE = (0.5, 0.70)


def leaf(size, veins=True):
    at = lambda ps: [(CENTRE[0] + x, CENTRE[1] + y) for x, y in ps]
    mask = polygon(size, [at(leaflet(*l)) for l in LEAFLETS] + [[(0.488, 0.68), (0.512, 0.68), (0.530, 0.97), (0.508, 0.975)]])
    if veins:
        lines = Image.new('L', (size * S, size * S), 255)
        d = ImageDraw.Draw(lines)
        for angle, length, width in LEAFLETS:
            a = math.radians(angle)
            u = (math.sin(a), -math.cos(a))
            n = (-u[1], u[0])
            p = lambda t, w=0: ((CENTRE[0] + u[0] * length * t + n[0] * w) * size * S, (CENTRE[1] + u[1] * length * t + n[1] * w) * size * S)
            d.line([p(0.06), p(0.92)], fill=40, width=max(1, int(size * S * 0.0062)))
            for k in range(2, 8):
                t = k / 9
                for side in (-1, 1):
                    d.line([p(t), p(t + 0.10, side * width * 0.62 * math.sin(math.pi * t ** 0.72))], fill=90, width=max(1, int(size * S * 0.0034)))
        mask = ImageChops.multiply(mask, lines.resize((size, size), Image.LANCZOS))
    return mask


def mirror4(p):
    q = p + [(1 - x, y) for x, y in p[::-1]]
    return [q, [(y, x) for x, y in q], [(1 - y, 1 - x) for x, y in q], [(x, 1 - y) for x, y in q]]


def cross(size, long=False):
    # A gothic cross: arms that flare into three points around a round centre.
    arm = [(0.5, 0.02), (0.462, 0.085), (0.452, 0.125), (0.415, 0.105), (0.352, 0.118), (0.372, 0.160), (0.360, 0.205),
           (0.405, 0.198), (0.440, 0.215), (0.456, 0.265), (0.440, 0.330), (0.412, 0.385), (0.40, 0.5)]
    mask = polygon(size, mirror4(arm))
    d = Image.new('L', (size * S, size * S), 255)
    e = ImageDraw.Draw(d)
    k = size * S
    w = max(1, int(k * 0.011))
    for turn in range(4):
        r = lambda x, y: [(x, y), (y, x), (1 - y, 1 - x), (x, 1 - y)][turn] if turn != 2 else (1 - y, x)
        line = lambda *ps: e.line([(r(*p)[0] * k, r(*p)[1] * k) for p in ps], fill=0, width=w, joint='curve')
        line((0.5, 0.075), (0.5, 0.355))
        line((0.478, 0.150), (0.425, 0.150), (0.395, 0.160))
        line((0.522, 0.150), (0.575, 0.150), (0.605, 0.160))
        line((0.470, 0.345), (0.480, 0.250), (0.5, 0.205), (0.520, 0.250), (0.530, 0.345))
    for radius in (0.092, 0.058):
        e.ellipse([(0.5 - radius) * k, (0.5 - radius) * k, (0.5 + radius) * k, (0.5 + radius) * k], outline=0, width=w)
    e.polygon([(x * k, y * k) for x, y in ((0.5, 0.455), (0.545, 0.5), (0.5, 0.545), (0.455, 0.5))], fill=0)
    mask = ImageChops.multiply(mask, d.resize((size, size), Image.LANCZOS))
    if long:  # the lower arm reaches further
        top, low = mask.crop((0, 0, size, size // 2)), mask.crop((0, size // 2, size, size))
        tall = Image.new('L', (size, int(size * 1.32)))
        tall.paste(top, (0, 0))
        tall.paste(low.resize((size, tall.height - size // 2), Image.LANCZOS), (0, size // 2))
        side = Image.new('L', (tall.height, tall.height))
        side.paste(tall, ((tall.height - size) // 2, 0))
        mask = side.resize((size, size), Image.LANCZOS)
    return mask


def ttu(size):
    # The lettering of the Tweak Utility, in a square.
    logo = Image.open(TTU / 'TTU-Emblem-Transparent-2048x2048.png').getchannel('A')
    logo = logo.crop(logo.getbbox())
    side = int(logo.width * 1.04)
    out = Image.new('L', (side, side))
    out.paste(logo, ((side - logo.width) // 2, (side - logo.height) // 2))
    return out.resize((size, size), Image.LANCZOS)


def ape(size):
    k = size * S
    im = Image.new('L', (k, k))
    d = ImageDraw.Draw(im)
    e = lambda x, y, rx, ry, f=255: d.ellipse([(x - rx) * k, (y - ry) * k, (x + rx) * k, (y + ry) * k], fill=f)
    p = lambda ps, f=0: d.polygon([(x * k, y * k) for x, y in ps], fill=f)
    e(0.5, 0.40, 0.33, 0.33); e(0.5, 0.60, 0.36, 0.30); e(0.13, 0.46, 0.09, 0.12); e(0.87, 0.46, 0.09, 0.12)
    e(0.13, 0.46, 0.045, 0.07, 0); e(0.87, 0.46, 0.045, 0.07, 0)
    for m in (1, -1):  # brow and eyes
        x = lambda v: 0.5 + m * v
        p([(x(0.03), 0.42), (x(0.29), 0.33), (x(0.27), 0.42), (x(0.17), 0.49), (x(0.05), 0.47)])
        p([(x(0.09), 0.445), (x(0.22), 0.405), (x(0.17), 0.462)], 255)
        e(x(0.045), 0.60, 0.026, 0.018, 0)
    d.arc([0.24 * k, 0.50 * k, 0.76 * k, 0.80 * k], 20, 160, fill=0, width=int(k * 0.026))
    d.arc([0.20 * k, 0.51 * k, 0.80 * k, 0.99 * k], 195, 250, fill=0, width=int(k * 0.018))
    d.arc([0.20 * k, 0.51 * k, 0.80 * k, 0.99 * k], 290, 345, fill=0, width=int(k * 0.018))
    return im.resize((size, size), Image.LANCZOS)


# ---- surfaces that repeat without a seam ----
def noise(size, cells, seed=0):
    r = np.random.default_rng(seed)
    grid = r.random((cells, cells))
    t = np.arange(size) * cells / size
    i, f = t.astype(int), t % 1
    f = f * f * f * (f * (f * 6 - 15) + 10)
    j = (i + 1) % cells
    rows = grid[i][:, i] * (1 - f) + grid[i][:, j] * f
    low = grid[j][:, i] * (1 - f) + grid[j][:, j] * f
    return rows * (1 - f[:, None]) + low * f[:, None]


def cloud(size, cells=4, octaves=6, seed=0, gain=0.5):
    out, total, a = np.zeros((size, size)), 0, 1
    for o in range(octaves):
        if cells * 2 ** o > size // 2:
            break
        out += a * noise(size, cells * 2 ** o, seed * 97 + o)
        total += a
        a *= gain
    return out / total


def bend(field, dx, dy, amount):
    n = field.shape[0]
    y, x = np.mgrid[0:n, 0:n]
    fx, fy = x + (dx - 0.5) * amount * n, y + (dy - 0.5) * amount * n
    x0, y0 = np.floor(fx).astype(int), np.floor(fy).astype(int)
    tx, ty = fx - x0, fy - y0
    g = lambda a, b: field[b % n, a % n]
    return (g(x0, y0) * (1 - tx) + g(x0 + 1, y0) * tx) * (1 - ty) + (g(x0, y0 + 1) * (1 - tx) + g(x0 + 1, y0 + 1) * tx) * ty


def stretch(a, low=2, high=98):
    lo, hi = np.percentile(a, (low, high))
    return np.clip((a - lo) / (hi - lo), 0, 1)


def ramp(t, stops):
    t = np.clip(t, 0, 1)
    ks = [k for k, _ in stops]
    return np.stack([np.interp(t, ks, [c[i] for _, c in stops]) for i in range(3)], -1)


def picture(a):
    return Image.fromarray(np.clip(a, 0, 255).astype('uint8'))


def swirl(size, seed, amount=0.5, cells=3):
    a = cloud(size, cells, 5, seed)
    once = bend(a, cloud(size, 3, 4, seed + 1), cloud(size, 3, 4, seed + 2), amount)
    return bend(once, cloud(size, 5, 4, seed + 3), cloud(size, 5, 4, seed + 4), amount * 0.6)


def stars(size, count, seed, big=0.05):
    r = np.random.default_rng(seed)
    a = np.zeros((size, size))
    for _ in range(count):
        x, y, s = r.integers(size), r.integers(size), 0.55 + 1.6 * r.random() ** 6 + (2.2 if r.random() < big else 0)
        n = int(s * 4) + 1
        gy, gx = np.mgrid[-n:n + 1, -n:n + 1]
        g = np.exp(-(gx ** 2 + gy ** 2) / (2 * s * s)) * (0.3 + 0.7 * r.random())
        a[np.ix_((y + np.arange(-n, n + 1)) % size, (x + np.arange(-n, n + 1)) % size)] += g
    return np.clip(a, 0, 1)


def scatter(size, stamp, places):
    # Puts a stamp on a tile, carrying on at the other side where it leaves it.
    im = Image.new('L', (size, size))
    for x, y, scale, angle in places:
        w = max(8, int(scale))
        s = stamp.resize((w, w), Image.LANCZOS).rotate(angle, Image.BICUBIC, expand=True)
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                at = (int(x - s.width / 2 + ox), int(y - s.height / 2 + oy))
                if at[0] < size and at[1] < size and at[0] + s.width > 0 and at[1] + s.height > 0:
                    box = Image.new('L', (size, size))
                    box.paste(s, at)
                    im = ImageChops.lighter(im, box)
    return im


def spread(size, count, low, high, seed, gap=0.8):
    # Places that keep their distance, also across the edges.
    r = np.random.default_rng(seed)
    out = []
    for step in range(9000):
        if len(out) >= count:
            break
        s = high + (low - high) * (step / 9000) ** 0.5
        x, y = r.random(2) * size
        far = all(math.hypot((x - a + size / 2) % size - size / 2, (y - b + size / 2) % size - size / 2) > (s + c) / 2 * gap for a, b, c, _ in out)
        if far:
            out.append((x, y, s, r.uniform(-60, 60)))
    return out


def lay(base, mask, colour):
    m = np.asarray(mask, float)[..., None] / 255
    return base * (1 - m) + (np.asarray(colour, float) * m)


def grow(mask, by):
    n = mask.width
    wide = Image.new('L', (n * 3, n * 3))
    for i in range(3):
        for j in range(3):
            wide.paste(mask, (i * n, j * n))
    wide = wide.filter(ImageFilter.GaussianBlur(by)).point(lambda v: min(255, v * 5))
    return wide.crop((n, n, n * 2, n * 2))


def grain(size, seed, amount=9):
    return (cloud(size, 64, 3, seed) - 0.5)[..., None] * 2 * amount


def lift(im, power=0.72, colour=1.18):
    a = np.asarray(im.convert('RGB'), float) / 255
    a = a ** power
    grey = a.mean(-1, keepdims=True)
    return picture((grey + (a - grey) * colour) * 255)


def save(name, im, quality=92):
    OUT.mkdir(parents=True, exist_ok=True)
    if name.endswith('.jpg'):
        im.convert('RGB').save(OUT / name, quality=quality, subsampling=0)
    else:
        im.save(OUT / name, optimize=True)
    return im


# ---- camos ----
def camos(n=1024):
    made = {}
    # Smoke in grey. The game gives it its colour.
    s = swirl(n, 11, 0.62)
    folds = 1 - np.abs(2 * swirl(n, 23, 0.7) - 1)
    smoke = stretch(s, 25, 99.7) ** 1.7 * 0.8 + stretch(folds, 55, 99.9) ** 3 * stretch(s, 15, 95) * 0.7
    made['matter_e.png'] = picture(np.repeat((smoke * 225)[..., None], 3, -1))
    made['sparks_e.png'] = picture(np.repeat((stars(n, 520, 5) * 90)[..., None], 3, -1))

    # Red Nebula
    a, b = stretch(swirl(n, 31, 0.55), 1, 97), stretch(swirl(n, 47, 0.75, 4), 25, 99.5)
    dust = stretch(swirl(n, 59, 0.5, 4), 20, 95)
    gas = ramp(a ** 1.12, [(0, (3, 1, 3)), (0.30, (38, 2, 10)), (0.55, (128, 6, 16)), (0.78, (226, 22, 26)), (0.93, (255, 64, 48)), (1, (255, 128, 96))])
    gas = gas * (0.45 + 0.55 * dust[..., None]) + ramp(b ** 2.6, [(0, (0, 0, 0)), (0.6, (62, 2, 34)), (1, (190, 26, 74))]) * 0.75
    # On a gun it glows, so there the dark lanes have to be much darker.
    # Drawn twice as fine there too, as a gun shows only a small part of it.
    fine = picture(255 * (gas.clip(0, 255) / 255) ** 2.0).resize((n // 2, n // 2), Image.LANCZOS)
    made['nebula_e.png'] = Image.new('RGB', (n, n))
    for i in range(4):
        made['nebula_e.png'].paste(fine, (i % 2 * n // 2, i // 2 * n // 2))
    made['nebula_e.png'] = ImageChops.lighter(made['nebula_e.png'], picture(np.repeat(stars(n, 700, 73, 0.10)[..., None] * 340, 3, -1)))
    dots = stars(n, 900, 71, 0.03)[..., None] * np.array([255, 214, 200])
    made['stars_e.png'] = picture(dots)
    made['nebula_flat'] = picture(gas + dots)

    # Red and black weed
    big = spread(n, 26, 90, 300, 3, 0.80)
    l1 = scatter(n, leaf(320), big)
    s1 = scatter(n, leaf(320, False), big)
    back = scatter(n, leaf(320, False), spread(n, 40, 100, 260, 9, 0.62))
    ground = np.zeros((n, n, 3)) + np.array(BLACK) + stretch(swirl(n, 13, 0.5))[..., None] * np.array([26, 5, 7])
    ground = lay(ground, back, (62, 5, 9))
    ground = lay(ground, grow(s1, 5), BLACK)
    tone = ramp(cloud(n, 5, 4, 15), [(0.3, (150, 5, 12)), (0.6, (229, 9, 20)), (0.8, (255, 44, 44))])
    m = np.asarray(l1, float)[..., None] / 255
    weed = ground * (1 - m) + tone * m
    made['weed_c.png'] = picture(weed + grain(n, 16))
    glow = np.asarray(s1, float) / 255
    edge = np.clip(np.asarray(grow(s1, 3), float) / 255 - glow * 0.92, 0, 1)
    veins = np.clip(glow - np.asarray(l1, float) / 255, 0, 1)
    made['weed_e.png'] = picture((edge + veins * 1.2 + glow * 0.10)[..., None] * np.array([255, 26, 30]))

    # Red ape: soft blobs in four reds with faces between them
    ground = np.zeros((n, n, 3)) + np.array((150, 8, 16))
    for i, colour in enumerate(((229, 9, 20), (64, 4, 8), BLACK)):
        f = bend(cloud(n, 5, 2, 200 + i * 7), cloud(n, 6, 2, 300 + i), cloud(n, 6, 2, 400 + i), 0.10)
        mask = picture(np.clip((f - np.percentile(f, 62)) * 26000 + 128, 0, 255))
        ground = lay(ground, mask, colour)
    faces = spread(n, 9, 170, 200, 21, 1.35)
    faces = [(x, y, s, a / 3) for x, y, s, a in faces]
    head = Image.new('L', (400, 400)); d = ImageDraw.Draw(head)
    fm = scatter(n, ape(400), faces)
    solid = ape(400).filter(ImageFilter.MaxFilter(31)).filter(ImageFilter.GaussianBlur(5)).point(lambda v: 255 if v > 100 else 0)
    ground = lay(ground, scatter(n, solid, faces), BLACK)
    ground = lay(ground, fm, (232, 24, 32))
    made['ape_c.png'] = picture(ground + grain(n, 17, 5))

    # Gothic crosses in silver on black leather, and in black on white
    step = n // 4
    places = [(x * step + (step // 2 if y % 2 else 0), y * step + step // 2, 268 if (x + y) % 2 else 214, 0) for y in range(4) for x in range(4)]
    cm = scatter(n, cross(300), places)
    between = scatter(n, cross(300), [(x + step // 2, y, 62, 45) for x, y, _, _ in places])
    shine = 0.55 + 0.45 * np.sin((np.mgrid[0:n, 0:n][0] * 8 + np.mgrid[0:n, 0:n][1] * 4) * 2 * np.pi / n)
    silver = np.array(STEEL) * 0.62 + shine[..., None] * 120
    hide = np.array((15, 13, 14)) + (cloud(n, 48, 3, 77)[..., None] - 0.5) * 26
    m = np.asarray(cm, float)[..., None] / 255
    dark = lay(hide, grow(cm, 6), (74, 3, 8)) * (1 - m) + silver * m
    made['cross_black_c.png'] = picture(lay(dark, between, RED))
    pearl = np.array((214, 212, 210)) + (cloud(n, 6, 5, 78)[..., None] - 0.5) * 34
    light = lay(pearl, grow(cm, 4), (150, 148, 150))
    made['cross_white_c.png'] = picture(lay(lay(light, cm, (20, 18, 19)), between, (188, 8, 18)))
    made['cross_g.png'] = picture(np.repeat((np.asarray(ImageChops.lighter(cm, between), float) * 0.55 + 95)[..., None], 3, -1))

    # TTU, letters in rows
    word = ttu(400)
    # Every other row is turned round: guns lay the pattern on either way up.
    rows = [(x * n / 3 + (n / 6 if y % 2 else 0), y * n / 8 + n / 16, 300, 180 * (y % 2)) for y in range(8) for x in range(3)]
    a = scatter(n, word, [p for i, p in enumerate(rows) if i % 3])
    b = scatter(n, word, [p for i, p in enumerate(rows) if not i % 3])
    ground = np.array(BLACK) + stretch(swirl(n, 83, 0.6), 30, 99)[..., None] ** 2 * np.array([92, 4, 10])
    ground = lay(ground, ImageChops.offset(ImageChops.lighter(a, b), 5, 6), (0, 0, 0))
    made['ttu_c.png'] = picture(lay(lay(ground, a, RED), b, (196, 192, 192)) + grain(n, 84, 7))

    # TrapShack: the T7 of the logo over red smoke
    t7 = t7_mark(420)
    places = spread(n, 15, 190, 300, 29, 0.86)
    tile = picture(np.array(BLACK) + stretch(swirl(n, 91, 0.62), 25, 99.5)[..., None] ** 1.8 * np.array([176, 6, 14])).convert('RGBA')
    wide = Image.new('RGBA', (n * 3, n * 3))
    for i in range(9):
        wide.paste(tile, (i % 3 * n, i // 3 * n))
    for number, (x, y, size, angle) in enumerate(places):
        t = t7.resize((int(size),) * 2, Image.LANCZOS).rotate(angle / 4 + 180 * (number % 2), Image.BICUBIC, expand=True)
        for i in range(9):  # drawn on nine tiles, of which the middle one is whole
            layer = Image.new('RGBA', wide.size)
            layer.paste(t, (int(x - t.width / 2) + i % 3 * n, int(y - t.height / 2) + i // 3 * n))
            wide.alpha_composite(layer)
    made['trapshack_c.png'] = wide.crop((n, n, 2 * n, 2 * n)).convert('RGB')

    # Hellfire: cracks that glow
    r = np.random.default_rng(12)
    points = r.random((46, 2))
    y, x = np.mgrid[0:n, 0:n] / n
    wx, wy = x + (cloud(n, 6, 4, 101) - 0.5) * 0.11, y + (cloud(n, 6, 4, 102) - 0.5) * 0.11
    first, second = np.full((n, n), 9.0), np.full((n, n), 9.0)
    for px, py in points:
        q = np.hypot((wx - px + 0.5) % 1 - 0.5, (wy - py + 0.5) % 1 - 0.5)
        second = np.where(q < first, first, np.minimum(second, q))
        first = np.minimum(first, q)
    gap = second - first
    heat = np.exp(-gap / 0.0075) + 0.34 * np.exp(-gap / 0.030)
    heat *= 0.45 + 0.75 * stretch(cloud(n, 5, 4, 103))
    made['hell_e.png'] = picture(ramp(heat, [(0, (0, 0, 0)), (0.22, (62, 1, 3)), (0.5, (214, 10, 12)), (0.8, (255, 70, 24)), (1, (255, 190, 120))]))
    rock = 14 + 34 * cloud(n, 12, 6, 104) * np.clip(gap / 0.03, 0.2, 1)
    made['hell_c.png'] = picture(np.repeat(rock[..., None], 3, -1) * np.array([1.05, 0.92, 0.92]))
    return made


# Around the red T7 in its part of the wordmark, without the lettering below.
T7_BOX = (680, 40, 1440, 430)
T7_EDGE = [(0, 0), (1, 0), (1, .22), (.665, .72), (.526, .878), (.408, .977), (.395, .897), (.197, .84), (.155, .833),
           (.115, .885), (.085, .885), (0, .615)]


def t7_mark(size):
    part = np.asarray(Image.open('art/menu/wordmark.webp').convert('RGBA').crop(T7_BOX)).astype(float)
    alpha = part[..., 3:4] / 255
    colour = part[..., :3]
    red = np.clip((colour[..., 0] - colour[..., 1:3].max(-1) - 26) / 40, 0, 1)
    part = np.dstack([colour, alpha[..., 0] * red * 255])
    im = Image.fromarray(part.astype('uint8'))
    # The lettering below reaches into the lower corners.
    keep = Image.new('L', im.size)
    ImageDraw.Draw(keep).polygon([(x * im.width, y * im.height) for x, y in T7_EDGE], fill=255)
    im.putalpha(ImageChops.multiply(im.getchannel('A'), keep.filter(ImageFilter.GaussianBlur(1))))
    im = im.crop(im.getchannel('A').point(lambda v: 255 if v > 90 else 0).getbbox())
    side = int(max(im.size) * 1.04)
    out = Image.new('RGBA', (side, side))
    out.paste(im, ((side - im.width) // 2, (side - im.height) // 2))
    return out.resize((size, size), Image.LANCZOS)


# ---- emblems ----
# The game draws an emblem as layers: a shape each, filled with one colour that may run into a second,
# or with one of its materials, which are pictures. These are the shapes, from the back to the front.
BLACK_FILL = ((8, 7, 8), (8, 7, 8))
RED_FILL, CUT_FILL = (RED, RED), ((139, 8, 17), (139, 8, 17))
NO_FILL = ((255, 255, 255), (255, 255, 255))
TTU_LAYERS = [('ttu_cut', CUT_FILL), ('ttu_main', RED_FILL)]
EMBLEMS = [
    ('mascot', 'TrapShack Mascot', [('mascot', NO_FILL, 'mascot')]),
    ('ttu_black', 'TTU Black', [('square', ((0, 0, 0), (0, 0, 0)))] + TTU_LAYERS),
    ('ttu_clear', 'TTU Transparent', TTU_LAYERS),
    ('trapshack', 'JS TrapShack', [
        ('trapshack_base', BLACK_FILL), ('trapshack_main', ((176, 6, 14), (110, 2, 8))),
        ('trapshack_bright', ((255, 40, 40), (240, 16, 22))), ('trapshack_white', ((236, 230, 230), (190, 184, 184)))]),
]


def fit(im, size, part=0.90):
    box = im.getchannel('A').point(lambda v: 255 if v > 8 else 0).getbbox()
    im = im.crop(box)
    k = size * part / max(im.size)
    im = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.LANCZOS)
    out = Image.new('RGBA', (size, size))
    out.paste(im, ((size - im.width) // 2, (size - im.height) // 2))
    return out


def channels(im):
    a = np.asarray(im.convert('RGBA'), float)
    return [a[..., i] for i in range(4)]


def shapes():
    r, g, b, alpha = channels(fit(Image.open(ART / 'js-trapshack-badge.webp').convert('RGBA'), 1024, 0.96))
    solid = alpha / 255
    # How far a pixel is from black, from red and from dark red, as edges that can be cut at a half.
    made = {'trapshack_base': distance(solid), 'trapshack_main': distance(solid * np.clip(r / 150, 0, 1)),
            'trapshack_bright': distance(solid * np.clip(r / 390, 0, 1)),
            'trapshack_white': distance(solid * np.clip(np.minimum(g, b) / 220, 0, 1))}
    # The two reds of the lettering never touch, so each part belongs to one of them.
    r, g, b, alpha = channels(Image.open(TTU / 'TTU-Emblem-Transparent-2048x2048.png'))
    for name, one in (('ttu_main', r > 184), ('ttu_cut', r <= 184)):
        made[name] = distance(alpha / 255 * one, 1024, 40)
    made['mascot'] = distance(channels(Image.open(TTU / 'TTU-Leaf-Mascot-Transparent.png'))[3] / 255, 1024)
    made['square'] = Image.new('RGBA', (16, 16), (255, 255, 255, 255))
    made['none'] = Image.new('RGBA', (16, 16), (0, 0, 0, 255))
    return made


def distance(cut, n=512, reach=20):
    # The game cuts a picture at half of its brightness, so brightness has to say how far the edge is.
    # That keeps the edge sharp at any size.
    cut = ndimage.gaussian_filter(cut, 0.8)
    inside = cut > 0.5
    labels, count = ndimage.label(inside)
    if count:  # specks would only flicker
        sizes = ndimage.sum_labels(inside, labels, np.arange(count + 1))
        inside &= (sizes > 60)[labels]
    away = ndimage.distance_transform_edt(inside) - ndimage.distance_transform_edt(~inside)
    near = np.abs(away) < 2  # between pixels the picture itself knows best
    away = np.where(near, np.clip((cut - 0.5) * 4, -2, 2), away)
    grey = picture(127.5 + away * 127.5 / reach).resize((n, n), Image.LANCZOS)
    return Image.merge('RGBA', (grey, grey, grey, Image.new('L', (n, n), 255)))


def under_the_shape(picture):
    """The game draws a layer's picture a touch larger than its shape, and lower and further right (measured in it)."""
    room = 32
    grown = Image.fromarray(np.pad(np.asarray(picture), ((room, room), (room, room), (0, 0)), mode='edge'))
    return grown.transform(picture.size, Image.AFFINE, (1.0121, 0, room + 2.71, 0, 1.0121, room + 3.43), Image.BICUBIC)


def without_edge(path):
    # The colours of a picture carried on past its outline, which the shape cuts out. Nothing shines through there.
    a = np.asarray(Image.open(path).convert('RGBA'))
    solid = a[..., 3] > 250
    nearest = ndimage.distance_transform_edt(~solid, return_distances=False, return_indices=True)
    return Image.fromarray(a[..., :3][tuple(nearest)])


# ---- the list the game reads ----
# A camo borrows the surface of one the game has: "like" is that one's number.
# Textures go by their place in the material, values by their register.
MATTER = ('mc/mtl_wpn_t7_camo_darkmater_epic', 7)
FLAT = ('mc/mtl_t7_camo_contagious', 13)
CAMOS = [
    ('matter', 'Red Matter', MATTER, {9: 'matter_e.jpg', 10: 'matter_e.jpg'},
     {16: [0.055, 0, 0.0004], 18: [1, 0.05, 0.02, 512], 20: [0.045, 0.0001, 0.0002, 1], 27: [0.13, 0.0002, 0.0006, 1]}),
    ('nebula', 'Red Nebula', MATTER, {9: 'nebula_e.jpg', 10: 'nebula_e.jpg', 11: 'stars_e.jpg'},
     {16: [0.010, 0, 0.0008], 18: [2.4, 1.6, 1.6, 512], 20: [0.050, 0.012, 0.070, 1], 27: [0.016, 0.001, 0.022, 1]}),
    ('kush', 'Red Kush', FLAT, {6: 'weed_c.jpg'}, {}),
    ('glow', 'Kush Matter', MATTER, {9: 'weed_e.jpg', 10: 'matter_e.jpg'},
     {16: [0.010, 0, 0], 20: [0.42, 0.20, 0.20, 1], 27: [0.05, 0, 0.0002, 1]}),
    ('ape', 'Red Ape', FLAT, {6: 'ape_c.jpg'}, {}),
    ('cross_black', 'Black Cross', FLAT, {6: 'cross_black_c.jpg', 4: 'cross_g.png'}, {}),
    ('cross_white', 'White Cross', FLAT, {6: 'cross_white_c.jpg', 4: 'cross_g.png'}, {}),
    ('ttu', 'TTU', FLAT, {6: 'ttu_c.jpg'}, {}),
    ('trapshack', 'TrapShack', FLAT, {6: 'trapshack_c.jpg'}, {}),
    ('hell', 'Hellfire', MATTER, {8: 'hell_c.jpg', 9: 'hell_e.jpg', 10: 'matter_e.jpg'},
     {16: [0.006, 0, 0], 20: [0.40, 0.26, 0.20, 1], 27: [0.03, 0, 0, 1]}),
]
LIFTED = ('weed_c.png', 'ape_c.png', 'ttu_c.png', 'trapshack_c.png')
CAMO_PICTURES = {'matter': 'matter_e.png', 'nebula': 'nebula_flat', 'kush': 'weed_c.png', 'glow': 'weed_e.png', 'hell': 'hell_e.png'}
# Numbers the game has but shows nobody: copies of one tournament camo and blank cards.
CAMO_SLOTS = [91, 92, 94, 100, 101, 102, 108, 110, 114, 115]
CARDS = [(685, 'ttu_black', 'TTU Black & Red', 'TTU-Calling-Card-Black-2048x512.png'),
         (687, 'ttu_smoke', 'TTU Crimson Smoke', 'TTU-Mascot-Smoky-Calling-Card-2048x512.png')]
# Whoever still wears a card that is gone gets the first of these.
OLD_CARDS = [684, 693, 695, 701, 703, 707, 708]
# Saved emblems hold these numbers, so none is ever used for something else. "none" is what is left of old ones.
SHAPES = {'none': [32, 33, 34, 57, 60, 64, 68, 77, 80, 345, 346, 347, 348, *range(352, 361)],
          'trapshack_main': [45], 'trapshack_base': [349], 'trapshack_bright': [350], 'trapshack_white': [351],
          'mascot': [361], 'square': [362], 'ttu_cut': [363], 'ttu_main': [364]}
OFFERED = {'trapshack_main': 'JS TrapShack'}  # in the emblem editor, too
# A material the game has but shows nobody.
MATERIALS = {'mascot': 33}
HOSTS = ['pistol_kard_camo1', 'pistol_kard_camo2', 'pistol_kard_camo3', 'shotty_870mcs_camo1', 'shotty_870mcs_camo2',
         'shotty_870mcs_camo3', 'shield_camo1', 'shield_camo2', 'shield_camo3', 'knife_base_camo2']

def listing():
    out = {'camos': [], 'rows': [], 'texts': {}}

    def row(table, kind, column, number, cells):
        out['rows'].append({'table': f'gamedata/{table}.csv', 'type_column': 1 - column, 'type': kind, 'id_column': column,
                            'id': str(number), 'cells': {str(k): v for k, v in cells.items()}})

    def text(kind, name, words):
        key = f'TRAPSHACK_{kind}_{name}'.upper()
        out['texts'][key] = words
        return key

    for slot, host, (name, words, (base, like), textures, values) in zip(CAMO_SLOTS, HOSTS, CAMOS):
        key = text('camo', name, words)
        out['camos'].append({'slot': slot, 'host': f'mc/mtl_t6_wpn_{host}', 'base': base, 'like': like,
                             'textures': {str(k): v for k, v in textures.items()}, 'values': {str(k): v for k, v in values.items()}})
        row('weapons/common/weaponoptions', 'camo', 0, slot, {4: str(slot + 1)})
        row('weapons/common/attachmenttable', 'camo', 0, slot, {3: key, 6: f'trapshack_item_camo_{name}', 7: key, 8: key, 21: ''})
    for slot, name, words, _ in CARDS:
        row('emblems/backgrounds', 'background', 1, slot, {3: f'trapshack_item_card_{name}', 4: text('card', name, words), 10: '', 11: ''})
    for slot in OLD_CARDS:
        row('emblems/backgrounds', 'background', 1, slot, {3: f'trapshack_item_card_{CARDS[0][1]}'})
        out['rows'][-1]['hidden'] = True
    out['shapes'] = []
    for number, name in sorted((n, name) for name, numbers in SHAPES.items() for n in numbers):
        if name in OFFERED:
            row('emblems/emblemicons', 'decal', 1, number,
                {3: f'trapshack_item_shape_{name}', 4: text('icon', name, OFFERED[name]), 8: 'icon'})
        else:
            out['shapes'].append({'id': number, 'image': f'trapshack_item_shape_{name}'})
    out['materials'] = [{'id': number, 'image': f'trapshack_item_material_{name}'} for name, number in MATERIALS.items()]
    for name, words, _ in EMBLEMS:
        out['texts'][f'EM_TS_{name.upper()}'] = words
    return out


def emblem_script():
    lines = ['-- Written by art/armory.py: our ready-made emblems, layers from the back to the front.',
             '-- A layer is its shape, the colour at the top, the one at the bottom, and a material if it has one.', 'return {']
    for name, _, layers in EMBLEMS:
        short = f'TS_{name.upper()}'
        assert len(short) <= 15  # the game's room for it, after the EM_ it puts in front
        lines.append(f'  {{ name = "{short}", layers = {{')
        for shape, (top, low), *material in layers:
            numbers = [SHAPES[shape][0], *top, *low] + [MATERIALS[m] for m in material]
            lines.append(f"    {{ {', '.join(map(str, numbers))} }},")
        lines.append('  } },')
    return '\n'.join(lines + ['}', ''])


def main():
    c = camos()
    for name, im in c.items():
        if '_' in name and name.endswith('.png'):
            if name.endswith('_g.png'):
                save(name, im.convert('RGB'))
            else:
                save(name.replace('.png', '.jpg'), lift(im) if name in LIFTED else im)
    for name, im in shapes().items():
        save(f'shape_{name}.png', im)
    save('material_mascot.png', under_the_shape(without_edge(TTU / 'TTU-Leaf-Mascot-Transparent.png')))
    for _, name, _, source in CARDS:
        im = Image.open(TTU / source)
        assert im.getchannel('A').getextrema() == (255, 255)
        save(f'card_{name}.png', im.convert('RGB'))
    for name, *_ in CAMOS:
        im = c[CAMO_PICTURES.get(name, name + '_c.png')].convert('RGB')
        part = 640 if name not in ('nebula', 'matter') else 1024
        im = im.crop((1024 - part, 1024 - part, 1024, 1024)).resize((256, 256), Image.LANCZOS)
        if name == 'matter':
            grey = np.asarray(im, float)[..., :1] / 225
            im = picture(ramp(grey[..., 0] ** 0.8, [(0, (8, 1, 2)), (0.35, (120, 3, 10)), (0.75, (236, 20, 28)), (1, (255, 170, 160))]))
        save(f'camo_{name}.png', im)
    (OUT / 'armory.json').write_text(json.dumps(listing(), indent=1) + '\n', encoding='utf-8')
    Path('data/ui_scripts/armory/emblems.lua').write_text(emblem_script(), encoding='utf-8')


if __name__ == '__main__':
    main()
