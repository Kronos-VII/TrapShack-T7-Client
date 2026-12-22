# Draws the camos, calling cards and emblems in data/armory.
# Run from the project folder: .tools/venv/Scripts/python.exe art/armory.py
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
from scipy import ndimage

OUT = Path('data/armory')
ART = Path('art/approved')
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


# Cut like the blades of the T7 logo.
def blade_t(x, w, lean=0.10):
    return [[(x - 0.03 + lean, 0.13), (x + w + 0.05 + lean, 0.08), (x + w - 0.035 + lean, 0.255), (x + 0.045 + lean, 0.275)],
            [(x + w * 0.42 + lean, 0.20), (x + w * 0.80 + lean, 0.19), (x + w * 0.52, 0.70), (x + w * 0.02, 0.95), (x + w * 0.22, 0.66)]]


def blade_u(x, w, lean=0.10):
    return [[(x + lean + 0.01, 0.16), (x + w * 0.40 + lean, 0.12), (x + w * 0.33 + 0.02, 0.66), (x + w * 0.42, 0.735), (x + w * 0.56, 0.68),
             (x + w * 0.68 + lean, 0.13), (x + w * 1.12 + lean, 0.05), (x + w * 0.96 + 0.01, 0.74), (x + w * 0.56, 0.90), (x + w * 0.12, 0.88), (x - 0.02, 0.72)]]


def ttu(size):
    return polygon(size, blade_t(0.0, 0.26) + blade_t(0.29, 0.26) + blade_u(0.62, 0.27)).resize((size, size), Image.LANCZOS)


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


def smooth(points, n=14):
    out = []
    for i in range(len(points)):
        a, b, c, d = (np.array(points[(i + j) % len(points)], float) for j in (-1, 0, 1, 2))
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)))
    return out


def bong(size):
    # Colour on nothing: dark glass, red water, a leaf on the front.
    k = size * S
    im = Image.new('RGBA', (k, k))
    P = lambda ps: [(x * k, y * k) for x, y in ps]
    body = [(0.435, 0.10), (0.435, 0.50), (0.27, 0.80), (0.255, 0.90), (0.29, 0.94), (0.71, 0.94), (0.745, 0.90), (0.73, 0.80), (0.565, 0.50), (0.565, 0.10)]
    stem = [(0.665, 0.66), (0.705, 0.70), (0.845, 0.555), (0.805, 0.515)]
    bowl = [(0.765, 0.475), (0.90, 0.445), (0.885, 0.56), (0.825, 0.575)]
    lip = [(0.405, 0.065), (0.595, 0.065), (0.595, 0.115), (0.405, 0.115)]
    shape = Image.new('L', (k, k))
    d = ImageDraw.Draw(shape)
    for p in (body, stem, bowl, lip):
        d.polygon(P(p), fill=255)
    shape = shape.filter(ImageFilter.GaussianBlur(k * 0.006)).point(lambda v: 255 if v > 127 else 0)
    outer = shape.filter(ImageFilter.GaussianBlur(k * 0.012)).point(lambda v: 255 if v > 30 else 0).filter(ImageFilter.GaussianBlur(S * 0.6))
    inner = shape.filter(ImageFilter.GaussianBlur(k * 0.010)).point(lambda v: 255 if v > 222 else 0)
    y, x = np.mgrid[0:k, 0:k] / k
    glass = np.zeros((k, k, 3)) + np.array(BLACK) + (np.clip(1 - np.abs(x - 0.42) * 6, 0, 1) ** 2)[..., None] * 60
    water = (y > 0.665 + 0.006 * np.sin(x * 60))[..., None]
    red = np.array(DEEP) + (np.array(RED) - np.array(DEEP)) * np.clip((0.96 - y) * 3.4, 0, 1)[..., None] + (np.clip(1 - np.abs(x - 0.36) * 9, 0, 1) ** 2)[..., None] * 40
    glass = np.where(water, red, glass)
    im.paste(Image.new('RGBA', (k, k), RED + (255,)), (0, 0), outer)
    im.paste(Image.fromarray(np.clip(glass, 0, 255).astype('uint8')).convert('RGBA'), (0, 0), inner)
    d = ImageDraw.Draw(im)
    for yy in (0.165, 0.50):  # rings on the neck
        d.rounded_rectangle([0.405 * k, yy * k, 0.595 * k, (yy + 0.032) * k], radius=k * 0.012, fill=RED)
    d.rounded_rectangle([0.462 * k, 0.225 * k, 0.480 * k, 0.465 * k], radius=k * 0.008, fill=(255, 150, 150, 255))
    for bx, by, r in ((0.40, 0.80, 0.013), (0.61, 0.76, 0.016), (0.64, 0.85, 0.010), (0.36, 0.87, 0.009), (0.56, 0.71, 0.008)):
        d.ellipse([(bx - r) * k, (by - r) * k, (bx + r) * k, (by + r) * k], outline=(255, 190, 190, 255), width=int(k * 0.004))
    l = leaf(int(k * 0.25 / S), False).resize((int(k * 0.25),) * 2, Image.LANCZOS)
    im.paste(Image.new('RGBA', l.size, WHITE + (255,)), (int(k * 0.375), int(k * 0.685)), l)
    ember = Image.new('RGBA', (k, k))
    ImageDraw.Draw(ember).ellipse([0.775 * k, 0.42 * k, 0.895 * k, 0.49 * k], fill=(255, 120, 60, 255))
    im.alpha_composite(ember.filter(ImageFilter.GaussianBlur(k * 0.006)))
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
    rows = [(x * n / 4 + (n / 8 if y % 2 else 0), y * n / 6 + n / 12, 205, 180 * (y % 2)) for y in range(6) for x in range(4)]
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


T7_EDGE = [(0, 0), (1, 0), (1, 0.55), (0.53, 0.97), (0.36, 0.90), (0.19, 1), (0, 1)]


def t7_mark(size):
    logo = Image.open('data/menus/logo.png').convert('RGBA')
    a = np.asarray(logo).copy()
    w, h = logo.size
    # Only the red T7 above the lettering.
    part = a[: int(h * 0.375), int(w * 0.30): int(w * 0.66)].astype(float)
    alpha = part[..., 3:4] / 255
    colour = np.where(alpha > 0.02, part[..., :3] / np.maximum(alpha, 0.02), 0).clip(0, 255)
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


# ---- emblem pictures ----
def coloured(mask, top, low):
    n = mask.width
    t = np.linspace(0, 1, n)[:, None, None]
    c = np.array(top) * (1 - t) + np.array(low) * t
    im = picture(np.broadcast_to(c, (n, n, 3))).convert('RGBA')
    im.putalpha(mask)
    return im


def outlined(im, *rings):
    # Rings around the shape, the inner one first.
    n = im.width
    total = Image.new('RGBA', (n, n))
    for width, colour in reversed(rings):
        a = im.getchannel('A').filter(ImageFilter.GaussianBlur(width * 0.55)).point(lambda v: min(255, v * 9))
        ring = Image.new('RGBA', (n, n), colour + (255,))
        ring.putalpha(a)
        total.alpha_composite(ring)
    total.alpha_composite(im)
    return total


def fit(im, size, part=0.90):
    box = im.getchannel('A').point(lambda v: 255 if v > 8 else 0).getbbox()
    im = im.crop(box)
    k = size * part / max(im.size)
    im = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.LANCZOS)
    out = Image.new('RGBA', (size, size))
    out.paste(im, ((size - im.width) // 2, (size - im.height) // 2))
    return out


def filled(mask):
    # The shape without its engraved lines.
    return mask.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.MinFilter(9)).point(lambda v: 255 if v > 100 else v)


def emblems(n=512):
    k = n * 2
    made = {}
    red_leaf = coloured(leaf(k), (255, 36, 40), (168, 5, 14))
    dark = Image.new('RGBA', (k, k), BLACK + (255,)); dark.putalpha(leaf(k, False))
    dark.alpha_composite(red_leaf)
    made['leaf'] = outlined(dark, (14, BLACK), (30, RED))
    made['t7'] = outlined(fit(t7_mark(k), k, 0.8), (14, BLACK), (26, (120, 6, 12)))
    word = coloured(ttu(k), (255, 40, 42), (150, 4, 12))
    made['ttu'] = outlined(fit(word, k, 0.80), (16, BLACK), (30, RED))
    made['trapshack'] = Image.open(ART / 'js-trapshack-badge.webp').convert('RGBA')
    for name, metal, line, ring in (('cross_red', ((255, 40, 42), (120, 4, 10)), BLACK, RED), ('cross_white', ((255, 255, 255), (176, 176, 182)), (22, 20, 21), WHITE)):
        c = cross(int(k * 0.84), True)
        c = fit(coloured(c, *metal), k, 0.82)
        under = Image.new('RGBA', (k, k), line + (255,)); under.putalpha(filled(c.getchannel('A')))
        under.alpha_composite(c)
        made[name] = outlined(under, (16, line), (30, ring))
    b = fit(bong(k), k, 0.86)
    made['bong'] = outlined(b, (14, BLACK))
    face = coloured(ape(k), (240, 20, 28), (150, 4, 12))
    solid = Image.new('RGBA', (k, k), BLACK + (255,)); solid.putalpha(filled(ape(k)).filter(ImageFilter.MaxFilter(41)))
    solid.alpha_composite(face)
    made['ape'] = outlined(solid, (8, BLACK), (24, RED))
    # A skull with a leaf behind it
    skull = Image.open('data/menus/icon_skull.png').convert('RGBA')
    skull = fit(skull, int(k * 0.50), 1.0)
    a = skull.getchannel('A')
    white = coloured(a, (250, 246, 244), (178, 170, 170))
    back = Image.new('RGBA', (k, k))
    back.alpha_composite(made['leaf'])
    room = Image.new('RGBA', (k, k))
    plate = Image.new('RGBA', white.size, BLACK + (255,)); plate.putalpha(filled(a.filter(ImageFilter.MaxFilter(21)).filter(ImageFilter.MinFilter(5))))
    plate.alpha_composite(white)
    room.alpha_composite(plate, (int(k * 0.25), int(k * 0.46)))
    back.alpha_composite(outlined(room, (14, BLACK)))
    made['skull'] = back
    # White leaf on a red disc
    disc = Image.new('RGBA', (k, k)); d = ImageDraw.Draw(disc)
    d.ellipse([k * .04, k * .04, k * .96, k * .96], fill=WHITE + (255,)); d.ellipse([k * .065, k * .065, k * .935, k * .935], fill=BLACK + (255,)); d.ellipse([k * .10, k * .10, k * .90, k * .90], fill=RED + (255,))
    disc.alpha_composite(outlined(fit(coloured(leaf(k), WHITE, (214, 210, 208)), k, 0.62), (12, BLACK)))
    made['leaf_white'] = disc
    return {name: fit(im, k, 0.96) for name, im in made.items()}


# The game draws an emblem as layers: a shape each, filled with one colour that may run into a second.
# These cut each picture above into such shapes, from the back to the front.
RED_FILL, DEEP_FILL = ((255, 30, 36), (150, 4, 12)), ((176, 6, 14), (110, 2, 8))
BLACK_FILL = ((8, 7, 8), (8, 7, 8))
WHITE_FILL = ((255, 255, 255), (186, 184, 188))
LAYERS = {
    'leaf': [('main', RED_FILL)],
    't7': [('main', DEEP_FILL), ('bright', ((255, 44, 44), (224, 14, 22)))],
    'ttu': [('main', RED_FILL)],
    'trapshack': [('main', DEEP_FILL), ('bright', ((255, 40, 40), (240, 16, 22))), ('white', ((236, 230, 230), (190, 184, 184)))],
    'cross_red': [('main', RED_FILL)],
    'cross_white': [('main', WHITE_FILL)],
    'bong': [('main', RED_FILL), ('white', WHITE_FILL)],
    'ape': [('main', RED_FILL)],
    'skull': [('main', RED_FILL), ('white', WHITE_FILL)],
    'leaf_white': [('main', ((236, 14, 22), (196, 6, 14))), ('white', WHITE_FILL)],
}


def shapes(im, n=512):
    a = np.asarray(im.convert('RGBA'), float)
    r, g, b, alpha = (a[..., i] for i in range(4))
    solid = alpha / 255
    # How far a pixel is from black, from red and from dark red, as edges that can be cut at a half.
    cuts = {'base': solid, 'main': solid * np.clip(r / 150, 0, 1), 'bright': solid * np.clip(r / 390, 0, 1),
            'white': solid * np.clip(np.minimum(g, b) / 220, 0, 1)}
    return {name: distance(cut, n) for name, cut in cuts.items()}


def distance(cut, n, reach=20):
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


# ---- calling cards ----
def cards(camo, icon, size=(960, 240)):
    w, h = size
    made = {}

    def smoke_strip(seed, colour, dark=BLACK):
        f = stretch(swirl(w, seed, 0.6), 22, 99.6)[(w - h) // 2:(w + h) // 2]
        return picture(np.array(dark) + f[..., None] ** 1.7 * (np.array(colour) - np.array(dark))).convert('RGBA')

    def finish(im, colour=RED):
        shade = np.ones((h, w))
        x = np.abs(np.linspace(-1, 1, w))[None, :] ** 6; y = np.abs(np.linspace(-1, 1, h))[:, None] ** 4
        shade = 1 - 0.55 * np.clip(x + y, 0, 1)
        im = picture(np.asarray(im.convert('RGB'), float) * shade[..., None])
        d = ImageDraw.Draw(im)
        d.rectangle([0, 0, w - 1, h - 1], outline=colour, width=4)
        return im

    def put(im, name, height, at, glow=RED, angle=0):
        i = icon[name].resize((height, height), Image.LANCZOS).rotate(angle, Image.BICUBIC, expand=True)
        full = Image.new('RGBA', im.size)
        full.alpha_composite(i, (int(at - i.width / 2), int((h - i.height) / 2))) if i.height <= h and at - i.width / 2 >= 0 else full.paste(i, (int(at - i.width / 2), int((h - i.height) / 2)))
        light = Image.new('RGBA', im.size, glow + (255,)); light.putalpha(full.getchannel('A').filter(ImageFilter.GaussianBlur(16)).point(lambda v: int(v * 0.6)))
        im.alpha_composite(light)
        im.alpha_composite(full)

    # The lettering of the banner, without the sign next to it.
    banner = Image.open(ART / 'js-trapshack-banner.webp').convert('RGB')
    part = banner.crop((342, 6, 342 + 1294, 337))
    made['trapshack'] = finish(part.resize((int(1294 * h / 331), h), Image.LANCZOS).crop((18, 0, 18 + 920, h)).resize(size, Image.LANCZOS))

    im = smoke_strip(211, (190, 6, 16))
    word = coloured(ttu(800), (255, 48, 48), (170, 4, 14))
    word = word.crop(word.getchannel('A').getbbox())
    word = word.resize((430, 176), Image.LANCZOS)
    full = Image.new('RGBA', size); full.alpha_composite(word, (265, 30))
    im.alpha_composite(Image.composite(Image.new('RGBA', size, (0, 0, 0, 255)), Image.new('RGBA', size), full.getchannel('A').filter(ImageFilter.GaussianBlur(9)).point(lambda v: min(255, v * 3))))
    edge = full.getchannel('A').filter(ImageFilter.MaxFilter(7)); im.paste(Image.new('RGBA', size, WHITE + (255,)), (0, 0), edge)
    im.alpha_composite(full)
    put(im, 'cross_red', 190, 130, angle=0); put(im, 'cross_red', 190, w - 130)
    made['ttu'] = finish(im)

    # Leaf, bong, leaf, with real room for smoke
    im = smoke_strip(233, (150, 5, 13))
    rise = stretch(swirl(w, 241, 0.75), 45, 99.7)[(w - h) // 2:(w + h) // 2] ** 1.6
    for at, s, a in ((90, 210, 24), (260, 150, -14), (w - 260, 150, 14), (w - 90, 210, -24)):
        put(im, 'leaf', s, at, angle=a)
    veil = Image.new('RGBA', size, (232, 214, 214, 255)); veil.putalpha(picture(rise * 120).convert('L'))
    im.alpha_composite(veil)
    put(im, 'bong', 226, w // 2)
    made['session'] = finish(im)

    im = smoke_strip(251, (205, 7, 16))
    put(im, 't7', 214, w // 2)
    d = ImageDraw.Draw(im)
    for m in (0, 1):
        for i in range(5):
            x = 60 + i * 52
            p = [(x + 26, 78), (x + 48, 78), (x + 18, 162), (x - 4, 162)]
            d.polygon([(w - a - 10 if m else a, b) for a, b in p], fill=RED + (int(90 + 33 * i),))
    made['t7'] = finish(im)

    tile = camo['weed_c.png'].resize((620, 620), Image.LANCZOS)
    strip = Image.new('RGB', size); strip.paste(tile, (0, -160)); strip.paste(tile, (620, -160))
    made['leaves'] = finish(strip)
    for name, source in (('cross_black', 'cross_black_c.png'), ('cross_white', 'cross_white_c.png')):
        tile = camo[source].resize((640, 640), Image.LANCZOS)
        strip = Image.new('RGB', size); strip.paste(tile, (0, -80)); strip.paste(tile, (640, -80))
        strip = strip.convert('RGBA')
        band = Image.new('RGBA', size); ImageDraw.Draw(band).ellipse([w / 2 - 230, -120, w / 2 + 230, h + 120], fill=(BLACK if name == 'cross_black' else WHITE) + (235,))
        strip.alpha_composite(band.filter(ImageFilter.GaussianBlur(44)))
        put(strip, 'cross_red' if name == 'cross_black' else 'cross_white', 224, w // 2, RED if name == 'cross_black' else (90, 88, 90))
        made[name] = finish(strip, RED if name == 'cross_black' else WHITE)
    neb = camo['nebula_flat'].resize((960, 960), Image.LANCZOS).crop((0, 330, 960, 570)).convert('RGBA')
    made['nebula'] = finish(neb)
    main = Image.open(ART / 'main.webp').convert('RGB')
    made['horde'] = main
    return made, finish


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
CARD_SLOTS = [684, 685, 687, 693, 695, 701, 703, 707, 708]
# Pictures left over from Black Ops II medals and signs.
ICON_SLOTS = [32, 33, 34, 45, 57, 60, 64, 68, 77, 80]
# The first number after the game's own pictures.
FIRST_SHAPE = 345
# What the pictures are called in the editor, where they have no colour of their own.
SHAPES = {'leaf': 'Kush Leaf', 'cross_red': 'Cross', 'cross_white': 'Bold Cross', 'ape': 'Ape', 'leaf_white': 'Leaf Badge'}
HOSTS = ['pistol_kard_camo1', 'pistol_kard_camo2', 'pistol_kard_camo3', 'shotty_870mcs_camo1', 'shotty_870mcs_camo2',
         'shotty_870mcs_camo3', 'shield_camo1', 'shield_camo2', 'shield_camo3', 'knife_base_camo2']
CARDS = [('trapshack', 'JS TrapShack'), ('ttu', 'TTU'), ('session', 'Smoke Session'), ('t7', 'T7'), ('leaves', 'Red Kush'),
         ('cross_black', 'Black Cross'), ('cross_white', 'White Cross'), ('nebula', 'Red Nebula'), ('horde', 'Black Ops III')]
ICONS = [('leaf', 'Red Leaf'), ('t7', 'T7'), ('ttu', 'TTU'), ('trapshack', 'JS TrapShack'), ('cross_red', 'Red Cross'),
         ('cross_white', 'White Cross'), ('bong', 'Bong'), ('ape', 'Red Ape'), ('skull', 'Kush Skull'), ('leaf_white', 'White Leaf')]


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
    for slot, (name, words) in zip(CARD_SLOTS, CARDS):
        row('emblems/backgrounds', 'background', 1, slot, {3: f'trapshack_item_card_{name}', 4: text('card', name, words), 10: '', 11: ''})
    for slot, (name, words) in zip(ICON_SLOTS, ICONS):
        row('emblems/emblemicons', 'decal', 1, slot, {3: f'trapshack_item_shape_{name}_main',
                                                      4: text('icon', name, SHAPES.get(name, words)), 8: 'icon'})
    # The other shapes of our emblems, which the editor does not offer on their own.
    number = FIRST_SHAPE
    out['shapes'], out['emblems'] = [], []
    for slot, (name, words) in zip(ICON_SLOTS, ICONS):
        layers = []
        for part, fill in [('base', BLACK_FILL)] + LAYERS[name]:
            icon = slot
            if part != 'main':
                icon, number = number, number + 1
                out['shapes'].append({'id': icon, 'image': f'trapshack_item_shape_{name}_{part}'})
            layers.append({'icon': icon, 'from': list(fill[0]), 'to': list(fill[1])})
        # The game puts EM_ in front, and has room for 15 letters.
        short = f'TS_{name}'.upper()[:15]
        out['texts']['EM_' + short] = words
        out['emblems'].append({'name': short, 'layers': layers})
    return out


def emblem_script(emblems):
    lines = ['-- Written by art/armory.py: our ready-made emblems, layers from the back to the front.', 'return {']
    for e in emblems:
        lines.append(f"  {{ name = \"{e['name']}\", layers = {{")
        for one in e['layers']:
            colours = ', '.join(str(v) for v in one['from'] + one['to'])
            lines.append(f"    {{ {one['icon']}, {colours} }},")
        lines.append('  } },')
    return '\n'.join(lines + ['}', ''])


def main():
    c = camos()
    e = emblems()
    k, finish = cards(c, e)
    k['horde'] = finish(crop_horde(k['horde']).convert('RGBA'))
    for name, im in c.items():
        if '_' in name and name.endswith('.png'):
            if name.endswith('_g.png'):
                save(name, im.convert('RGB'))
            else:
                save(name.replace('.png', '.jpg'), lift(im) if name in LIFTED else im)
    for name, im in e.items():
        for part, shape in shapes(im).items():
            if part == 'base' or part in dict(LAYERS[name]):
                save(f'shape_{name}_{part}.png', shape)
    for name, im in k.items():
        save(f'card_{name}.png', im.convert('RGB'))
    for name, *_ in CAMOS:
        im = c[CAMO_PICTURES.get(name, name + '_c.png')].convert('RGB')
        part = 640 if name not in ('nebula', 'matter') else 1024
        im = im.crop((1024 - part, 1024 - part, 1024, 1024)).resize((256, 256), Image.LANCZOS)
        if name == 'matter':
            grey = np.asarray(im, float)[..., :1] / 225
            im = picture(ramp(grey[..., 0] ** 0.8, [(0, (8, 1, 2)), (0.35, (120, 3, 10)), (0.75, (236, 20, 28)), (1, (255, 170, 160))]))
        save(f'camo_{name}.png', im)
    made = listing()
    (OUT / 'armory.json').write_text(json.dumps(made, indent=1) + '\n', encoding='utf-8')
    Path('data/ui_scripts/armory/emblems.lua').write_text(emblem_script(made['emblems']), encoding='utf-8')
    return c, e, k


def crop_horde(art):
    w, h = art.size
    left, wide = int(w * 0.165), int(w * 0.71)
    return art.crop((left, int(h * 0.018), left + wide, int(h * 0.018) + wide // 4)).resize((960, 240), Image.LANCZOS)


if __name__ == '__main__':
    c, e, k = main()
    if Path('.tools').exists():  # one sheet to look at
        W = Image.new('RGB', (1800, 1900), (62, 62, 74))
        for i, (n, im) in enumerate(x for x in c.items()):
            W.paste(im.convert('RGB').resize((250, 250), Image.LANCZOS), (i % 7 * 256, i // 7 * 256))
        for i, (n, im) in enumerate(e.items()):
            j = im.resize((175, 175), Image.LANCZOS); W.paste(j, (i * 180, 780), j)
        for i, (n, im) in enumerate(k.items()):
            W.paste(im.convert('RGB').resize((590, 148), Image.LANCZOS), (i % 3 * 600, 970 + i // 3 * 160))
        W.save('.tools/x.png')
