"""Builds data/menus from the approved artwork in art/approved.

Takes the drawn-in menus and key hints out of each picture, cuts out the logo
and icons, and draws the mask that keeps smoke off the artwork.
"""
from pathlib import Path
import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt
from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).parent
OUT = HERE.parent / "data" / "menus"
SIZE = (1672, 941)
FULL = {}  # the artwork in 3840 x 2160
CLEANED = {}  # where each picture was painted over
rng = np.random.default_rng(7)


def load(name):
    """The artwork at the size all positions here are in, and in full."""
    im = Image.open(HERE / "approved" / f"{name}.webp").convert("RGB")
    FULL[name] = np.asarray(im).astype(np.float32)
    return np.asarray(im.resize(SIZE, Image.LANCZOS)).astype(np.float32)


def region(name, l, t, r, b, width, height):
    """Part of the full artwork, given in the smaller positions."""
    k = FULL[name].shape[1] / SIZE[0]
    part = FULL[name][round(t * k):round(b * k), round(l * k):round(r * k)]
    return cv2.resize(part, (width, height), interpolation=cv2.INTER_AREA if width < part.shape[1] else cv2.INTER_CUBIC)


def redden(im, polygons):
    """The numerals are red, never orange, while the sky keeps its own colors."""
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    where = cv2.resize(shape(polygons, 6), im.shape[1::-1])
    orange = np.clip((g - b - 6) / 30, 0, 1) * np.clip((r - g - 30) / 50, 0, 1) * where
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
    # What touches the hole counts as its surroundings, not single pixels of it.
    clear = (~hole).astype(np.float32)
    near = cv2.GaussianBlur(small * clear[..., None], (0, 0), 2.2) / np.maximum(cv2.GaussianBlur(clear, (0, 0), 2.2), 1e-3)[..., None]
    # Bright lines such as the border must not bleed inwards.
    known = np.where(small.max(2, keepdims=True) > near.max(2, keepdims=True) + 40, near * 0.5, near)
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
    # The panels stood in near darkness, so the haze thins out towards the middle.
    away, nearest = distance_transform_edt(hard, return_indices=True)
    est *= (0.55 + 0.45 * np.exp(-away / 45))[..., None]
    # Close to the edge, smoke carries on inwards and slowly loses its shape.
    clear = (hard == 0).astype(np.float32)
    plain = np.where(im.max(2, keepdims=True) > est.max(2, keepdims=True) * 1.5 + 70, est, im) * clear[..., None]
    carried = np.zeros_like(im)
    for low, sigma in ((0, 1.5), (5, 4), (12, 9), (26, 18)):
        soft = cv2.GaussianBlur(plain, (0, 0), sigma) / np.maximum(cv2.GaussianBlur(clear, (0, 0), sigma), 1e-2)[..., None]
        soft = soft[nearest[0], nearest[1]]
        carried += (soft - carried) * np.clip((away - low) / max(low, 1) + (low == 0), 0, 1)[..., None]
    carried = cv2.GaussianBlur(carried, (0, 0), 2)
    est += (carried - est) * np.exp(-(away / 34) ** 1.5)[..., None]
    est += rng.normal(0, 1.1, (h, w, 1))
    soft = cv2.GaussianBlur(cv2.dilate(hard, np.ones((9, 9))).astype(np.float32), (0, 0), 5)[..., None]
    # Never soften over anything bright, such as a leaf or the border.
    soft *= np.clip(1 - (im.max(2, keepdims=True) - 40) / 40, 0, 1)
    soft = np.maximum(soft, hard[..., None])
    CLEANED["last"] = soft
    return im * (1 - soft) + est * soft


def cutout(im, l, t, r, b, name, outline, scale=3, low=16, high=70):
    """Lifts something bright off the near-black behind it."""
    part = region(im, l, t, r, b, (r - l) * scale, (b - t) * scale)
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
    part = region(im, l, t, r, b, (r - l) * k, (b - t) * k)
    big = part.max(2) if name == "three" else part.min(2)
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
    size = (3840, 2160)
    big = cv2.resize(im, size, interpolation=cv2.INTER_CUBIC)
    if name in FULL:
        soft = cv2.resize(CLEANED["last"], size, interpolation=cv2.INTER_LINEAR)[..., None]
        big = FULL[name] * (1 - soft) + big * soft
    Image.fromarray(big.clip(0, 255).astype(np.uint8)).save(
        OUT / f"{name}.jpg", quality=92, subsampling=0, optimize=True)


def mask(im, name, solid, glow, eyes, menu, floor, wisps, leaves):
    """Red: how much smoke may show. Green: numeral glow. Blue: eyes and lamps.
    Alpha: painted smoke that drifts. Everything else in the picture stands still."""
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
    # Bright strands of painted smoke are smoke, however fine they are.
    smoke *= 1 - 0.85 * np.clip(bright * 1.3, 0, 1) * (1 - shape(wisps, 10))
    # A leaf is one solid shape, its dark veins and shaded half included.
    leaf = ((r > 62) & (r > 2.6 * np.maximum(g, b))).astype(np.uint8)
    leaf = cv2.morphologyEx(leaf, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (13, 13)))
    leaf = cv2.morphologyEx(leaf, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8)).astype(np.float32)
    leaf = cv2.GaussianBlur(cv2.dilate(leaf, np.ones((3, 3))), (0, 0), 1.5) * shape(leaves, 2)
    smoke *= 1 - 0.85 * leaf
    drift = shape(wisps, 14) * (1 - shape(solid, 16)) * (1 - shape(leaves, 8))
    red = np.clip((r - 45 - 1.1 * np.maximum(g, b)) / 90, 0, 1)
    g1 = shape(glow, 14) * red
    e1 = shape(eyes, 6) * np.clip((r - 50) / 90, 0, 1)
    out = np.dstack([smoke, g1, e1, drift]).clip(0, 1) * 255
    # Channel by channel: the alpha is a mask of its own, not transparency.
    parts = [Image.fromarray(out[..., i].astype(np.uint8)).resize((836, 470), Image.LANCZOS) for i in range(4)]
    Image.merge("RGBA", parts).save(OUT / f"{name}_mask.png", optimize=True)


OUT.mkdir(exist_ok=True)
CENTER_LOGO = [(420, 440), (1250, 440), (1250, 660), (1010, 680), (1010, 800), (660, 800), (660, 680), (420, 680)]

main = load("main")
NUMERALS = [box(560, 0, 1110, 340)]
main, FULL["main"] = redden(main, NUMERALS), redden(FULL["main"], NUMERALS)
# The zombie sinks into the dark instead of ending where the menu began.
for im in (main, FULL["main"]):
    k = im.shape[1] / SIZE[0]
    y, x = np.mgrid[:im.shape[0], :im.shape[1]].astype(np.float32) / k
    line = 296 + 9 * np.sin(x / 31) + 5 * np.sin(x / 13 + 1)
    down = np.clip((y - line + 44) / 66, 0, 1)
    where = np.clip((x - 60) / 50, 0, 1) * np.clip((440 - x) / 70, 0, 1) * (y < 340)
    im *= (1 - 0.94 * down * down * (3 - 2 * down) * where)[..., None]
art = clean(main, [[(30, 315), (440, 315), (440, 350), (412, 398), (382, 700), (370, 785), (30, 785)], box(44, 876, 452, 922)])
plate(art, "main")
mask(art, "main", [CENTER_LOGO, box(320, 20, 560, 300), box(480, 90, 1200, 500), [(1090, 170), (1430, 20), (1500, 450), (1240, 480)]],
     [box(590, 20, 1095, 330)], [box(330, 60, 445, 125)], [box(30, 320, 430, 790)], 0.42,
     [box(385, 690, 625, 835), [(1045, 690), (1250, 690), (1265, 830), (1045, 835)]],
     [box(0, 10, 270, 290), box(1260, 520, 1672, 885)])

press = load("press")
NUMERALS = [box(560, 0, 1110, 340)]
press, FULL["press"] = redden(press, NUMERALS), redden(FULL["press"], NUMERALS)
art = clean(press, [[(562, 818), (598, 780), (1074, 780), (1110, 818), (1074, 856), (598, 856)]])
plate(art, "press")
mask(art, "press", [CENTER_LOGO, box(310, 10, 560, 300), box(480, 90, 1190, 500), [(1090, 170), (1430, 20), (1500, 450), (1240, 480)]],
     [box(590, 20, 1085, 330)], [box(325, 60, 445, 125), box(150, 170, 270, 345)], [], 0.38,
     [box(190, 570, 470, 850), [(1130, 600), (1290, 600), (1290, 860), (1130, 860)]],
     [box(0, 0, 210, 210), box(0, 640, 190, 860), box(1310, 490, 1672, 890)])

zombies = load("zombies")
NUMERALS = [box(600, 0, 1070, 350), box(1400, 180, 1630, 400)]
zombies, FULL["zombies"] = redden(zombies, NUMERALS), redden(FULL["zombies"], NUMERALS)
art = clean(zombies, [[(44, 200), (350, 200), (352, 278), (446, 282), (450, 330), (414, 384), (412, 726), (44, 726)], box(40, 868, 532, 914)])
plate(art, "zombies")
mask(art, "zombies", [CENTER_LOGO, box(390, 20, 620, 300), box(520, 120, 1140, 480), box(1060, 40, 1280, 420)],
     [box(620, 25, 1050, 340), box(1420, 200, 1610, 380)], [box(395, 65, 505, 135), box(1390, 440, 1470, 490)],
     [box(44, 200, 420, 726)], 0.30,
     [box(20, 715, 620, 830), box(1050, 700, 1400, 830)],
     [box(0, 0, 210, 210), box(1440, 630, 1672, 880)])

mp = load("multiplayer")
art = clean(mp, [[(284, 40), (575, 40), (575, 180), (634, 182), (634, 300), (560, 318), (500, 330), (500, 390), (150, 390), (150, 196), (284, 184)],
                 [(40, 370), (494, 370), (494, 440), (462, 478), (456, 778), (44, 778)]])
plate(art, "multiplayer")
mask(art, "multiplayer", [[(840, 30), (1130, 30), (1160, 480), (1420, 760), (1100, 780), (620, 760), (560, 520), (680, 260)]],
     [box(1440, 320, 1530, 490)], [box(975, 140, 1110, 260), box(1140, 260, 1672, 400), box(1150, 580, 1320, 700)],
     [box(44, 60, 470, 778)], 0.40,
     [box(350, 690, 640, 845)],
     [box(0, 0, 220, 210), box(1410, 670, 1672, 900)])

# Behind lists and settings: the haze of the artwork without its characters.
w, h = SIZE
y, x = np.mgrid[0:1:h * 1j, -1:1:w * 1j].astype(np.float32)
haze = cv2.GaussianBlur(zombies, (0, 0), 70).mean(2, keepdims=True) / 255
back = np.dstack([14 + 34 * y**3, 7 + 1 * y, 9 + 3 * y]) + haze * np.array([26, 12, 14])
back *= (1 - 0.35 * np.abs(x) ** 2)[..., None]
leaf = shape([box(1330, 600, w, h)], 1) * np.clip((zombies[..., 0] - 1.7 * zombies[..., 1] - 60) / 50, 0, 1)
leaf *= shape([[(1450, 640), (1672, 640), (1672, 880), (1560, 872), (1450, 800)]], 3)
back += zombies * leaf[..., None] * 0.30
back += rng.normal(0, 1.0, (h, w, 1))
plate(back, "backdrop")
out = np.dstack([(0.22 + 0.6 * np.clip((y - 0.35) / 0.65, 0, 1)) * (0.6 + 0.4 * np.abs(x)) * (1 - 0.6 * leaf), 0 * y, 0 * y]) * 255
Image.fromarray(out.clip(0, 255).astype(np.uint8)).resize((836, 470), Image.LANCZOS).save(OUT / "backdrop_mask.png", optimize=True)

CP_LOGO = [(248, 78), (445, 78), (445, 150), (628, 152), (628, 180), (606, 276), (540, 280), (470, 290), (470, 362),
           (92, 362), (92, 188), (205, 162), (248, 120)]
cp = load("campaign")
art = clean(cp, [CP_LOGO,
                 [(98, 384), (512, 384), (512, 492), (98, 492)],
                 [(88, 488), (510, 488), (510, 524), (500, 552), (500, 756), (94, 756)], box(54, 874, 362, 922)])
plate(art, "campaign")
mask(art, "campaign", [[(740, 40), (1060, 40), (1070, 340), (1140, 640), (1250, 840), (820, 840), (560, 640), (520, 420), (640, 260)]],
     [box(1380, 395, 1475, 515)], [box(1120, 280, 1672, 600)], [box(88, 78, 480, 756)], 0.40,
     [box(290, 720, 720, 840)],
     [box(0, 0, 200, 190), box(1440, 630, 1672, 880)])



def logo():
    """The logo on its own, with the game's name under it as in the main picture."""
    w, h = 1608, 852
    mark = np.asarray(Image.open(HERE / "approved" / "wordmark.webp").convert("RGBA")).astype(np.float32)
    mark[..., :3] *= mark[..., 3:] / 255
    mark = cv2.resize(mark, (w, round(mark.shape[0] * w / mark.shape[1])), interpolation=cv2.INTER_AREA)
    l, t, r, b = 652, 690, 1014, 808
    width = 640
    part = region("main", l, t, r, b, width, round((b - t) * width / (r - l)))
    top = part.max(2)
    a = np.clip((top - 40) / 70, 0, 1)
    a = (a * a * (3 - 2 * a))[..., None]
    out = np.zeros((h, w, 4), np.float32)
    out[:mark.shape[0]] = mark
    y, x = h - part.shape[0], (w - width) // 2
    under = np.dstack([part * a, a * 255])
    out[y:, x:x + width] = under + out[y:, x:x + width] * (1 - a)
    Image.fromarray(out.clip(0, 255).astype(np.uint8), "RGBA").save(OUT / "logo.png", optimize=True)


logo()
cutout("zombies", 44, 200, 446, 300, "heading_zombies",
       [(44, 200), (352, 200), (352, 284), (446, 290), (446, 300), (44, 300)], low=34, high=95)
cutout("campaign", 98, 384, 512, 484, "heading_campaign", box(98, 384, 512, 484), low=34, high=95)
words = np.repeat(region("press", 655, 796, 1055, 842, 1200, 138).min(2, keepdims=True), 3, 2)
save_rgba(np.dstack([np.full_like(words, 255), np.clip((words[..., 0] - 90) / 100, 0, 1) * 255]), "press_start")
for args in [("main", 64, 338, 105, 384, "skull"), ("main", 64, 408, 105, 446, "three"), ("main", 62, 466, 107, 512, "soldier"),
             ("main", 62, 530, 109, 576, "mods"), ("main", 62, 596, 107, 638, "workshop"), ("main", 62, 660, 107, 704, "gear"),
             ("main", 64, 724, 105, 766, "power"), ("multiplayer", 84, 418, 136, 462, "rifles"), ("multiplayer", 86, 488, 136, 524, "people"),
             ("multiplayer", 88, 606, 134, 642, "film"), ("multiplayer", 88, 664, 134, 702, "ranks"), ("campaign", 120, 504, 150, 536, "play"),
             ("campaign", 120, 554, 160, 590, "aim"), ("campaign", 124, 608, 158, 638, "list"), ("zombies", 88, 678, 130, 712, "chart"),
             ("zombies", 86, 444, 120, 482, "lock"), ("zombies", 82, 502, 126, 540, "gums"), ("zombies", 86, 558, 124, 598, "flask"),
             ("zombies", 76, 618, 148, 654, "gun")]:
    icon(*args)


def panel(name, fill_left, fill_right, line, glow, w=666, h=128, pad=20):
    """A slanted button, large enough to stay sharp on a 4K screen."""
    k = 6
    W, H = w * k, h * k
    w, h = w * 2, h * 2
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
    w, h, k = 1120, 192, 6
    pts = [(24, 96), (88, 28), (w - 88, 28), (w - 24, 96), (w - 88, h - 28), (88, h - 28)]
    pts = [(x * k, y * k) for x, y in pts]
    body, edge = Image.new("L", (w * k, h * k)), Image.new("L", (w * k, h * k))
    ImageDraw.Draw(body).polygon(pts, fill=255)
    ImageDraw.Draw(edge).line(pts + pts[:2], fill=255, width=18, joint="curve")
    halo = edge.resize((w, h), Image.LANCZOS).filter(ImageFilter.GaussianBlur(8))
    w, h = w * 2, h * 2
    small = lambda i: np.asarray(i.resize((w, h), Image.LANCZOS)).astype(np.float32) / 255
    b, e, halo = small(body), small(edge), small(halo)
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


def loading_shade():
    """Darkens the map picture where the loading screen writes on it."""
    w, h = 960, 540
    y, x = np.mgrid[0:1:h * 1j, 0:1:w * 1j].astype(np.float32)
    ease = lambda v: v * v * (3 - 2 * v)
    low = ease(np.clip((y - 0.42) / 0.58, 0, 1))
    a = 1 - (1 - low * 0.93) * (1 - ease(np.clip(1 - y / 0.3, 0, 1)) * 0.45) * (1 - ease(np.clip(1 - x / 0.5, 0, 1)) * 0.35)
    # The logo is in the top right corner.
    corner = np.clip(1 - np.hypot((x - 0.88) / 0.26, (y - 0.1) / 0.3), 0, 1)
    a = 1 - (1 - a) * (1 - ease(corner) * 0.72) * 0.88
    glow = low * np.exp(-((x - 0.12) / 0.42) ** 2) * 34
    save_rgba(np.dstack([6 + glow, 4 + glow * 0.05, 6 + glow * 0.08, np.clip(a * 255 + rng.normal(0, 0.7, (h, w)), 0, 255)]), "loading_shade")



def soft_shade():
    """Behind the card at the start of a match, strongest where the text is."""
    w, h = 420, 96
    y, x = np.mgrid[-1:1:h * 1j, 0:1:w * 1j].astype(np.float32)
    a = np.clip(1 - y * y, 0, 1) ** 1.5 * np.clip(1 - np.abs(x - 0.32) / 0.68, 0, 1) ** 0.8 * np.clip(x / 0.24, 0, 1)
    save_rgba(np.dstack([np.zeros((h, w, 3)) + np.array([8, 3, 4]), a * 175]), "soft_shade")


line()
key()
prompt()
loading_shade()
soft_shade()
print(sum(f.stat().st_size for f in OUT.iterdir()) // 1024, "KB")
