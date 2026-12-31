#!/usr/bin/env python3
"""Contrailz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal's own face (six knobs, a toggle, five lamps, three footswitches) and a Q-Link deck of four columns.
  SETUP  listening, motion and memory, three Q-Link columns.
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page setup]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
import gen_ui  # noqa: E402
from gen_ui import Obj, obj, dump_json, component_definition, knob_overlay_data, overlay_component  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

PAGES = ("pedal", "setup")
TITLES = ("PEDAL", "SETUP")
CHASSIS = {"pedal": "chassis", "setup": "chassis_setup"}
VALUE_COL = (232, 246, 252)
P = {n: i for i, n in enumerate(T.NAMES)}
BGC = "ff4a3424"                                        # the desk's brown, so a late picture never flashes grey

# Q-Link columns, top to bottom
COLUMNS = {
    "pedal": [["Env Shape", "Env Time", "Dimension", "Voice"], ["Drive", "Tone", "Dry", "Volume"],
             ["LFO Depth", "LFO Freq", "LFO Shape", "Mod Source"], ["Trigger Mode", "A", "B", "Engage"]],
    "setup": [["Sensitivity", "Foot Mode", "Learn", "Auto Gain"], ["Width", "LFO Sync", "Record Dim", "Record Drive"],
              ["Save User A", "Save User B", "Defaults", "Tails"]],
}
LABELS = {"Trigger Mode": "TRIGGER", "Mod Source": "SOURCE", "LFO Depth": "DEPTH", "LFO Freq": "FREQ", "LFO Shape": "SHAPE", "A": "HOLD A", "B": "HOLD B",
          "Engage": "PEDAL", "Foot Mode": "A + B KEYS", "Learn": "LEARN LEVEL", "Record Dim": "RECORD DIMENSION"}
CAPS = {"LFO Depth": "deckred", "LFO Freq": "deckred", "LFO Shape": "deckred", "Mod Source": "deckred",
        "Env Shape": "decksky", "Env Time": "decksky", "Dimension": "decksky", "Voice": "decksky"}
CY, RD, GR = (60, 224, 244), (255, 74, 58), (50, 224, 164)
# keys: parameter -> (word unlit, word lit, lamp colour, momentary)
KEYS = {"A": ("OFF", "HELD", CY, False), "B": ("OFF", "HELD", CY, False), "Engage": ("BYPASS", "ON", CY, False),
        "Learn": ("LISTEN", "PLAY NOW", CY, False), "Auto Gain": ("OFF", "ON", CY, False), "Record Dim": ("RECORD", "TURN IT", RD, False),
        "Record Drive": ("RECORD", "TURN IT", RD, False), "Save User A": ("SAVE", "SAVED", GR, False), "Save User B": ("SAVE", "SAVED", GR, False),
        "Defaults": ("LOAD", "SURE?", RD, False), "Tails": ("CUT", "RING", GR, False)}
FEET = ("A", "Engage", "B")
HOLD = ("A", "B")                                       # with A + B KEYS on Hold they sound only while the finger is there


def H(name):
    return "Parameter %d" % P[name]


def deck(wg, p, x, row, ys, wide=96):
    lab, knob_y, val_y = (v[row] for v in ys)
    if p in KEYS:
        off, on, col, mom = KEYS[p]
        n = p.replace(" ", "_").lower()
        wg.append(dict(kind="button", id="d " + p, param=p, cx=x, cy=knob_y + (21 if wide == 96 else 4), w=wide, h=50, sizes=[21], text=off, text_on=on, lit=col,
                       color=(28, 31, 38), ink=F.WHITE, ink_on=(6, 12, 16), off="key_%s_off.png" % n, on="key_%s_on.png" % n, pad=3, pad_y=10,
                       pure=1.1, glow=.6, momentary=mom, label=LABELS.get(p, p.upper()), label_at=(x, lab)))
    else:
        wg.append(dict(kind="knob", id="d " + p, param=p, cx=x, cy=knob_y, size=54, style=CAPS.get(p, "deck"), wy=val_y, ww=98, wh=28,
                       label=LABELS.get(p, p.upper()), label_at=(x, lab)))


def page_widgets(page):
    wg = []
    if page == "setup":
        for c, names in enumerate(COLUMNS[page]):
            for r, p in enumerate(names):
                deck(wg, p, F.SETUP_X[c], r, (F.S_LABEL, F.S_KNOB, F.S_VAL), wide=136)
        return wg
    lit, dark = (40, 226, 246), (58, 92, 100)
    led = lambda i, p, at, r, cols, frames, **k: wg.append(dict(kind="led", id=i, param=p, cx=at[0], cy=at[1], r=r, colors=cols, frames=frames, flat=True,  # noqa: E731
                                                                strip="led_%s.png" % i.replace(" ", "_"), off=dark, **k))
    led("lamp a", "A", F.LAMP_A, 13, [lit], 2, reach=36)
    led("lamp b", "B", F.LAMP_B, 13, [lit], 2, reach=36)
    led("lamp c", "Record Drive", F.LAMP_C, 9, [(255, 60, 44)], 2, reach=30)
    for i in "AB":                                           # following your playing (Poly, Mono) both channels are live; in Manual the keys decide
        wg.append(dict(kind="ledover", id="lamp auto " + i.lower(), param=i, base="lamp " + i.lower(), img="led_auto_%s.png" % i.lower(), frame=1, reach=36,
                       when=[("Trigger Mode", 0, 1, 3), ("Engage", 1, 1, 2)]))
    led("lamp mod", "Dimension", F.LAMP_M, 11, [(12, 70, 78), (24, 146, 162), lit, (255, 60, 44)], 10, order=(0, 1, 1, 1, 2, 2, 2, 3, 3, 3), reach=28)
    wg.append(dict(kind="ledover", id="lamp rec", param="Record Dim", also="Engage", base="lamp mod", img="led_rec.png", frame=4, reach=28))
    led("lamp on", "Engage", F.LAMP_E, 12, [lit, (255, 60, 44)], 2, order=(2, 1))
    for p, x, y in zip(FEET, F.FOOT_X, F.FOOT_Y):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=y, size=F.FOOT_D, hw=dict(dome=True)))
    wg.append(dict(kind="lever", id="p trigger", param="Trigger Mode", cx=F.TOGGLE[0], cy=F.TOGGLE[1], pos=(-1, 0, 1), s=.92))
    for p, (x, y, d) in F.FACE.items():
        wg.append(dict(kind="knob", id="p " + p, param=p, cx=x, cy=y, size=d, style="white", wy=None, **({"strip": "ptr_voice.png"} if p == "Voice" else {})))
    for c, names in enumerate(COLUMNS[page]):
        for r, p in enumerate(names):
            deck(wg, p, F.COL_X[c], r, (F.ROW_LABEL, F.ROW_KNOB, F.ROW_VAL))
    return wg


def parts(ch, face, save):
    skin.save_parts(ch, face, save, F.POINTERS, F.LIVE)
    for w in face:                                       # the voice ring goes all the way round: twelve stops, 30 degrees each
        if w["kind"] == "knob" and w["param"] == "Voice" and w["value"] is None:
            save(w["strip"], ch.pointer_strip(w["style"], w["size"], sweep=330.0, **F.POINTERS[w["style"]]))


SWELL, FREE = "RangedEnabling/8/9/12/" + "Parameter %d" % P["Voice"], ["RangedEnabling/%s/12/Parameter %d" % (r, P["Voice"]) for r in ("0/7", "10/11")]


def hold_twin(w, name, when):
    """The same key for A + B KEYS = Hold, and for the Swell voices, whose keys are always momentary: down while the
    finger is there. "Hold" keeps the touch open until the finger lifts and ResetOnGestureEnd then lets go."""
    on, off = ("clear.png", "clear.png") if w["kind"] == "stomp" else (w["on"], w["off"])
    data = obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Hold"))
    return gen_ui.entry(name, "Button", data, "%d %d %d %d" % tuple(w["box"]), "No", "Hide", "Always",
                        remap=[("Data", "ResetOnGestureEnd/" + H(w["param"]))], invalidating=when)


def page_children(face):
    order = {"led": 0, "ledover": 1, "knob": 2, "lever": 2, "button": 3, "stomp": 4}
    out = []
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        two = w["param"] in HOLD and w["kind"] in ("stomp", "button")
        if not two:
            out.append(skin.entry_for(w, H, [("Data", H(w["param"]))]))
            continue
        tap = "RangedEnabling/0/1/3/" + H("Foot Mode")            # exactly one of the four is there at a time
        for k, free in enumerate(FREE):
            out.append(skin.entry_for(dict(w, id=w["id"] + (" 2" if k else "")), H, [("Data", H(w["param"]))], invalidating=[tap, free]))
        out.append(hold_twin(w, w["id"] + " swell", [tap, SWELL]))
        out.append(hold_twin(w, w["id"] + " hold", ["IndexedEnabling/2/3/" + H("Foot Mode")]))
    return out


def rects_of(page, face, ch):
    """One frame per Q-Link column, round where its controls landed; all of a page's frames start just above the first
    names and end on one line, so they are even and cut no word."""
    deck_ = [w for w in face if " d " in w["id"]]
    cols = [list(map(int, skin.qrect(deck_, c, pad=0).split())) for c in COLUMNS[page]]
    lab = F.ROW_LABEL if page == "pedal" else F.S_LABEL
    top = int(ch.at(640 if page == "setup" else 1028, lab[0])[1]) - 13
    bot = min(622, max(y + h for x, y, w, h in cols) + (8 if page == "pedal" else 17))
    out = []
    for (x, y, w, h), c in zip(cols, COLUMNS[page]):
        mid, half = x + w / 2, (54 if page == "pedal" else 94)
        out.append("%d %d %d %d" % (mid - half, top, 2 * half, bot - top))
    return out


def build_tui(faces, cells, rects):
    defs = list(cells.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    tabs = [tab(t, i, page_children(faces[p]), "bg_%s.png" % p, rects[p]) for i, (p, t) in enumerate(zip(PAGES, TITLES))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", len(PAGES), bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in T.CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in T.BOOLS]
    names = [k for k, _ in defs]
    if len(set(names)) != len(names):
        sys.exit("make_skin: a definition name is used twice")
    return obj(("pageData", obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    pages = [(i + 1, COLUMNS[p]) for i, p in enumerate(PAGES)] + [(len(PAGES) + 1, bent_spec.qlink_columns(bent_spec.SPEC))]
    entries = [obj(("Tab", t), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for t, c in pages]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS["pedal"])))


def render_preview(bg, face, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, T.DEFAULTS.get(p, 0)))  # noqa: E731
    text = {**T.TEXTS, **(texts or {})}
    im = bg.convert("RGBA")
    font = ImageFont.truetype(F.LIVE, 22)
    for w in face:
        skin.preview(im, w, assets, norm, text.get(w["param"], ""), font, VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        page = a.page or "pedal"
        F.build(page, [{k: v for k, v in w.items() if k != "draw"} for w in page_widgets(page)]).export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    faces, bgs, rects = {}, {}, {}
    for p in PAGES:
        ch = stomp3d.Chassis(os.path.join(HERE, CHASSIS[p]))
        face = skin.place(ch, page_widgets(p))
        for w in face:
            if w["kind"] == "button":
                w["on"], w["off"] = p + "_" + w["on"], p + "_" + w["off"]
            if w["kind"] in ("led", "lever"):
                w["strip"] = p + "_" + w["strip"]
            if w["kind"] == "knob":
                w["strip"] = p + "_" + w["strip"]
        parts(ch, face, save)
        for w in face:                                        # two pages share one component list
            w["id"] = "%s %s" % (p, w["id"])
        faces[p] = face
        rects[p] = rects_of(p, face, ch)
        bgs[p] = ch.background()
        bgs[p].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % p), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cells = {}
    for p in PAGES:
        cells.update(skin.defs(faces[p], VALUE_COL, height=23.0))
    tui = build_tui(faces, cells, rects)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        shots = []
        for p, t in zip(PAGES, TITLES):
            shots.append((t, render_preview(bgs[p], faces[p], assets)))
            shots.append((t + " (Q-Links)", render_preview(bgs[p], faces[p], assets, rects[p])))
        shots.append(("BENT", bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)))
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Contrailz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
