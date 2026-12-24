"""Shriekz's PEDAL page as a stomp3d scene: the small folded-steel box in peacock blue enamel, and beside it our control
deck (deep teal, four Q-Link columns, the wave-folding picture, three circuit keys and a small steel guide).
make_skin.py --scene exports it, tools/stomp3d/bake.py bakes it into tools/chassis/. The script wordmark, the scrollwork
frame and the shrieking peacock are drawn here. MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")   # OFL (Barlow)
CAPS = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")                  # OFL (Montserrat)
K = stomp3d.K

FACE = (16, 6, 384, 598)
DECK = (418, 6, 879, 616)
CARD = (946, 432, 322, 166)

COLS = (484, 612, 740, 866)
ROWS = (114, 246, 378, 510)
NAME_DY, WIN_DY, WIN_W, WIN_H = 45, 72, 108, 27
KNOB, PEDAL_KNOB = 64, 92

# face positions, relative to FACE (measured off the front photo, about 2.04 px per photo px)
PEDAL_KNOBS = {"Volume": (94, 74), "Boost": (290, 74)}
LED_AT = (290, 404)
FS_AT = (192, 408)

SCREEN = (946, 88, 322, 218)                       # x, y, w, h
CKT_KEYS_Y = 366
CKT_KEYS_X = (999, 1107, 1215)

BLUE, BLUE_LO = (22, 104, 164), (16, 86, 140)     # peacock enamel, softened
CREAM = (238, 238, 230)
TEAL, TEAL_LO = (18, 52, 62), (12, 38, 48)
DCREAM = (226, 232, 224)
DIM = (150, 178, 180)
INK = (14, 22, 26)


def rr(d, r, rad, inset=0, **kw):
    x, y, w, h = r
    d.rounded_rectangle([x + inset, y + inset, x + w - inset, y + h - inset], radius=max(1, rad - inset), **kw)


# ------------------------------------------------------------------------------------------------------------------
# Our own script: each stroke is a chain of cubic Beziers drawn with a broad nib held at an angle
# ------------------------------------------------------------------------------------------------------------------
def _bez(p0, p1, p2, p3, n=60):
    out = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return out


def _stroke(start, *curves):
    pts, p = [start], start
    for c1, c2, p3 in curves:
        pts += _bez(p, c1, c2, p3)[1:]
        p = p3
    return pts


# (advance, [strokes]); y grows downward, baseline 100, small letters start at 52, tall ones at 6
BIG_S = [
    _stroke((66, 36), ((86, 40), (96, 10), (68, 3)), ((40, -4), (8, 14), (14, 40)), ((20, 62), (68, 54), (70, 76)),
            ((72, 100), (30, 112), (10, 96)), ((-6, 82), (4, 62), (22, 64)), ((38, 66), (38, 86), (24, 85)),
            ((17, 84), (16, 76), (23, 74))),
]
BIG_S_HAIR = [_stroke((66, 36), ((54, 34), (50, 20), (62, 18)), ((72, 17), (74, 27), (66, 27)))]
LETTERS = {
    "h": (50, [_stroke((0, 78), ((14, 62), (32, 36), (30, 18)), ((29, 2), (18, 6), (16, 26)), ((13, 50), (10, 80), (7, 101))),
               _stroke((9, 80), ((18, 58), (38, 46), (38, 60)), ((38, 72), (30, 88), (33, 96)), ((36, 105), (45, 98), (52, 86)))]),
    "r": (38, [_stroke((2, 86), ((8, 74), (13, 62), (15, 51)), ((17, 62), (27, 60), (34, 55)),
                       ((31, 68), (23, 86), (25, 95)), ((27, 105), (35, 99), (40, 87)))]),
    "i": (30, [_stroke((2, 86), ((8, 74), (13, 63), (16, 53)), ((12, 70), (5, 90), (11, 98)), ((17, 105), (26, 97), (32, 86)))]),
    "e": (40, [_stroke((2, 87), ((18, 85), (36, 70), (34, 58)), ((31, 47), (14, 56), (10, 74)),
                       ((6, 96), (18, 103), (28, 99)), ((35, 96), (39, 91), (42, 86)))]),
    "k": (50, [_stroke((0, 80), ((14, 64), (32, 36), (30, 18)), ((29, 2), (18, 6), (16, 26)), ((13, 50), (10, 80), (6, 101))),
               _stroke((10, 78), ((20, 58), (44, 46), (40, 63)), ((36, 76), (22, 76), (15, 76)),
                       ((30, 77), (27, 92), (32, 98)), ((37, 105), (45, 97), (52, 86)))]),
    "z": (54, [_stroke((2, 66), ((9, 50), (18, 55), (27, 58)), ((34, 60), (40, 56), (44, 51)),
                       ((34, 70), (18, 86), (7, 99)), ((20, 88), (30, 101), (40, 101)), ((50, 101), (56, 93), (60, 82)))]),
}


def wordmark(width=340, fill=CREAM):
    """"Shriekz": a swirling capital and six joined letters. Returns an RGBA picture at K x, `width` flat px wide."""
    S = 8.0
    im = Image.new("L", (int(540 * S), int(170 * S)), 0)
    d = ImageDraw.Draw(im)
    nib = math.radians(-38)
    slant = 0.30

    def T(x, y):
        return ((x + (100 - y) * slant + 30) * S, (y + 24) * S)

    def pen(pts, thick, thin, taper=(10, 14)):
        dense = []
        for a, b in zip(pts, pts[1:]):
            n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / .25))
            dense += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]
        dense.append(pts[-1])
        total = len(dense)
        for i, (x, y) in enumerate(dense):
            a, b = dense[max(0, i - 6)], dense[min(total - 1, i + 6)]
            ang = math.atan2(b[1] - a[1], b[0] - a[0])
            w = thin + (thick - thin) * abs(math.sin(ang - nib)) ** 1.6
            end = min(1.0, .45 + i / (taper[0] * 4.0), .35 + (total - i) / (taper[1] * 4.0))
            r = w * end * S / 2
            cx, cy = T(x, y)
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)

    def moved(st, dx, sx=1.0, sy=1.0, dy=0.0):
        return [(x * sx + dx, y * sy + dy) for x, y in st]

    # the capital stands taller than the rest and curls in on itself
    for st in BIG_S:
        pen(moved(st, 0, 1.22, 1.20, -12), 15.5, 3.4)
    for st in BIG_S_HAIR:
        pen(moved(st, 0, 1.22, 1.20, -12), 6.5, 2.6)
    x = 96.0
    for c in "hriekz":
        adv, strokes = LETTERS[c]
        for st in strokes:
            pen(moved(st, x), 11.0, 3.4)
        if c == "i":
            cx, cy = T(x + 21, 34)
            d.ellipse([cx - 6 * S, cy - 6 * S, cx + 6 * S, cy + 6 * S], fill=255)
        x += adv
    # a long return stroke swinging back under the word
    pen(_stroke((x + 4, 86), ((x - 6, 118), (x - 90, 128), (x - 176, 120)), ((x - 206, 117), (x - 222, 122), (x - 232, 130))),
        7.5, 1.6, taper=(6, 60))
    box = im.getbbox()
    im = im.crop(box)
    h = int(round(width * K * im.height / im.width))
    m = im.resize((int(width * K), h), Image.LANCZOS)
    out = Image.new("RGBA", m.size, tuple(fill) + (0,))
    out.putalpha(m)
    return out


# ------------------------------------------------------------------------------------------------------------------
# Our own scrollwork frame for the mark
# ------------------------------------------------------------------------------------------------------------------
def cartouche(w=236, h=92, fill=CREAM):
    S = 8
    m = Image.new("L", (w * S, h * S), 0)
    d = ImageDraw.Draw(m)
    cx, cy = w / 2.0, h / 2.0

    def line(pts, wd):
        for mx, my in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
            q = [((cx + mx * x) * S, (cy + my * y) * S) for x, y in pts]
            d.line(q, fill=255, width=int(wd * S), joint="curve")
            for p in (q[0], q[-1]):
                r = wd * S / 2
                d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=255)

    # one quarter, mirrored four ways: a scalloped top, a curled corner, a pinched end
    line(_stroke((0, -35), ((14, -35), (16, -41), (28, -40)), ((40, -39), (40, -32), (54, -32)),
                 ((68, -32), (74, -41), (88, -37)), ((102, -33), (104, -18), (94, -15)),
                 ((86, -13), (83, -23), (90, -25)), ((94, -26), (96, -22), (93, -21))), 3.6)
    line(_stroke((94, -15), ((100, -10), (106, -10), (114, 0))), 3.6)
    line(_stroke((0, -29), ((30, -29), (46, -25), (66, -26)), ((78, -28), (86, -30), (86, -20)),
                 ((86, -10), (96, -6), (104, 0))), 1.5)
    line(_stroke((0, -44), ((6, -44), (10, -42), (12, -40))), 2.4)
    d.ellipse([(cx - 3) * S, (cy - 45) * S, (cx + 3) * S, (cy - 39) * S], fill=255)
    d.ellipse([(cx - 3) * S, (cy + 39) * S, (cx + 3) * S, (cy + 45) * S], fill=255)
    m = m.resize((w * K, h * K), Image.LANCZOS)
    out = Image.new("RGBA", m.size, tuple(fill) + (0,))
    out.putalpha(m)
    return out


# ------------------------------------------------------------------------------------------------------------------
# The shrieking peacock (BENT page)
# ------------------------------------------------------------------------------------------------------------------
def peacock(w=128, h=96, fill=(255, 255, 255)):
    """A peacock mid-shriek: fanned tail with eyes behind, head thrown up, crest and open beak."""
    S = 8 * w / 128.0
    m = Image.new("L", (int(128 * S), int(96 * S)), 0)
    d = ImageDraw.Draw(m)

    def P(pts):
        return [(x * S, y * S) for x, y in pts]

    def disc(x, y, r, v=255):
        d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=v)

    # the fan: nine feathers, each a shaft ending in an eye
    for k in range(9):
        a = math.radians(196 + k * 18.5)
        ex, ey = 64 + 52 * math.cos(a), 72 + 52 * math.sin(a)
        d.line(P([(64, 74), (ex, ey)]), fill=255, width=int(2.0 * S))
        for f in (.45, .62, .79):
            px, py = 64 + (ex - 64) * f, 74 + (ey - 74) * f
            for s in (-1, 1):
                d.line(P([(px, py), (px + 9 * math.cos(a + s * .75), py + 9 * math.sin(a + s * .75))]), fill=255, width=int(1.4 * S))
        disc(ex, ey, 9.5)
        disc(ex, ey, 6.0, 0)
        disc(ex, ey + 1.0, 3.2)
    # clear the middle so the bird stands out, then body, neck and head
    body = _stroke((52, 94), ((42, 80), (50, 68), (60, 66)), ((64, 60), (56, 50), (56, 40)), ((56, 26), (66, 22), (74, 26)),
                   ((80, 30), (78, 38), (72, 40)), ((66, 42), (68, 50), (74, 62)), ((86, 72), (86, 86), (76, 94)))
    d.line(P(body + body[:1]), fill=0, width=int(7 * S), joint="curve")
    d.polygon(P(body), fill=255)
    # open beak, thrown upward
    d.polygon(P([(74, 27), (100, 15), (78, 35)]), fill=0)
    d.polygon(P([(73, 26), (97, 16), (77, 31)]), fill=255)
    d.polygon(P([(73, 37), (93, 39), (72, 42)]), fill=255)
    disc(70, 31, 2.8, 0)
    for dx, dy in ((-9, -13), (0, -16), (9, -13)):
        d.line(P([(65, 24), (65 + dx, 24 + dy)]), fill=255, width=int(1.6 * S))
        disc(65 + dx, 24 + dy, 2.8)
    # the cry
    for r in (8, 14):
        d.arc([(96 - r) * S, (28 - r) * S, (96 + r) * S, (28 + r) * S], -30, 40, fill=255, width=int(2 * S))
    m = m.resize((int(w * K), int(h * K)), Image.LANCZOS)
    out = Image.new("RGBA", m.size, tuple(fill) + (0,))
    out.putalpha(m)
    return out


def pedal(pr):
    fx, fy, fw, fh = FACE
    d = pr.d
    # the folds of the steel: the two side flanges, the step under the knobs, the turned-down front edge
    for x, sgn in ((fx + 13, 1), (fx + fw - 13, -1)):
        d.line([(x, fy + 8), (x, fy + fh - 10)], fill=(14, 62, 98, 255), width=3.0)
        d.line([(x + 2.4 * sgn, fy + 8), (x + 2.4 * sgn, fy + fh - 10)], fill=(98, 176, 218, 200), width=1.4)
    d.line([(fx + 14, fy + 190), (fx + fw - 14, fy + 190)], fill=(14, 62, 98, 255), width=3.0)
    d.line([(fx + 14, fy + 192.6), (fx + fw - 14, fy + 192.6)], fill=(104, 182, 224, 230), width=1.8)
    d.rectangle([fx + 14, fy + 552, fx + fw - 14, fy + fh - 8], fill=(18, 88, 142, 255))
    d.line([(fx + 14, fy + 551), (fx + fw - 14, fy + 551)], fill=(110, 188, 228, 235), width=2.2)
    for name, x in (("VOLUME", 94), ("BOOST", 290)):
        pr.text((fx + x, fy + 156), name, CAPS, 22, (250, 250, 244), track=1.0, variation="ExtraBold")
    art = wordmark(342)
    y0 = fy + 214
    pr.paste(art, fx + (fw - 342) / 2 + 2, y0)
    pr.note("Shriekz", (fx + 25, y0 + 4, fx + fw - 25, y0 + art.height / K - 4), 80, CREAM, wide=True)
    frame = cartouche().resize((228 * K, 90 * K), Image.LANCZOS)
    pr.paste(frame, fx + fw / 2 - 114, fy + 457)
    pr.mark(gc_mark, fx + fw / 2, fy + 502, 118, CREAM)


def deck(pr, widgets):
    dx, dy, dw, dh = DECK
    d = pr.d
    rr(d, DECK, 20, 9, outline=(70, 120, 132, 255), width=1.2)
    for x, t in zip(COLS, ("PLAY", "SHAPE", "MORE", "UNDER")):
        pr.text((x, 40), t, SEMI, 19, DCREAM, track=2.6)
        d.line([(x - 50, 40), (x - 40, 40)], fill=(90, 140, 148), width=1.0)
        d.line([(x + 40, 40), (x + 50, 40)], fill=(90, 140, 148), width=1.0)
    d.line([(932, 28), (932, 600)], fill=(54, 100, 112), width=1.4)
    pr.text((1107, 40), "CONTROL DECK", SEMI, 19, DCREAM, track=2.4)
    pr.text((1107, 62), "ours, not on the pedal", SEMI, 17.6, DIM, track=.4)
    for w in widgets:
        if not w.get("name"):
            continue
        pr.text((w["cx"], w["cy"] + NAME_DY + w.get("name_dy", 0)), w["name"], SEMI, 19, DCREAM, track=1.0)
    x, y, w, h = SCREEN
    d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(6, 20, 26, 255))
    pr.text((1107, CKT_KEYS_Y + 44), "CIRCUIT  /  three octave makers", SEMI, 17.6, DIM, track=.5)
    x0, y0, cw, ch = CARD
    rr(d, CARD, 8, 5, outline=(60, 62, 62, 255), width=1.4)
    for i, (a, b) in enumerate((("Script", "coil and germanium: big"), ("Ringer", "splitter: a clean ring"),
                                ("Velvet", "two fuzzes: thick"))):
        ry = y0 + 32 + i * 42
        pr.text((x0 + 18, ry), a, SEMI, 21, (10, 66, 104), track=.4, anchor="lm")
        pr.text((x0 + 92, ry), b, SEMI, 19, INK, track=.3, anchor="lm")
        if i:
            d.line([(x0 + 18, ry - 21), (x0 + cw - 18, ry - 21)], fill=(150, 150, 146), width=1.0)


def build(widgets):
    """widgets = make_skin.page_widgets(): every live control in flat positions."""
    big = dict(shape="fluted", height=.52, skirt=(16, 17, 20), cap_color=(17, 18, 21), cap=.80, rough=.34, coat=.45)
    small = dict(shape="fluted", height=.36, skirt=(12, 14, 16), cap_color=(16, 19, 22), cap=.76, rough=.34, coat=.5)
    fx, fy, fw, fh = FACE
    sc = stomp3d.Scene(
        slabs=[dict(id="card", rect=list(CARD), height=.47, radius=9, color=(214, 216, 210), color2=(196, 199, 194), finish="satin", bevel=.022),
               dict(id="face", rect=list(FACE), height=.95, radius=12, color=BLUE, color2=BLUE_LO, finish="satin", bevel=.055,
                    screws=[[fx + 7, fy + 232], [fx + fw - 7, fy + 232], [fx + 7, fy + 500], [fx + fw - 7, fy + 500]],
                    jacks=[[-1, 250], [1, 250]]),
               dict(id="deck", rect=list(DECK), height=.42, radius=22, color=TEAL, color2=TEAL_LO, finish="satin", bevel=.09,
                    screws=[[DECK[0] + 16, DECK[1] + 16], [DECK[0] + DECK[2] - 30, DECK[1] + 16],
                            [DECK[0] + 16, DECK[1] + DECK[3] - 16], [DECK[0] + DECK[2] - 30, DECK[1] + DECK[3] - 16]]),
               dict(id="foot_l", rect=[fx + 34, fy + fh - 12, 78, 30], height=.24, radius=12, color=(16, 16, 18), color2=(12, 12, 14),
                    finish="satin", bevel=.06),
               dict(id="foot_r", rect=[fx + fw - 112, fy + fh - 12, 78, 30], height=.24, radius=12, color=(16, 16, 18),
                    color2=(12, 12, 14), finish="satin", bevel=.06)],
        styles={"big": big, "deck": small})
    pr = sc.print
    pedal(pr)
    deck(pr, widgets)
    sc.screen(SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2, SCREEN[2], SCREEN[3], (6, 20, 26), bezel=7)
    sc.live("fold", SCREEN[0], SCREEN[1], SCREEN[2], SCREEN[3])
    skin.scene(sc, [w for w in widgets if w["kind"] != "curve"], SEMI, window=(7, 20, 26), rim=(92, 134, 142), key=(40, 66, 74))
    return sc
