"""Contrailz's two pages as stomp3d scenes, in flat page positions: a wide matte white pedal (white-topped knurled knobs,
a black-seated toggle, a two-tone voice ring, a black lamp plate, three footswitches) with a slate Q-Link deck beside it,
and a SETUP deck. make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis*/. The control layout
is fixed here; lettering, wave drawings, trail stripes and names are our own.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import random
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "Montserrat-SemiBold.ttf")
VF = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
WIDE = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")
NARROW = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
LIVE = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

SHELL, DECK = (213, 215, 229), (37, 42, 52)
INK = (15, 16, 20)
WHITE, GREY = (238, 242, 248), (160, 170, 184)
RED, SKY, TEAL = (184, 24, 28), (84, 194, 214), (14, 132, 104)
CYAN = (40, 226, 246)
GLASS = (7, 9, 13)

_K = dict(shape="tower", height=.44, cap=.90, flutes=46, depth=.075, skirt=(150, 154, 162), skirt_metal=.82, skirt_rough=.36, cap_color=(243, 243, 246), cap_rough=.36, coat=.25)
KNOB_STYLES = {"white": dict(_K), "deck": dict(_K, height=.36, on_cap=1), "deckred": dict(_K, height=.36, on_cap=1, cap_color=(232, 74, 62)),
               "decksky": dict(_K, height=.36, on_cap=1, cap_color=(112, 212, 230))}
POINTERS = {"white": dict(color=(12, 12, 14), edge=(12, 12, 14, 255), width=8.0, nub=True),
            "deck": dict(color=(14, 15, 18), edge=(255, 255, 255, 60), width=4.6),
            "deckred": dict(color=(255, 250, 246), edge=(110, 20, 14, 190), width=4.6),
            "decksky": dict(color=(10, 22, 30), edge=(255, 255, 255, 60), width=4.6)}

PEDAL = (13, 90, 757, 490)
SHEET = (790, 14, 476, 600)

# the face: parameter -> (x, y, diameter)
FACE = {"Env Shape": (120, 192, 60), "Env Time": (287, 188, 60), "Drive": (632, 178, 60), "Dry": (714, 178, 60), "Dimension": (209, 318, 60), "Voice": (405, 315, 60)}
TOGGLE = (503, 200)
LAMP_A, LAMP_C, LAMP_B, LAMP_M = (574, 320), (625, 320), (676, 320), (625, 362)
FOOT_X, FOOT_Y, FOOT_D = (82, 400, 712), (506, 516, 506), 66
LAMP_E = (400, 450)
VOICE_NAMES = ("0", "+1", "-1", "±1", "A", "B", "A", "B", "A", "B", "A", "B")
GROUPS = (("BLUR", 0, 4), ("SYNTH", 4, 6), ("GLITCH", 6, 8), ("SWELL", 8, 10), ("USER", 10, 12))

# deck
COL_X = (850, 968, 1087, 1206)
HEADS = (("SOUND", SKY), ("OUTPUT", WHITE), ("LFO", (244, 88, 74)), ("PLAY", (34, 176, 138)))
ROW_LABEL, ROW_KNOB, ROW_VAL = (74, 210, 346, 480), (120, 256, 392, 526), (168, 304, 440, 574)
SETUP_X = (250, 640, 1030)
S_LABEL, S_KNOB, S_VAL = (133, 254, 375, 495), (177, 298, 419, 539), (220, 341, 462, 582)


def _scene(slabs):
    return stomp3d.Scene(slabs=slabs, styles=KNOB_STYLES, camera=dict(zoom=.985, sy=-.006, tilt=11.0))


def _speckle(pr, rect, seed, n, cols, op):
    """The grain of the powder coat."""
    r = random.Random(seed)
    x, y, w, h = rect
    with pr.layer(opacity=op) as d:
        for _ in range(n):
            cx, cy = r.uniform(x + 8, x + w - 8), r.uniform(y + 8, y + h - 8)
            d.ellipse([cx - .6, cy - .6, cx + .6, cy + .6], fill=r.choice(cols))


def _at(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def ticks(pr, x, y, d, a0, a1, n, skip=()):
    for i in range(n):
        if i in skip:
            continue
        a = a0 + (a1 - a0) * i / (n - 1)
        pr.d.line([_at(x, y, d / 2 + 9, a), _at(x, y, d / 2 + 15, a)], fill=INK + (255,), width=1.7, caps=False)


def wave_points(w, x, y, sx, sy):
    """One of the six shapes as a line, centred on x, y, sx wide and sy tall."""
    p = {0: [(0, 1), (0, 0), (1, 1)],
         1: [(0, 1), (.5, 0), (1, 1)],
         2: [(0, 1), (.14, 1), (.14, 0), (.86, 0), (.86, 1), (1, 1)],
         3: [(t / 24, .5 + .5 * math.cos(2 * math.pi * t / 24)) for t in range(25)],
         4: [(0, 1), (1, 0), (1, 1)],
         5: [(0, .7), (.2, .7), (.2, .2), (.4, .2), (.4, 1), (.6, 1), (.6, 0), (.8, 0), (.8, .55), (1, .55)]}[w]
    return [(x + (a - .5) * sx, y + (b - .5) * sy) for a, b in p]


def wave(pr, w, x, y, sx=19, sy=13, col=INK, width=2.3):
    pr.d.line(wave_points(w, x, y, sx, sy), fill=tuple(col) + (255,), width=width, caps=True)
    pr.note("wave %d" % w, [x - sx / 2, y - sy / 2, x + sx / 2, y + sy / 2], 17, col)


def sector(d, x, y, r0, r1, a0, a1, col):
    pts = [_at(x, y, r1, a0 + (a1 - a0) * i / 24) for i in range(25)] + [_at(x, y, r0, a1 + (a0 - a1) * i / 24) for i in range(25)]
    d.polygon(pts, fill=tuple(col) + (255,))


def blob(circles, waist, n=160):
    """The outline round a row of discs (x, y, r) joined by soft waists."""
    x0, x1 = circles[0][0] - circles[0][2], circles[-1][0] + circles[-1][2]
    y = circles[0][1]
    up = []
    for i in range(n + 1):
        x = x0 + (x1 - x0) * (.5 - .5 * math.cos(math.pi * i / n))
        h = 0.0
        for cx, _, r in circles:                                # soft maximum of the discs and the waist
            q = max(0.0, r * r - (x - cx) ** 2) ** .5
            h = (h ** 6 + q ** 6) ** (1 / 6)
        if circles[0][0] < x < circles[-1][0]:
            h = (h ** 6 + waist ** 6) ** (1 / 6)
        up.append((x, h))
    return [(x, y - h) for x, h in up] + [(x, y + h) for x, h in reversed(up[1:-1])]


def teardrop(cx, cy, r, lx, ly, lr):
    """A disc and a smaller lamp disc above it, with a soft neck."""
    ys = [ly - lr + (cy + r - ly + lr) * (.5 - .5 * math.cos(math.pi * i / 120)) for i in range(121)]
    half = []
    for y in ys:
        h = max(0.0, lr * lr - (y - ly) ** 2) ** .5
        q = max(0.0, r * r - (y - cy) ** 2) ** .5
        t = min(1.0, max(0.0, (y - ly) / (cy - r * .55 - ly)))
        n = lr * .96 + (r * .80 - lr * .96) * t ** 2.4 if ly < y < cy - r * .5 else 0
        half.append(max(h, q, n))
    return [(cx - h, y) for h, y in zip(half, ys)] + [(cx + h, y) for h, y in reversed(list(zip(half, ys))[1:-1])]


def trails(pr, x, y, w, h, flip=False):
    """Our stripes: nine trails that run in tight, lift over each other and fan out behind the climb."""
    cols = [RED, RED, SKY, SKY, SKY, SKY, SKY, TEAL, TEAL]
    n = len(cols)
    for i, c in enumerate(cols):
        pts = []
        for k in range(61):
            t = k / 60
            u = min(1.0, max(0.0, (t - .20 - .018 * i) / .52))   # each trail starts to climb a little after the one above it
            s = u * u * u * (u * (6 * u - 15) + 10)
            yy = y + (i - (n - 1) / 2) * h * .098 + h * .155 * (1 - 2 * s)
            xx = x - w / 2 + w * t
            pts.append((2 * x - xx if flip else xx, yy))
        pr.d.line(pts, fill=c + (255,), width=3.9, caps=False)
    pr.note("trail stripes", [x - w / 2, y - h / 2, x + w / 2, y + h / 2], 17, SKY)


def stretched(pr, x, y, s, size, sx, col, track=.4, path=WIDE):
    """Wide capitals: the bold face drawn sx times as wide, centred on x, y. Returns the width."""
    K = stomp3d.K
    f = ImageFont.truetype(path, int(size * K))
    b = f.getbbox("H")
    w = sum(f.getlength(c) for c in s) + track * K * (len(s) - 1)
    im = Image.new("RGBA", (int(w) + 8, b[3] - b[1] + 8), tuple(col) + (0,))
    d = ImageDraw.Draw(im)
    px = 4
    for c in s:
        d.text((px, 4 - b[1]), c, font=f, fill=tuple(col) + (255,))
        px += f.getlength(c) + track * K
    im = im.resize((int(im.width * sx), im.height), Image.LANCZOS)
    pr.paste(im, x - im.width / K / 2, y - im.height / K / 2)
    pr.note(s, (x - im.width / K / 2 + 1, y - im.height / K / 2 + 1, x + im.width / K / 2 - 1, y + im.height / K / 2 - 1), size, col)
    return im.width / K


def arrow(pr, x, y, up=True, col=INK):
    s = 1 if up else -1
    pr.d.polygon([(x - 6, y + 5 * s), (x + 6, y + 5 * s), (x, y - 6 * s)], fill=col + (255,))


def pedal_print(sc):
    pr = sc.print
    _speckle(pr, PEDAL, 9, 9000, [(120, 126, 150, 255), (150, 156, 178, 255), (120, 126, 150, 255), (255, 255, 255, 255)], .26)
    t = lambda x, y, s, size=17, col=INK, tr=.6, **k: pr.text((x, y), s, SEMI, size, col, track=tr, bold=.30, **k)  # noqa: E731
    # sockets along the top edge
    t(209, 113, "EXP", 17)
    t(322, 113, "9VDC", 17)
    x, y = 374, 113
    for cx in (x - 15, x + 15):
        pr.d.ellipse([cx - 5, y - 5, cx + 5, y + 5], outline=INK + (255,), width=1.6)
    pr.d.line([(x - 10, y), (x - 2, y)], fill=INK + (255,), width=1.5, caps=False)
    pr.d.line([(x + 5, y), (x + 10, y)], fill=INK + (255,), width=1.5, caps=False)
    pr.d.arc([x - 6, y - 6, x + 6, y + 6], 50, 310, fill=INK + (255,), width=1.7)
    pr.d.ellipse([x - 2.2, y - 2.2, x + 2.2, y + 2.2], fill=INK + (255,))
    pr.note("polarity sign", [x - 20, y - 6, x + 20, y + 6], 17, INK)
    t(31, 368, "OUT", 18, angle=90)
    arrow(pr, 31, 338)
    t(752, 368, "IN", 18, angle=-90)
    arrow(pr, 752, 392, up=False)
    # knobs: black name, red name of what the LFO has on the same knob
    for p, dy, red in (("Env Shape", 62, "LFO SHAPE"), ("Env Time", 66, "LFO FREQ"), ("Dimension", 64, "LFO DEPTH"), ("Voice", 94, None), ("Drive", 62, None), ("Dry", 62, None)):
        x, y, d = FACE[p]
        t(x, y + dy, p.upper(), 18)
        if red:
            t(x, y + dy + 19, red, 18, RED)
    # env shape: six shapes, a tick between
    x, y, d = FACE["Env Shape"]
    for i in range(6):
        a = -125 + 50 * i
        wave(pr, i, *_at(x, y, d / 2 + 24, a), sx=18, sy=13)
        if i < 5:
            pr.d.line([_at(x, y, d / 2 + 11, a + 25), _at(x, y, d / 2 + 18, a + 25)], fill=INK + (255,), width=1.7, caps=False)
    for a in (-150, 150):
        pr.d.line([_at(x, y, d / 2 + 11, a), _at(x, y, d / 2 + 18, a)], fill=INK + (255,), width=1.7, caps=False)
    # env time: ticks, then infinite and repeat
    x, y, d = FACE["Env Time"]
    ticks(pr, x, y, d, -150, 90, 17)
    sector(pr.d, x, y, d / 2 + 5, d / 2 + 18, 90, 119, (30, 128, 146))
    sector(pr.d, x, y, d / 2 + 5, d / 2 + 18, 121, 150, (18, 84, 74))
    ix, iy = _at(x, y, d / 2 + 33, 103)
    pr.d.line([(ix + 9 * math.sin(k * math.pi / 30), iy + 4.6 * math.sin(2 * k * math.pi / 30)) for k in range(61)], fill=INK + (255,), width=2.2, caps=False)
    pr.note("infinity", [ix - 10, iy - 6, ix + 10, iy + 6], 17, INK)
    rx, ry = _at(x, y, d / 2 + 38, 134)
    pr.d.line([(rx - 13, ry + 5), (rx - 13, ry + 5), (rx - 4, ry - 5), (rx - 4, ry + 5), (rx + 5, ry - 5), (rx + 5, ry + 5), (rx + 14, ry - 5), (rx + 14, ry + 5)], fill=INK + (255,), width=2.0)
    pr.note("repeat", [rx - 14, ry - 6, rx + 15, ry + 6], 17, INK)
    for p in ("Drive", "Dry", "Dimension"):
        x, y, d = FACE[p]
        ticks(pr, x, y, d, -150, 150, 21)
    # voice: the two-tone ring
    x, y, d = FACE["Voice"]
    r0, r1 = d / 2 + 3, d / 2 + 29
    pal = [SKY] * 4 + [(24, 134, 108)] * 2 + [SKY] * 2 + [(24, 134, 108)] * 2 + [(236, 236, 243)] * 2
    for i, c in enumerate(pal):
        a = 180 + 30 * i
        sector(pr.d, x, y, r0, r1, a, a + 30.4, c)
    for i, s in enumerate(VOICE_NAMES):
        a = 195 + 30 * i
        tx, ty = _at(x, y, (r0 + r1) / 2 + 2.5, a)
        turn = -a % 360
        turn = turn if turn <= 90 or turn >= 270 else turn - 180
        pr.text((tx, ty), s, SEMI, 17, INK, track=0, angle=turn, check=False, bold=.2)
        pr.note(s, (tx - 7, ty - 7, tx + 7, ty + 7), 17, INK)
        long = i in (0, 4, 6, 8, 10)
        b = 180 + 30 * i
        pr.d.line([_at(x, y, r1 + 11 if long else r0 + 6, b), _at(x, y, r0, b)] if long else [_at(x, y, r0 + 7, b), _at(x, y, r1 - 5, b)], fill=INK + (255,), width=1.9 if long else 1.3, caps=False)
    for s, a, b in GROUPS:
        mid = (180 + 15 * (a + b)) % 360
        n0 = len(pr.texts)
        pr.arc_text(x, y, r1 + 10, mid, s, SEMI, 17, INK, track=.8, inward=95 < mid < 265)
        del pr.texts[n0:]                                        # letters on a curve share corners: the word is checked by its middle and ends
        half = stomp3d.text_width(SEMI, 17, s, .8) / 2 / (r1 + 10) * 57.3 - 4
        for k, a_ in enumerate((mid - half, mid, mid + half)):
            tx, ty = _at(x, y, r1 + 10, a_)
            pr.note("%s %d" % (s, k), (tx - 5, ty - 5, tx + 5, ty + 5), 17, INK)
    # trigger mode
    x, y = TOGGLE
    for s, tx, ty, pts in (("POLY", x - 46, y - 50, [(x - 38, y - 40), (x - 32, y - 8), (x - 25, y - 6)]), ("MONO", x, y - 64, [(x, y - 54), (x, y - 27)]),
                           ("MANUAL", x + 40, y - 48, [(x + 34, y - 38), (x + 32, y - 8), (x + 25, y - 6)])):
        t(tx, ty, s, 17, tr=.2)
        pr.d.line(pts, fill=INK + (255,), width=1.6, caps=False)
    t(x, y + 41, "TRIGGER", 17)
    t(x, y + 58, "MODE", 17)
    # lamps
    x, y = LAMP_C
    pts = [(x - 27 + 54 * k / 60, y - 43 - 11 * math.exp(-((k - 30) / 15) ** 2) * math.sin(k * math.pi / 5.4 + .4)) for k in range(61)]
    pr.d.line(pts, fill=INK + (255,), width=1.8, caps=False)
    pr.note("signal wave", [x - 27, y - 55, x + 27, y - 32], 17, INK)
    t(LAMP_A[0] - 32, y, "A", 18)
    t(LAMP_B[0] + 32, y, "B", 18)
    t(LAMP_M[0] + 42, LAMP_M[1] + 5, "MOD", 18)
    # footswitches
    t(FOOT_X[0], 434, "A", 18)
    t(FOOT_X[0] + 3, 453, "LFO ADJUST", 17, RED, tr=0)
    t(FOOT_X[2], 453, "B", 18)
    # our two blocks between the switches
    bx, by = 239, 500
    pr.mark(gc_mark, bx, by - 45, 104, INK)
    trails(pr, bx, by + 18, 168, 74)
    bx = 556
    stretched(pr, bx, by - 46, "CONTRAILZ", 21, 1.27, INK)
    trails(pr, bx, by + 9, 168, 72, flip=True)
    pr.text((bx, by + 61), "RESYNTHESIZER", SEMI, 17, INK, track=2.0)


def deck_print(sc):
    pr = sc.print
    _speckle(pr, SHEET, 21, 2000, [(0, 0, 0, 255), (120, 134, 160, 255)], .16)
    for x, (s, c) in zip(COL_X, HEADS):
        pr.text((x, 36), s, SEMI, 19, c, track=1.2)
        for k in range(2):                                       # little trails under each heading
            pr.d.line([(x - 40 + 12 * k, 49 + 3.8 * k), (x + 40 - 12 * k, 49 + 3.8 * k)], fill=c + (255,), width=1.8)
    for x in ((COL_X[0] + COL_X[1]) / 2, (COL_X[1] + COL_X[2]) / 2, (COL_X[2] + COL_X[3]) / 2):
        pr.d.line([(x, 34), (x, 594)], fill=(82, 92, 110, 255), width=1.4, caps=False)


def setup_print(sc):
    pr = sc.print
    _speckle(pr, (26, 14, 1228, 600), 31, 4200, [(0, 0, 0, 255), (120, 134, 160, 255)], .16)
    stretched(pr, 156, 48, "CONTRAILZ", 24, 1.27, WHITE)
    pr.text((640, 48), "LISTENING, MOTION AND MEMORY", SEMI, 21, GREY, track=1.8)
    pr.mark(gc_mark, 1176, 48, 98, WHITE)
    for x, (s, c) in zip(SETUP_X, (("LISTENING", SKY), ("MOTION", (240, 84, 70)), ("MEMORY", (44, 190, 150)))):
        pr.d.rounded_rectangle([x - 180, 78, x + 180, 606], radius=12, outline=(88, 98, 116, 255), width=1.6)
        pr.text((x, 100), s, SEMI, 20, c, track=2.0)
        for k in range(3):
            for sx in (-1, 1):
                pr.d.line([(x + sx * (92 + 8 * k), 94.5 + 5 * k), (x + sx * (162 - 8 * k), 94.5 + 5 * k)], fill=c + (255,), width=1.8)


def _labels(sc, widgets):
    for w in widgets:
        if w.get("label"):
            sc.print.text(w["label_at"], w["label"], NARROW, w.get("label_size", 19), w.get("label_col", WHITE), track=.5)


def build(page, widgets):
    if page == "pedal":
        slabs = [dict(id="pedal", rect=list(PEDAL), height=.55, radius=14, color=SHELL, finish="powder", bevel=.08, finish_opts=dict(bump=.30, scale=95)),
                 dict(id="deck", rect=list(SHEET), height=.30, radius=16, color=DECK, finish="satin", bevel=.06)]
        sc = _scene(slabs)
        pedal_print(sc)
        deck_print(sc)
        blk = dict(height=.016, bevel=.005, rough=.30, coat=.35)
        circle = lambda x, y, r: [_at(x, y, r, 5 * k) for k in range(72)]  # noqa: E731
        sc.plate("pedal", [[circle(*TOGGLE, 26)]], color=(14, 15, 17), **blk)
        sc.plate("pedal", [[circle(FOOT_X[0], FOOT_Y[0], 41)]], color=(14, 15, 17), **blk)
        sc.plate("pedal", [[circle(FOOT_X[2], FOOT_Y[2], 41)]], color=(14, 15, 17), **blk)
        sc.plate("pedal", [[teardrop(FOOT_X[1], FOOT_Y[1], 41, *LAMP_E, 19)]], color=(14, 15, 17), **blk)
        sc.plate("pedal", [[blob([(*LAMP_A, 21), (*LAMP_C, 18), (*LAMP_B, 21)], 12.5)]], color=(14, 15, 17), **blk)
        dot = (225, 232, 238)
        for a, b in ((LAMP_A, LAMP_C), (LAMP_C, LAMP_B)):        # the dotted links lie on the black plate
            for k in range(4):
                x = (a[0] + b[0]) / 2 + (k - 1.5) * 4.6
                sc.plate("pedal", [[circle(x, a[1], 1.35)]], height=.003, bevel=.0005, color=dot, base=.0162, rough=.6)
    else:
        sc = _scene([dict(id="setup", rect=[26, 14, 1228, 600], height=.34, radius=16, color=DECK, finish="satin", bevel=.06)])
        setup_print(sc)
    _labels(sc, widgets)
    skin.scene(sc, widgets, LIVE, window=GLASS, rim=(96, 104, 118), key=(30, 33, 40))
    return sc
