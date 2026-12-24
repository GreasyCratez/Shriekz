#!/usr/bin/env python3
"""Shriekz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

The PEDAL page is one 3D scene (tools/face3d.py on the stomp3d kit, tools/stomp3d/README.md): the blue enamel pedal and
our control deck beside it. The bake is checked in (tools/chassis/), so this script needs only Pillow and numpy.

Two tabs: PEDAL (fnKeyIndex 0) and BENT (fnKeyIndex 1, tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--marker-font ...]
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition,  # noqa: E402
                    knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402
import face3d      # noqa: E402  the PEDAL page as a 3D scene
import stomp3d     # noqa: E402
import skin        # noqa: E402  (tools/stomp3d/skin.py)

CHASSIS = os.path.join(HERE, "chassis")
SEMI = face3d.SEMI
VALUE = (206, 240, 246)
LIT = (255, 60, 44)

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/oct_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Level", "Volume", "Boost", "Engage", "Focus", "Octave", "Circuit", "Balance", "Tone", "Blend", "Octave 2", "Steady",
          "Low Keep", "Gate", "Scoop", "Howl", "Starve", "Cross", "Finger", "Loose Leg", "Whistle", "Diodes", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CIRCUITS = ["Script", "Ringer", "Velvet"]
CHOICES = {"Circuit": CIRCUITS, "Diodes": ["Stock", "Swap", "LED"]}
BOOLS = ["Engage", "Octave", "Scoop", "Bend"]
FRAMES = 21


def H(name):
    return "Parameter %d" % P[name]


DECK_COLS = [["Boost", "Focus", "Volume", "Octave"], ["Circuit", "Balance", "Tone", "Blend"],
             ["Octave 2", "Steady", "Gate", "Engage"], ["Low Keep", "Scoop", "Level"]]
NAMES = {"Boost": "BOOST", "Focus": "FOCUS", "Volume": "VOLUME", "Octave": "OCTAVE", "Circuit": "CIRCUIT", "Balance": "BALANCE",
         "Tone": "TONE", "Blend": "BLEND", "Octave 2": "OCTAVE 2", "Steady": "STEADY", "Gate": "GATE", "Low Keep": "LOW KEEP",
         "Scoop": "MIDS", "Level": "OUTPUT TRIM"}
WORDS = {"Octave": ("FUZZ ONLY", "OCTAVE UP"), "Scoop": ("MIDS FLAT", "MIDS CUT")}
DEMO_TEXT = {"Boost": "3:12", "Focus": "30 %", "Volume": "12:00", "Circuit": "Script", "Balance": "85 %", "Tone": "12:00",
             "Blend": "Off", "Octave 2": "Off", "Steady": "25 %", "Gate": "Off", "Low Keep": "Off", "Level": "+0.0 dB"}
NORM = {"Boost": 0.7, "Focus": 0.3, "Volume": 0.5, "Octave": 1.0, "Circuit": 0.0, "Balance": 0.85, "Tone": 0.5, "Blend": 0.0,
        "Octave 2": 0.0, "Steady": 0.25, "Gate": 0.0, "Low Keep": 0.0, "Scoop": 0.0, "Level": 24.0 / 36.0, "Engage": 1.0}


# ------------------------------------------------------------------------------------------------------------------
# The picture: one wave folding into two humps; the second hump's height is the halves' match (Balance)
# ------------------------------------------------------------------------------------------------------------------
def curve_frame(i, w, h):
    S = 3
    bal = i / (FRAMES - 1)
    mis = 0.30 + 0.68 * bal                              # as in src/oct_engine.h
    im = Image.new("RGBA", (w * S, h * S), (6, 20, 26, 255))
    d = ImageDraw.Draw(im)
    f = lambda size: ImageFont.truetype(SEMI, int(size * S))  # noqa: E731
    x0, x1 = 14, w - 14
    X = lambda t: (x0 + t * (x1 - x0)) * S  # noqa: E731
    top, mid, base = 66, 66, 190
    for y in (mid, base):
        d.line([(x0 * S, y * S), (x1 * S, y * S)], fill=(34, 66, 74), width=S)
    ts = [k / 320 for k in range(321)]
    wave = [math.sin(2 * math.pi * 2 * t) for t in ts]
    d.line([(X(t), (mid - 24 * v) * S) for t, v in zip(ts, wave)], fill=(112, 150, 158), width=2 * S, joint="curve")
    fold = [v if v > 0 else -v * mis for v in wave]
    out = [(X(t), (base - 82 * v) * S) for t, v in zip(ts, fold)]
    d.polygon(out + [(X(1), base * S), (X(0), base * S)], fill=(16, 58, 74))
    d.line(out, fill=(236, 240, 226), width=int(3.4 * S), joint="curve")
    d.text((12 * S, 20 * S), "one wave, two humps", font=f(20), fill=(226, 232, 224), anchor="lm")
    d.text(((w - 12) * S, 20 * S), "%d %%" % round(100 * bal), font=f(24), fill=(120, 214, 232), anchor="rm")
    d.text((w / 2 * S, (h - 13) * S), "balance of the two halves", font=f(17.6), fill=(150, 178, 180), anchor="mm")
    m = Image.new("L", im.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * S - 1, h * S - 1], radius=7 * S, fill=255)
    im.putalpha(m)
    return im.resize((w, h), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------------------------
# Layout table
# ------------------------------------------------------------------------------------------------------------------
def engage_words(d, cx, cy, s, on):
    f = ImageFont.truetype(SEMI, int(20 * s))
    d.text((cx, cy), "ENGAGED" if on else "BYPASSED", font=f, fill=(236, 250, 255, 255) if on else (160, 188, 192, 255), anchor="mm")


def key_words(off, onw):
    def draw(d, cx, cy, s, on):
        f = ImageFont.truetype(SEMI, int(20 * s))
        d.text((cx, cy), onw if on else off, font=f, fill=(236, 250, 255, 255) if on else (182, 208, 212, 255), anchor="mm")
    return draw


def circuit_words(i):
    def draw(d, cx, cy, s, on):
        f = ImageFont.truetype(SEMI, int(22 * s))
        d.text((cx, cy), CIRCUITS[i], font=f, fill=(240, 252, 255, 255) if on else (182, 208, 212, 255), anchor="mm")
    return draw


def page_widgets():
    F, wg = face3d.FACE, []
    at = lambda q: (F[0] + q[0], F[1] + q[1])  # noqa: E731
    for p, q in face3d.PEDAL_KNOBS.items():
        x, y = at(q)
        wg.append(dict(kind="knob", param=p, id=p + " pedal", cx=x, cy=y, size=face3d.PEDAL_KNOB, style="big", wy=None, value=None))
    x, y = at(face3d.LED_AT)
    wg.append(dict(kind="led", param="Engage", id="Engage jewel", cx=x, cy=y, colors=[LIT], r=9.0, strip="led_jewel.png", frames=2))
    x, y = at(face3d.FS_AT)
    wg.append(dict(kind="stomp", param="Engage", id="Engage footswitch", cx=x, cy=y, size=76))
    for c, col in enumerate(DECK_COLS):
        for r, p in enumerate(col):
            x, y = face3d.COLS[c], face3d.ROWS[r]
            win = dict(wy=y + face3d.WIN_DY, ww=face3d.WIN_W, wh=face3d.WIN_H)
            if p == "Engage":
                wg.append(dict(kind="button", param=p, deck=c + 1, cx=x, cy=y + 18, w=112, h=66, pad=8, pad_y=8, radius=10,
                               draw=engage_words, lit=(24, 132, 168), glow=.2, on="key_on.png", off="key_off.png"))
            elif p in WORDS:
                wg.append(dict(kind="button", param=p, deck=c + 1, cx=x, cy=y + 14, w=112, h=58, pad=8, pad_y=8, radius=10,
                               draw=key_words(*WORDS[p]), lit=(24, 132, 168), glow=.2, on="key_%d_on.png" % c,
                               off="key_%d_off.png" % c))
            else:
                wg.append(dict(kind="knob", param=p, deck=c + 1, name=NAMES[p], cx=x, cy=y, size=face3d.KNOB, style="deck", **win))
    for i, x in enumerate(face3d.CKT_KEYS_X):
        wg.append(dict(kind="button", param="Circuit", id="Circuit key %d" % i, idx=i, n=3, cx=x, cy=face3d.CKT_KEYS_Y, w=96, h=52,
                       pad=5, pad_y=5, radius=8, draw=circuit_words(i), lit=(24, 132, 168), glow=.2,
                       on="ckt%d_on.png" % i, off="ckt%d_off.png" % i))
    x, y, w, h = face3d.SCREEN
    wg.append(dict(kind="curve", param="Balance", id="curve", x=x, y=y, w=w, h=h, cx=x + w / 2, cy=y + h / 2))
    return wg


def placed(ch):
    wg = skin.place(ch, page_widgets())
    for w in wg:
        if w["kind"] == "curve":
            w["box"] = [*ch.centred(w["cx"], w["cy"], w["w"], w["h"]), w["w"], w["h"]]
    return wg


def pedal_rects(face, ch):
    return [skin.qrect([w for w in face if w.get("deck") == c + 1], col, pad=2, ch=ch) for c, col in enumerate(DECK_COLS)]


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def build_tui(face, cha):
    defs = list(skin.defs(face, VALUE).items())
    ch = []
    for w in face:
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "curve":
            img = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "curve.png"), ("numFrames", FRAMES), ("handleName", "Data"))
            ch.append(entry("fold picture", "Image", img, "%d %d %d %d" % tuple(w["box"]), "No", "Show", "Always", remap=remap))
        else:
            ch.append(skin.entry_for(w, H, remap))
    bgc = "ff0c2630"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], ch, "ff141010", bg_image="bg_pedal.png")),
                ("qlinkBoundsData", pedal_rects(face, cha)))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff141010", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(groups):
        m = {}
        for c, params in enumerate(groups):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(DECK_COLS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"),
                   ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    prog = qmap(DECK_COLS)
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, face, assets, qrects=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    fnt = ImageFont.truetype(SEMI, 21)
    for w in face:
        if w["kind"] == "curve":
            fr = stomp3d.frame(assets["curve.png"], int(round(NORM["Balance"] * (FRAMES - 1))), FRAMES)
            im.alpha_composite(fr, tuple(w["box"][:2]))
        else:
            skin.preview(im, w, assets, NORM.get, DEMO_TEXT.get(w["param"], ""), fnt, VALUE)
    for q in qrects or ():
        x, y, w, h = map(int, q.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters differ from the skin's list:\n%s\n%s" % (names, PARAMS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--marker-font", default="sedgwick", help="sedgwick (ships) or a path to a font for mock-ups only")
    a = ap.parse_args()
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    check_params(a.params)
    if a.scene:
        face3d.build(page_widgets()).export(a.scene)
        return
    ch = stomp3d.Chassis(CHASSIS)
    face = placed(ch)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(250, 250, 246), width=5.0, edge=None, r0=.20, r1=.76)
    deck_line = dict(color=(236, 244, 240), width=3.6, edge=None, r0=.14, r1=.72)
    skin.save_parts(ch, [w for w in face if w["kind"] != "curve"], save, {"big": line, "deck": deck_line}, SEMI)
    sw, sh = face3d.SCREEN[2], face3d.SCREEN[3]
    strip = Image.new("RGBA", (sw, sh * FRAMES))
    for e in range(FRAMES):
        strip.paste(curve_frame(e, sw, sh), (0, e * sh))
    save("curve.png", strip)
    bg_pedal = ch.background()
    bg_pedal.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui(face, ch)) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        render_preview(bg_pedal, face, assets, pedal_rects(face, ch)).convert("RGB").save(os.path.join(a.preview, "Shriekz - PEDAL.png"))
        render_preview(bg_pedal, face, assets).convert("RGB").save(os.path.join(a.preview, "Shriekz - PEDAL (clean).png"))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Shriekz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
