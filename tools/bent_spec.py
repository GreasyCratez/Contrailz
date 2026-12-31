"""bent_spec.py - Contrailz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board;
this file only says what is on this plugin's board).

The bends are the resynthesizer's own weak spots:
  FLUTTER   its clock wanders: held notes and repeats drift     HAZE     partials flicker, the wet smears
  SKEW      partials rebuilt at the wrong frequencies           MISFIRE  notes missed, notes that were never played
  STATIC    a starved converter: slow clock, few bits           CROSSWIND  channel A and channel B multiply each other
  SAG       the supply droops when it gets loud                 BEND     the toggle that switches all of it in
Sky blue solder mask with white print, a weather balloon in the copper, REV GC-208.

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["sky"] = dict(sub=(22, 70, 112), pour=(44, 112, 164), hi=(58, 128, 182), hi2=(104, 172, 218), hatch=(74, 146, 196),
                       panel=(10, 34, 58), line=(246, 252, 255), dim=(206, 230, 246), edge=(12, 42, 70), bevel=(120, 184, 226))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "weatherballoon":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    line = lambda pts, wd, fill=255: d.line([at(*p) for p in pts], fill=fill, width=int(bb.P(wd * s)), joint="curve")  # noqa: E731
    pts = []                                                                                   # the envelope: round above, drawn in below
    for k in range(73):
        a = 2 * math.pi * k / 72
        cy = 46 - 44 * math.cos(a)
        r = 42 * math.sin(a) * (1 - .22 * max(0.0, -math.cos(a)))
        pts.append(at(82 + r, cy))
    d.polygon(pts, fill=255)
    for q in (-.62, 0, .62):                                                                   # its seams
        line([(82 + 42 * q * math.sin(math.pi * t / 24) * (1 - .2 * max(0.0, -math.cos(math.pi * t / 24))), 46 - 42 * math.cos(math.pi * t / 24)) for t in range(25)], 2.2, 0)
    d.polygon([at(77, 88), at(87, 88), at(91, 97), at(73, 97)], fill=255)                      # neck
    line([(82, 97), (82, 116)], 2.6)
    d.polygon([at(66, 116), at(98, 116), at(82, 130)], fill=255)                               # parachute, folded
    line([(82, 130), (82, 144)], 2.6)
    d.rounded_rectangle([at(68, 144), at(96, 166)], radius=bb.P(4 * s), fill=255)              # the little radio box
    d.ellipse([at(77, 150), at(87, 160)], fill=0)
    line([(96, 150), (108, 142)], 2.6)
    for r in (8, 15):                                                                          # it reports the weather
        d.arc([at(108 - r, 142 - r), at(108 + r, 142 + r)], 285, 30, fill=255, width=int(bb.P(2.6 * s)))
    line([(12, 116), (20, 108), (32, 106), (40, 112), (48, 112), (54, 118), (10, 118), (12, 116)], 3.4)     # a small cloud each side
    line([(112, 74), (118, 66), (130, 64), (138, 70), (146, 70), (152, 76), (110, 76), (112, 74)], 3.4)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


def parts(d, lyr):
    _ = lyr
    ink = (246, 252, 255, 255)
    warm, pale = (255, 214, 120, 255), (196, 240, 255, 255)
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(587)], radius=bb.P(10), fill=(10, 34, 58, 255))
    for i, t in enumerate(("CH A", "CH B", "FFT", "OUT")):
        bb.dip(d, 500 + 92 * i, 116, 8, 66, 40, (t,), socket=False, print_size=13)
    for xy, t, c in (((640, 162), "LISTEN, SPLIT, REBUILD", ink), ((440, 74), "wanders", warm), ((474, 516), "drops bits", ink), ((816, 512), "phantoms", pale), ((858, 288), "A x B", ink), ((842, 384), "droops", ink), ((470, 332), "off pitch", warm), ((492, 412), "flickers", ink)):
        bb.silk_text(d, xy, t, 17, fill=c, bold=True, anchor="mm")
    for k, h in enumerate((26, 38, 18, 30, 12, 22, 8, 14, 5, 9)):               # the partials of one note, in silkscreen
        x = 452 + 13 * k
        d.line([(bb.P(x), bb.P(236)), (bb.P(x), bb.P(236 - h))], fill=pale, width=int(bb.P(4)))
    d.line([(bb.P(444), bb.P(238)), (bb.P(578), bb.P(238))], fill=ink, width=int(bb.P(2)))
    bb.dip(d, 494, 470, 8, 80, 34, ("ADC",), socket=False, print_size=13)
    bb.dip(d, 800, 470, 8, 80, 34, ("TRIG",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "22p")
    bb.glass_diode(d, 470, 380, (178, 110, 80), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "REG")


SPEC = dict(
    mask="sky",
    title="CONTRAILZ",
    rev="REV GC-208",
    mascot=("weatherballoon", 566, 262, 1.18),
    seed=208,
    top=[
        dict(kind="knob", param="Flutter", name="Flutter", pad_dx=LPAD, to=(470, 116), path=[lpad(0), (366, lpad(0)[1]), (366, 136), (386, 116), (470, 116)]),
        dict(kind="knob", param="Skew", name="Skew", pad_dx=LPAD, to=(459, 300), path=[lpad(1), (390, lpad(1)[1]), (402, 300), (459, 300)]),
        dict(kind="knob", param="Haze", name="Haze", pad_dx=LPAD, to=(470, 380), path=[lpad(2), (366, lpad(2)[1]), (366, 396), (382, 380), (470, 380)]),
        dict(kind="knob", param="Static", name="Static", pad_dx=LPAD, to=(452, 540), path=[lpad(3), (366, lpad(3)[1]), (400, 540), (452, 540)]),
    ],
    bottom=[
        dict(kind="knob", param="Crosswind", name="Crosswind", pad_dx=RPAD, to=(806, 246), path=[rpad(0), (906, rpad(0)[1]), (906, 230), (890, 246), (806, 246)]),
        dict(kind="knob", param="Sag", name="Sag", pad_dx=RPAD, to=(813, 350), path=[rpad(1), (920, rpad(1)[1]), (920, 334), (904, 350), (813, 350)]),
        dict(kind="knob", param="Misfire", name="Misfire", pad_dx=RPAD, to=(838, 470), path=[rpad(2), (936, rpad(2)[1]), (936, 454), (920, 470), (838, 470)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(532, 116), (560, 116)], [(624, 116), (652, 116)], [(716, 116), (744, 116)],
        [(534, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((514, 498), (650, 548), (770, 470), (788, 366), (0, 160, 120))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[],
    arrows=[],
    skulls=[(866, 168, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(700, 512),
    legend=(574, 566),
)

PRODUCT = "Contrailz"
TABS = ["PEDAL", "SETUP", "BENT"]
ACTIVE = 2
DEMO = {"Flutter": (0.35, "35 %"), "Skew": (0.5, "50 %"), "Haze": (0.15, "15 %"), "Static": (0.0, "Off"),
        "Crosswind": (0.45, "45 %"), "Sag": (0.6, "60 %"), "Misfire": (0.2, "20 %"), "Bend": (1, "")}
