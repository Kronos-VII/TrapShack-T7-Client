"""Builds data/menus from the approved artwork in art/approved.

Takes the drawn-in menus and key hints out of each picture, cuts out the logo
and icons, and draws the mask that keeps smoke off the artwork.
"""
from pathlib import Path
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).parent
OUT = HERE.parent / "data" / "menus"
SIZE = (1672, 941)
rng = np.random.default_rng(7)


def load(name):
    im = Image.open(HERE / "approved" / f"{name}.webp").convert("RGB")
    return np.asarray(im.resize(SIZE, Image.LANCZOS)).astype(np.float32)


def redden(im, polygons):
    """The numerals are red, never orange, while the sky keeps its own colors."""
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    orange = np.clip((g - b - 6) / 30, 0, 1) * np.clip((r - g - 30) / 50, 0, 1) * shape(polygons, 6)
    out = im.copy()
    out[..., 1] = g + (np.minimum(g, b * 0.9) - g) * orange
    return out


def shape(polygons, blur=0):
    im = Image.new("L", SIZE)
    for p in polygons:
        ImageDraw.Draw(im).polygon(p, fill=255)
    if blur:
        im = im.filter(ImageFilter.GaussianBlur(blur))
    return np.asarray(im).astype(np.float32) / 255


def box(l, t, r, b):
    return [(l, t), (r, t), (r, b), (l, b)]


def clean(im, polygons, grow=5):
    """Fills the shapes from their surroundings: smooth haze with matching grain."""
    hard = cv2.dilate((shape(polygons) > 0).astype(np.uint8), np.ones((grow, grow)))
    k = 4
    h, w = hard.shape
    small = cv2.resize(im, (w // k, h // k), interpolation=cv2.INTER_AREA)
    hole = cv2.resize(hard, (w // k, h // k), interpolation=cv2.INTER_NEAREST) > 0
    hole = cv2.dilate(hole.astype(np.uint8), np.ones((3, 3))) > 0
    # Bright edges such as the border must not bleed inwards.
    known = np.minimum(small, cv2.medianBlur(small.clip(0, 255).astype(np.uint8), 15).astype(np.float32) + 14)
    fill, weight = known * ~hole[..., None], (~hole).astype(np.float32)
    levels = [(fill, weight)]
    while min(levels[-1][1].shape) > 4:
        f, a = levels[-1]
        levels.append((cv2.pyrDown(f), cv2.pyrDown(a)))
    est = levels[-1][0] / np.maximum(levels[-1][1], 1e-3)[..., None]
    for f, a in reversed(levels[:-1]):
        est = cv2.pyrUp(est, dstsize=(a.shape[1], a.shape[0]))
        a3 = np.clip(a, 0, 1)[..., None]
        est = f + est * (1 - a3)
    for _ in range(250):
        blurred = cv2.GaussianBlur(est, (0, 0), 3)
        est = np.where(hole[..., None], blurred, known)
    est = cv2.resize(est, (w, h), interpolation=cv2.INTER_CUBIC)
    est += rng.normal(0, 1.1, (h, w, 1))
    soft = cv2.GaussianBlur(cv2.dilate(hard, np.ones((9, 9))).astype(np.float32), (0, 0), 5)[..., None]
    # Never soften over anything bright, such as a leaf or the border.
    soft *= np.clip(1 - (im.max(2, keepdims=True) - 40) / 40, 0, 1)
    soft = np.maximum(soft, hard[..., None])
    return im * (1 - soft) + est * soft


def cutout(im, l, t, r, b, name, outline, scale=3, low=16, high=70):
    """Lifts something bright off the near-black behind it."""
    part = cv2.resize(im[t:b, l:r], None, fx=scale, fy=scale, interpolation=cv2.INTER_LANCZOS4).clip(0, 255)
    top = part.max(2)
    alpha = np.clip((top - low) / (high - low), 0, 1)
    alpha = alpha * alpha * (3 - 2 * alpha)
    color = part / np.maximum(alpha, 0.35)[..., None]
    alpha *= cv2.resize(shape([outline], 2)[t:b, l:r], alpha.shape[::-1])
    save_rgba(np.dstack([color, alpha * 255]), name)


def save_rgba(a, name):
    # The game's menus want colors already multiplied by their opacity.
    a = a.clip(0, 255) * np.dstack([a[..., 3:].clip(0, 255) / 255] * 3 + [np.ones(a.shape[:2])])
    Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA").save(OUT / f"{name}.png", optimize=True)


def icon(im, l, t, r, b, name):
    """A white icon, redrawn sharp from the approved menu."""
    k = 8
    part = im[t:b, l:r].max(2) if name == "three" else im[t:b, l:r].min(2)
    big = cv2.resize(part, None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC)
    big = cv2.GaussianBlur(big, (0, 0), 2.5)
    a = np.clip((big - 118) / 24, 0, 1)
    ys, xs = np.nonzero(a > 0.5)
    a = a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    s = 112 / max(a.shape)
    a = cv2.resize(a, None, fx=s, fy=s, interpolation=cv2.INTER_AREA)
    out = np.zeros((128, 128), np.float32)
    y, x = (128 - a.shape[0]) // 2, (128 - a.shape[1]) // 2
    out[y:y + a.shape[0], x:x + a.shape[1]] = a
    save_rgba(np.dstack([np.full((128, 128, 3), 255.0), out * 255]), f"icon_{name}")


def plate(im, name):
    big = cv2.resize(im, (2560, 1440), interpolation=cv2.INTER_LANCZOS4)
    big = big + 0.35 * (big - cv2.GaussianBlur(big, (0, 0), 1.4))
    Image.fromarray(big.clip(0, 255).astype(np.uint8)).save(
        OUT / f"{name}.jpg", quality=93, subsampling=0, optimize=True)


def mask(im, name, solid, glow, eyes, menu, floor):
    """Red: how much smoke may show. Green: numeral glow. Blue: eyes and lamps."""
    h, w = im.shape[:2]
    y = np.linspace(0, 1, h)[:, None]
    x = np.linspace(-1, 1, w)[None]
    smoke = np.clip((y - floor) / (1 - floor), 0, 1) ** 0.8 * (0.62 + 0.38 * np.abs(x) ** 1.5)
    smoke = np.maximum(smoke, 0.16)
    smoke = smoke * (1 - 0.72 * shape(solid, 16)) * (1 - 0.7 * shape(menu, 22))
    # Lettering, leaves and the border stay clear.
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    fine = np.abs(im - cv2.GaussianBlur(im, (0, 0), 7)).max(2)
    bright = ((fine > 38) & ((r > 120) | (g > 105))).astype(np.float32)
    bright = cv2.GaussianBlur(cv2.dilate(bright, np.ones((5, 5))), (0, 0), 3)
    smoke *= 1 - 0.85 * np.clip(bright * 1.3, 0, 1)
    red = np.clip((r - 45 - 1.1 * np.maximum(g, b)) / 90, 0, 1)
    g1 = shape(glow, 14) * red
    e1 = shape(eyes, 6) * np.clip((r - 50) / 90, 0, 1)
    out = np.dstack([smoke, g1, e1]).clip(0, 1) * 255
    Image.fromarray(out.astype(np.uint8)).resize((836, 470), Image.LANCZOS).save(OUT / f"{name}_mask.png", optimize=True)


OUT.mkdir(exist_ok=True)
CENTER_LOGO = [(420, 440), (1250, 440), (1250, 660), (1010, 680), (1010, 800), (660, 800), (660, 680), (420, 680)]

main = redden(load("main"), [box(560, 0, 1110, 340)])
art = clean(main, [[(30, 322), (440, 322), (440, 350), (412, 398), (382, 700), (370, 785), (30, 785)], box(44, 876, 452, 922)])
plate(art, "main")
mask(art, "main", [CENTER_LOGO, box(320, 20, 560, 300), box(480, 90, 1200, 500), [(1090, 170), (1430, 20), (1500, 450), (1240, 480)]],
     [box(590, 20, 1095, 330)], [box(330, 60, 445, 125)], [box(30, 320, 430, 790)], 0.42)

press = redden(load("press"), [box(560, 0, 1110, 340)])
art = clean(press, [[(562, 818), (598, 780), (1074, 780), (1110, 818), (1074, 856), (598, 856)]])
plate(art, "press")
mask(art, "press", [CENTER_LOGO, box(310, 10, 560, 300), box(480, 90, 1190, 500), [(1090, 170), (1430, 20), (1500, 450), (1240, 480)]],
     [box(590, 20, 1085, 330)], [box(325, 60, 445, 125), box(150, 170, 270, 345)], [], 0.38)

zombies = redden(load("zombies"), [box(600, 0, 1070, 350), box(1400, 180, 1630, 400)])
art = clean(zombies, [[(44, 200), (350, 200), (352, 278), (446, 282), (450, 330), (414, 384), (412, 726), (44, 726)], box(40, 868, 532, 914)])
plate(art, "zombies")
mask(art, "zombies", [CENTER_LOGO, box(390, 20, 620, 300), box(520, 120, 1140, 480), box(1060, 40, 1280, 420)],
     [box(620, 25, 1050, 340), box(1420, 200, 1610, 380)], [box(395, 65, 505, 135), box(1390, 440, 1470, 490)],
     [box(44, 200, 420, 726)], 0.30)

mp = load("multiplayer")
art = clean(mp, [[(284, 40), (575, 40), (575, 180), (634, 182), (634, 300), (560, 318), (500, 330), (500, 390), (150, 390), (150, 196), (284, 184)],
                 [(40, 370), (494, 370), (494, 440), (462, 478), (456, 778), (44, 778)]])
plate(art, "multiplayer")
mask(art, "multiplayer", [[(840, 30), (1130, 30), (1160, 480), (1420, 760), (1100, 780), (620, 760), (560, 520), (680, 260)]],
     [box(1440, 320, 1530, 490)], [box(975, 140, 1110, 260), box(1140, 260, 1672, 400), box(1150, 580, 1320, 700)],
     [box(44, 60, 470, 778)], 0.40)

CP_LOGO = [(248, 78), (445, 78), (445, 150), (628, 152), (628, 180), (606, 276), (540, 280), (470, 290), (470, 362),
           (92, 362), (92, 188), (205, 162), (248, 120)]
cp = load("campaign")
art = clean(cp, [CP_LOGO,
                 [(98, 384), (512, 384), (512, 492), (98, 492)],
                 [(88, 488), (510, 488), (510, 524), (500, 552), (500, 756), (94, 756)], box(54, 874, 362, 922)])
plate(art, "campaign")
mask(art, "campaign", [[(740, 40), (1060, 40), (1070, 340), (1140, 640), (1250, 840), (820, 840), (560, 640), (520, 420), (640, 260)]],
     [box(1380, 395, 1475, 515)], [box(1120, 280, 1672, 600)], [box(88, 78, 480, 756)], 0.40)

cutout(cp, 92, 78, 628, 362, "logo", CP_LOGO)
cutout(zombies, 44, 200, 446, 300, "heading_zombies", box(44, 200, 446, 300), low=34, high=95)
cutout(cp, 98, 384, 512, 484, "heading_campaign", box(98, 384, 512, 484), low=34, high=95)
words = np.repeat(press[796:842, 655:1055].min(2, keepdims=True), 3, 2)
words = cv2.resize(words, None, fx=3, fy=3, interpolation=cv2.INTER_CUBIC)
save_rgba(np.dstack([np.full_like(words, 255), np.clip((words[..., 0] - 90) / 100, 0, 1) * 255]), "press_start")
for args in [(main, 64, 338, 105, 384, "skull"), (main, 64, 408, 105, 446, "three"), (main, 62, 466, 107, 512, "soldier"),
             (main, 62, 530, 109, 576, "mods"), (main, 62, 596, 107, 638, "workshop"), (main, 62, 660, 107, 704, "gear"),
             (main, 64, 724, 105, 766, "power"), (mp, 84, 418, 136, 462, "rifles"), (mp, 86, 488, 136, 524, "people"),
             (mp, 88, 606, 134, 642, "film"), (mp, 88, 664, 134, 702, "ranks"), (cp, 120, 504, 150, 536, "play"),
             (cp, 120, 554, 160, 590, "aim"), (cp, 124, 608, 158, 638, "list"), (zombies, 88, 678, 130, 712, "chart"),
             (zombies, 86, 444, 120, 482, "lock"), (zombies, 82, 502, 126, 540, "gums"), (zombies, 86, 558, 124, 598, "flask"),
             (zombies, 76, 618, 148, 654, "gun")]:
    icon(*args)


def panel(name, fill_left, fill_right, line, glow, w=666, h=128, pad=20):
    """A slanted button, drawn at three times its size on screen."""
    k = 3
    W, H = w * k, h * k
    p, c = pad * k, 26 * k
    pts = [(p + c * .45, p), (W - p, p), (W - p - c * 1.6, H - p), (p + c * .45, H - p), (p, H - p - c * .45), (p, p + c * .45)]
    body = Image.new("L", (W, H))
    ImageDraw.Draw(body).polygon(pts, fill=255)
    edge = Image.new("L", (W, H))
    ImageDraw.Draw(edge).line(pts + [pts[0], pts[1]], fill=255, width=int(2.6 * k), joint="curve")
    small = lambda i: np.asarray(i.resize((w, h), Image.LANCZOS)).astype(np.float32) / 255
    halo = small(edge.filter(ImageFilter.GaussianBlur(9 * k)))
    b, e = small(body), small(edge)
    t = np.linspace(0, 1, w)[None, :, None]
    shade = 1.12 - 0.3 * np.linspace(0, 1, h)[:, None, None]
    col = (np.array(fill_left[:3]) * (1 - t) + np.array(fill_right[:3]) * t) * shade
    a = b * (fill_left[3] * (1 - t[..., 0]) + fill_right[3] * t[..., 0])
    ea = e * line[3]
    ha = np.clip(halo * glow, 0, 1) * (1 - b * .7)
    alpha = 1 - (1 - a) * (1 - ea) * (1 - ha)
    mix = col * (a * (1 - ea))[..., None] + np.array(line[:3]) * ea[..., None] + np.array([229, 9, 20.]) * (ha * (1 - a) * (1 - ea))[..., None]
    save_rgba(np.dstack([mix / np.maximum(alpha, 1e-3)[..., None], alpha * 255]), name)


panel("button", (8, 8, 10, .80), (8, 8, 10, .42), (120, 62, 66, .50), 0)
panel("button_focus", (229, 9, 20, .97), (120, 4, 10, .92), (255, 74, 80, 1), 1.5)


def prompt():
    w, h, k = 1120, 192, 3
    pts = [(24, 96), (88, 28), (w - 88, 28), (w - 24, 96), (w - 88, h - 28), (88, h - 28)]
    pts = [(x * k, y * k) for x, y in pts]
    body, edge = Image.new("L", (w * k, h * k)), Image.new("L", (w * k, h * k))
    ImageDraw.Draw(body).polygon(pts, fill=255)
    ImageDraw.Draw(edge).line(pts + pts[:2], fill=255, width=9, joint="curve")
    small = lambda i: np.asarray(i.resize((w, h), Image.LANCZOS)).astype(np.float32) / 255
    b, e, halo = small(body), small(edge), small(edge.filter(ImageFilter.GaussianBlur(24)))
    save_rgba(np.dstack([np.zeros((h, w, 3)) + np.array([10, 4, 5]), b * 190]), "prompt")
    a = np.clip(e + halo * 1.8, 0, 1)
    save_rgba(np.dstack([np.zeros((h, w, 3)) + np.array([255, 30, 38]), a * 255]), "prompt_glow")



def line():
    """The thin red rule under a heading, brightest in the middle."""
    w, h = 1024, 48
    x, y = np.linspace(-1, 1, w)[None], np.abs(np.arange(h)[:, None] - h / 2)
    fade = (1 - np.abs(x)) ** 0.6
    core = np.clip(2.2 - y, 0, 1) * fade
    halo = np.exp(-(y / 9) ** 2) * np.clip(1 - np.abs(x) * 2.2, 0, 1) ** 2 * 0.9
    hot = np.clip(1 - np.abs(x) * 5, 0, 1) * np.clip(2.2 - y, 0, 1)
    color = np.dstack([np.full((h, w), 240.0), 12 + 200 * hot, 22 + 190 * hot])
    save_rgba(np.dstack([color, np.clip(core + halo, 0, 1) * 255]), "line")


def key():
    """The outline around a key in the hints."""
    k, w, h = 4, 96, 96
    im = Image.new("L", (w * k, h * k))
    ImageDraw.Draw(im).rounded_rectangle((6 * k, 6 * k, (w - 6) * k, (h - 6) * k), 14 * k, outline=255, width=5 * k)
    a = np.asarray(im.resize((w, h), Image.LANCZOS)).astype(np.float32)
    save_rgba(np.dstack([np.full((h, w, 3), 255.0), a]), "key")


line()
key()
prompt()
print(sum(f.stat().st_size for f in OUT.iterdir()) // 1024, "KB")
