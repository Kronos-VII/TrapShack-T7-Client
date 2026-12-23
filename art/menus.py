"""Builds data/menus from the final artwork in art/menu.

Each scene becomes one picture with its shading and the shared frame, and a mask
that tells the renderer where smoke may go and which lights may breathe. Text,
buttons, cards and panels stay separate, the game draws those itself.
All positions are in the units of the reference, 1920 x 1080.
"""
from pathlib import Path
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).parent
SRC = HERE / "menu"
OUT = HERE.parent / "data" / "menus"
W, H = 3840, 2160
K = 2  # pixels for each unit
INK = np.array([7, 7, 9], np.float32)
rng = np.random.default_rng(7)


def ramp(stops, t):
    return np.interp(t, [s[0] for s in stops], [s[1] for s in stops]).astype(np.float32)


X = np.linspace(0, 1, W, dtype=np.float32)[None]
Y = np.linspace(0, 1, H, dtype=np.float32)[:, None]
SIDE = {
    "zombies": [(0, .91), (.23, .62), (.43, .04), (.70, 0), (1, .22)],
    "zombies_lobby": [(0, .91), (.23, .62), (.43, .04), (.57, .02), (.77, .62), (1, .92)],
    "multiplayer": [(0, .90), (.24, .65), (.43, .02), (.64, .02), (.78, .55), (1, .88)],
    "campaign": [(0, .96), (.27, .64), (.44, .12), (.63, 0), (1, .15)],
}
FOOT = [(0, .76), (.20, 0), (.72, 0), (.92, .82), (1, 1)]


def save(rgba, name):
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(OUT / f"{name}.png", optimize=True)


def layer(name):
    return np.asarray(Image.open(SRC / f"{name}.webp").convert("RGBA")).astype(np.float32)


def frame():
    im = layer("frame")
    # The lower edge goes down to the distance of the upper one from the screen,
    # which keeps it clear of the line of hints.
    cut, down = 960 * K, 14 * K
    lower = im[cut:H - down].copy()
    im[cut:] = 0
    im[cut + down:] = lower
    assert im.shape[:2] == (H, W)
    # The header and footer rules belong to the frame.
    for y, color in ((128, (70, 32, 39)), (996, (78, 36, 42))):
        im[y * K:y * K + 2, 60 * K:1860 * K] = [*color, 255]
    return im


FRAME = frame()


def scene(name):
    """Enlarged once, then sharpened at the size of its own detail."""
    im = Image.open(SRC / f"{name}.webp").convert("RGB")
    a = np.asarray(im.resize((W, H), Image.LANCZOS)).astype(np.float32)
    for size, much in ((1.6, .55), (4.0, .22)):
        edge = a - cv2.GaussianBlur(a, (0, 0), size)
        a += np.clip(edge * much, -14, 14)
    return a


def shaded(a, side, foot=True):
    shade = 1 - ramp(side, X) if side is not None else np.ones((1, W), np.float32)
    if foot:
        shade = shade * (1 - ramp(FOOT, Y))
    return INK + (a - INK) * (shade[..., None] if shade.ndim == 2 else shade)


def lights(raw, shade):
    """Red lamps and windows: a wide soft one for the glow, a tight one for flicker."""
    r, other = raw[..., 0], raw[..., 1:].max(2)
    red = np.clip((r - 1.9 * other - 40) / 90, 0, 1) * shade
    small = cv2.resize(red, (836, 470), interpolation=cv2.INTER_AREA)
    return cv2.GaussianBlur(small, (0, 0), 5) * 0.9, cv2.GaussianBlur(small, (0, 0), 1.0) * 0.55


def finish(name, picture, raw, high, faces=(), framed=True, low=1.0):
    """high: where the smoke ends, 0 is the top. faces: ellipses it stays out of."""
    shade = np.clip(picture.max(2) / np.maximum(raw.max(2), 1), 0, 1)
    if framed:
        a = FRAME[..., 3:] / 255
        picture = picture * (1 - a) + FRAME[..., :3] * a
    # Fine grain hides both the steps between dark tones and the enlarging.
    picture = picture + rng.normal(0, 0.9, (H, W, 1))
    im = Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8))
    im.save(OUT / f"{name}.jpg", quality=93, subsampling=0, optimize=True, progressive=False)

    h, w = 470, 836
    y, x = np.mgrid[0:1:h * 1j, 0:1:w * 1j].astype(np.float32)
    t = np.clip((y - high) / (0.97 - high), 0, 1)
    smoke = np.clip(t * t * (3 - 2 * t), 0, 1) * low + 0.05
    for cx, cy, rx, ry in faces:
        d = np.hypot((x * 1920 - cx) / rx, (y * 1080 - cy) / ry)
        smoke *= 1 - 0.85 * np.clip(1.6 - d, 0, 1)
    if framed:
        line = Image.fromarray(FRAME[..., 3].astype(np.uint8)).resize((w, h), Image.BOX)
        smoke *= 1 - 0.85 * np.clip(np.asarray(line).astype(np.float32) / 90, 0, 1)
    glow, lamp = lights(raw, shade)
    # The alpha would let painted smoke drift. These scenes have none.
    mask = np.dstack([smoke, glow, lamp, np.zeros_like(smoke)]).clip(0, 1) * 255
    Image.fromarray(mask.astype(np.uint8), "RGBA").save(OUT / f"{name}_mask.png", optimize=True)


def plates():
    raw = scene("title")
    d = np.hypot((X - .5) / .5, (Y - .5) / .5) / 1.414
    dark = 1 - ramp([(0, .05), (.64, .10), (1, .62)], d)
    e = np.hypot((X * 1920 - 960) / 555, (Y * 1080 - 484) / 380)
    dark = dark * (1 - .65 * np.clip(1 - e, 0, 1)) * (1 - ramp(FOOT, Y))
    finish("press", INK + (raw - INK) * dark[..., None], raw, .60)

    # The page behind the three cards: black with a breath of red.
    d = np.hypot((X - .5) / .5, (Y - .5) / .5) / 1.414
    stops = [(0, (41, 13, 19)), (.58, (18, 9, 12)), (1, (7, 7, 9))]
    page = np.dstack([ramp([(s, c[i]) for s, c in stops], d) for i in range(3)])
    finish("main", page * .85 + INK * .15, page * 0, .62)

    finish("zombies", shaded(raw := scene("zombies"), SIDE["zombies"]), raw, .66, [(1395, 330, 190, 210)])
    finish("zombies_lobby", shaded(raw := scene("zombies_lobby"), SIDE["zombies_lobby"]), raw, .62)
    finish("multiplayer", shaded(raw := scene("multiplayer"), SIDE["multiplayer"]), raw, .66, [(1080, 270, 160, 190)])
    finish("campaign", shaded(raw := scene("campaign"), SIDE["campaign"]), raw, .66, [(1440, 330, 170, 230)])

    # Lists and settings: the same page, darker, with their own headings.
    finish("backdrop", page * .6 + INK * .4, page * 0, .58, framed=False, low=.8)


def draw(w, h, paint, over=4):
    """Paints larger than needed and shrinks it, for smooth edges."""
    s = K * over
    im = Image.new("L", (round(w * s), round(h * s)))
    paint(ImageDraw.Draw(im), s)
    return np.asarray(im.resize((round(w * K), round(h * K)), Image.LANCZOS)).astype(np.float32) / 255


def over(parts):
    """Stacks (color, alpha) from back to front."""
    h, w = parts[0][1].shape
    color, alpha = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32)
    for c, a in parts:
        color = np.asarray(c, np.float32) * a[..., None] + color * (1 - a[..., None])
        alpha = a + alpha * (1 - a)
    return np.dstack([color / np.maximum(alpha, 1e-3)[..., None], alpha * 255])


def slanted(name, w, h, active):
    """A row, drawn for its own size so the cuts are never stretched. 16 units of room for the glow."""
    m = 16
    c = h * .22
    pts = [(c * 1.15, 1.5), (w - 3, 1.5), (w - 1.5, h * .16), (w - h * .36, h - 1.5), (1.5, h - 1.5), (1.5, c)]
    pts = [(x + m, y + m) for x, y in pts]
    size = (w + 2 * m, h + 2 * m)
    shape = lambda d, s: d.polygon([(x * s, y * s) for x, y in pts], fill=255)
    line = lambda width: lambda d, s: d.line([(x * s, y * s) for x, y in pts + pts[:2]], fill=255, width=round(width * s), joint="curve")
    body = draw(*size, shape)
    hh, ww = body.shape
    y = np.clip((np.arange(hh)[:, None] / K - m) / h, 0, 1)
    if not active:
        sheen = draw(*size, lambda d, s: d.line([((m + c * 1.4) * s, (m + 6) * s), ((m + w - 14) * s, (m + 6) * s)], fill=255, width=s))
        parts = [((13, 10, 13), body * .90), ((168, 60, 67), sheen * .16), ((96, 50, 58), draw(*size, line(1.4)) * .95)]
    else:
        edge = draw(*size, line(2.4))
        halo = cv2.GaussianBlur(edge, (0, 0), 6 * K / 2)
        top, bottom = np.array([210, 10, 20.]), np.array([101, 8, 16.])
        fill = np.broadcast_to((top * (1 - y[..., None]) + bottom * y[..., None]), (hh, ww, 3))
        def fine(d, s):
            d.line([((m + c * 1.4) * s, (m + 6) * s), ((m + w - 14) * s, (m + 6) * s)], fill=255, width=s)
            d.line([((m + 7) * s, (m + h - 7) * s), ((m + w - h * .45) * s, (m + h - 7) * s)], fill=255, width=s)
        bar = draw(*size, lambda d, s: d.rectangle([(m + 4.5) * s, (m + h * .26) * s, (m + 7.5) * s, (m + h * .76) * s], fill=255))
        parts = [((229, 9, 20), np.clip(halo * 1.1, 0, 1) * (1 - body) * .75), (fill, body * .96),
                 ((255, 96, 105), draw(*size, fine) * .45), ((255, 75, 84), bar), ((240, 22, 34), edge)]
    save(over(parts), name)


CW, CH, CUT = 576, 600, 24
CARD = [(CUT, 1), (CW - 1, 1), (CW - 1, CH - CUT), (CW - CUT, CH - 1), (1, CH - 1), (1, CUT)]


def cards():
    m = 16
    for name in ("multiplayer", "zombies", "campaign"):
        im = Image.open(SRC / f"card_{name}.webp").convert("RGB")
        k = CW * K / im.width
        im = im.resize((CW * K, round(im.height * k)), Image.LANCZOS).crop((0, 0, CW * K, CH * K))
        a = np.asarray(im).astype(np.float32)
        a += np.clip((a - cv2.GaussianBlur(a, (0, 0), 1.2)) * .45, -12, 12)
        y = np.linspace(0, 1, CH * K)
        dark = ramp([(0, 0), (.49, .02), (.66, .68), (.86, .97), (1, 1)], y)[:, None, None]
        a = a * (1 - dark) + np.array([12, 10, 14.]) * dark + rng.normal(0, .8, (*a.shape[:2], 1))
        shape = draw(CW, CH, lambda d, s: d.polygon([(px * s, py * s) for px, py in CARD], fill=255))
        save(np.dstack([a, shape * 255]), f"card_{name}")

    size = (CW + 2 * m, CH + 2 * m)
    pts = [(x + m, y + m) for x, y in CARD]
    outline = lambda width: draw(*size, lambda d, s: d.line([(x * s, y * s) for x, y in pts + pts[:2]], fill=255, width=round(width * s), joint="curve"), 3)
    save(over([((104, 54, 62), outline(1.5))]), "card_edge")
    edge = outline(3)
    halo = cv2.GaussianBlur(edge, (0, 0), 6 * K)
    body = draw(*size, lambda d, s: d.polygon([(x * s, y * s) for x, y in pts], fill=255), 3)
    hot = draw(*size, lambda d, s: [d.line([(x * s, y * s) for x, y in l], fill=255, width=3 * s) for l in
                                    ([(m + 28, m + 1), (m + 200, m + 1)], [(m + 1, m + 28), (m + 1, m + 134)], [(m + 390, m + CH - 1), (m + 550, m + CH - 1)])], 3)
    # The red wash over the lower part, below its thin rule.
    y = np.arange(size[1] * K)[:, None] / K - m
    x = np.arange(size[0] * K)[None] / K - m
    wash = body * np.clip((y - 440) / 60, 0, 1) * np.clip(1.1 - x / CW, 0, 1) * .34
    rule = body * (np.abs(y - 460) < 1) * np.clip(1 - np.abs(x / CW - .5) * 1.7, 0, 1) * .8
    save(over([((229, 9, 20), np.clip(halo * 1.5, 0, 1) * (1 - body * .8) * .8), ((150, 12, 24), wash), ((190, 14, 26), rule),
               ((232, 14, 26), edge), ((255, 104, 113), hot)]), "card_focus")


def panel():
    """The fill of the side panels. Their lines are drawn by the menu itself."""
    w, h = 456 * K, 64
    t = np.linspace(0, 1, w)[None, :, None]
    fill = np.array([24, 18, 22.]) * (1 - t) + np.array([11, 11, 14.]) * t
    save(np.dstack([np.repeat(fill, h, 0) + rng.normal(0, .4, (h, w, 1)), np.full((h, w), .90 * 255)]), "panel")


def small():
    # The logo in the two sizes it is shown in.
    mark = Image.fromarray(layer("wordmark").astype(np.uint8), "RGBA").convert("RGBa")
    for name, w in (("logo", 990), ("brand", 231)):
        h = round(w * mark.height / mark.width)
        save(np.asarray(mark.resize((w * K, h * K), Image.LANCZOS).convert("RGBA")).astype(np.float32), name)
    # The same one for the start-up window, sharp up to three times its size there.
    size = 1095, round(1095 * mark.height / mark.width)
    mark.resize(size, Image.LANCZOS).convert("RGBA").save("src/client/resources/splash_wordmark.png", optimize=True)
    for f in sorted((SRC / "icons").glob("*.png")):
        a = np.asarray(Image.open(f).convert("RGBA").resize((64, 64), Image.LANCZOS))[..., 3].astype(np.float32)
        save(np.dstack([np.full((64, 64, 3), 255.), a]), f"icon_{f.stem}")
    def arrow(d, s):
        d.line([(12 * s, 7 * s), (21 * s, 16 * s), (12 * s, 25 * s)], fill=255, width=round(2.6 * s), joint="curve")
    a = draw(32, 32, arrow)
    save(np.dstack([np.full((*a.shape, 3), 255.), a * 255]), "icon_arrow")
    # The rule under a heading.
    w = 460 * K
    x = np.linspace(0, 1, w)
    c = np.stack([np.interp(x, [0, .23, .85, 1], v) for v in ((229, 174, 70, 70), (9, 16, 32, 32), (20, 25, 39, 39))], 1)
    a = np.interp(x, [0, .85, 1], [255, 255, 0])
    save(np.repeat(np.dstack([c[None], a[None, :, None]]), 4, 0), "rule")


def line():
    """The thin red rule on the loading screens, brightest in the middle."""
    w, h = 1024, 48
    x, y = np.linspace(-1, 1, w)[None], np.abs(np.arange(h)[:, None] - h / 2)
    fade = (1 - np.abs(x)) ** 0.6
    core = np.clip(2.2 - y, 0, 1) * fade
    halo = np.exp(-(y / 9) ** 2) * np.clip(1 - np.abs(x) * 2.2, 0, 1) ** 2 * 0.9
    hot = np.clip(1 - np.abs(x) * 5, 0, 1) * np.clip(2.2 - y, 0, 1)
    color = np.dstack([np.full((h, w), 240.0), 12 + 200 * hot, 22 + 190 * hot])
    save(np.dstack([color, np.clip(core + halo, 0, 1) * 255]), "line")


def key():
    """The outline around a key on the loading screen."""
    k, w, h = 4, 96, 96
    im = Image.new("L", (w * k, h * k))
    ImageDraw.Draw(im).rounded_rectangle((6 * k, 6 * k, (w - 6) * k, (h - 6) * k), 14 * k, outline=255, width=5 * k)
    a = np.asarray(im.resize((w, h), Image.LANCZOS)).astype(np.float32)
    save(np.dstack([np.full((h, w, 3), 255.0), a]), "key")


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
    save(np.dstack([6 + glow, 4 + glow * 0.05, 6 + glow * 0.08, a * 255 + rng.normal(0, 0.7, (h, w))]), "loading_shade")


def soft_shade():
    """Behind the card at the start of a match, strongest where the text is."""
    w, h = 420, 96
    y, x = np.mgrid[-1:1:h * 1j, 0:1:w * 1j].astype(np.float32)
    a = np.clip(1 - y * y, 0, 1) ** 1.5 * np.clip(1 - np.abs(x - 0.32) / 0.68, 0, 1) ** 0.8 * np.clip(x / 0.24, 0, 1)
    save(np.dstack([np.zeros((h, w, 3)) + np.array([8, 3, 4]), a * 175]), "soft_shade")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    plates()
    slanted("row", 460, 67, False)
    slanted("row_focus", 460, 67, True)
    slanted("tab", 288, 59, False)
    slanted("tab_focus", 288, 59, True)
    slanted("start", 420, 78, True)
    cards()
    panel()
    small()
    line()
    key()
    loading_shade()
    soft_shade()
    print(sum(f.stat().st_size for f in OUT.iterdir()) // 1024, "KB")
