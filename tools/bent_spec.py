"""bent_spec.py - Shriekz's BENT page: the three-transistor and coil board after a bender got to it.

Drawn by tools/bent_board.py (the family's shared board). This file only says what is on this board.
Peacock solder mask, a shrieking peacock in the copper, REV GC-121.

Q-Links in two columns (one per side), registered here at import so bent_board.py stays the shared one.
"""
import bent_board as bb

bb.MASKS.setdefault("peacock", dict(sub=(6, 34, 44), pour=(14, 78, 96), hi=(20, 98, 118), hi2=(38, 130, 150),
                                     hatch=(34, 128, 146), panel=(5, 24, 32), line=(206, 238, 240),
                                     dim=(176, 220, 224), edge=(4, 22, 30), bevel=(32, 108, 128)))

_mascot_mask = bb.mascot_mask


def _peacock_mask(kind, x, y, s=1.0):
    """The shrieking peacock, pressed into the copper."""
    if kind != "peacock":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image
    import face3d
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    a = face3d.peacock(128).getchannel("A")
    a = a.resize((int(128 * s * bb.K), int(96 * s * bb.K)), Image.LANCZOS)
    m.paste(a, (int(x * bb.K), int(y * bb.K)))
    return m, [], []


bb.mascot_mask = _peacock_mask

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
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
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


POTS_Y = 78
POTS_X = (540, 700)
Q = ((420, 230), (530, 230), (850, 230))                   # input PNP, driver, coil driver
D1, D2 = (600, 478), (720, 478)
COIL = (668, 232)
BATT = (866, 440)


def _transistor(d, x, y, label, kind):
    bb.silk_text(d, (x - 12, y + 30), label, 13, bold=True)
    for dx in (-13, 0, 13):
        bb.solder_joint(d, x + dx, y + 17, 4.6)
    d.pieslice([bb.P(x - 23), bb.P(y - 23), bb.P(x + 23), bb.P(y + 23)], 140, 400, fill=(20, 20, 22), outline=(70, 68, 72), width=bb.PW(1.4))
    bb.silk_text(d, (x - 16, y - 12), kind, 12)


def parts(d, lyr):
    _ = lyr
    for x, lab in zip(POTS_X, ("VOLUME", "BOOST")):
        bb.pot(d, x, POTS_Y, 22, "")
        bb.silk_text(d, (x + 28, POTS_Y - 30), lab, 12)
    for (x, y), lab, kind in zip(Q, ("Q1", "Q2", "Q3"), ("PNP", "NPN", "NPN")):
        _transistor(d, x, y, lab, kind)
    # the little transformer: laminations, bobbin, five legs
    cx, cy = COIL
    d.rounded_rectangle([bb.P(cx - 52), bb.P(cy - 40), bb.P(cx + 52), bb.P(cy + 40)], radius=bb.PW(5), fill=(92, 96, 102),
                        outline=(172, 176, 182), width=bb.PW(1.6))
    for k in range(9):
        d.line([(bb.P(cx - 48 + k * 12), bb.P(cy - 38)), (bb.P(cx - 48 + k * 12), bb.P(cy + 38))], fill=(64, 68, 74), width=bb.PW(1.2))
    d.rounded_rectangle([bb.P(cx - 26), bb.P(cy - 28), bb.P(cx + 26), bb.P(cy + 28)], radius=bb.PW(8), fill=(196, 140, 66))
    bb.silk_text(d, (cx - 22, cy - 8), "T1", 14, fill=(30, 20, 10), bold=True)
    for dx in (-36, -12, 12, 36):
        bb.solder_joint(d, cx + dx, cy + 48, 4.6)
    for (x, y), lab in zip((D1, D2), ("D1 Ge", "D2 Ge")):
        bb.glass_diode(d, x, y, (214, 140, 90), (20, 20, 20), 44, 15)
        bb.silk_text(d, (x - 20, y - 26), lab, 12)
    bb.electrolytic(d, 420, 470, 17, "100u")
    bb.film_box(d, 800, 340, 54, 28, "100n", (40, 90, 70))
    bb.resistor(d, 450, 570, 160)
    bb.resistor(d, 770, 890, 160)
    bb.battery_9v(d, BATT[0] - 40, BATT[1], 130, 72)
    bb.silk_text(d, (BATT[0] - 12, BATT[1] - 20), "BT1  9V", 13, bold=True)


def _k(col, k, param, name, to):
    pad = lpad(k) if col == 0 else rpad(k)
    return dict(kind="knob", param=param, name=name, pad_dx=LPAD if col == 0 else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="peacock",
    title="SHRIEKZ",
    rev="REV GC-121",
    mascot=("peacock", 548, 280, 1.45),
    seed=121,
    top=[
        _k(0, 0, "Howl", "Howl", (Q[0][0] - 24, Q[0][1] - 10)),
        _k(0, 1, "Starve", "Starve", (Q[0][0] - 26, Q[0][1] + 14)),
        _k(0, 2, "Cross", "Cross", (Q[0][0] - 20, Q[0][1] + 60)),
        _k(0, 3, "Finger", "Finger", (396, 470)),
    ],
    bottom=[
        dict(kind="knob", param="Loose Leg", name="Loose Leg", pad_dx=RPAD, to=(POTS_X[1] + 30, 112),
             path=[rpad(0), (928, rpad(0)[1]), (906, 52), (906, 112), (890, 128), (790, 128), (774, 112), (POTS_X[1] + 30, 112)]),
        _k(1, 1, "Whistle", "Whistle", (Q[2][0] + 28, Q[2][1])),
        dict(kind="seg", param="Diodes", name="Diodes", options=["Stock", "Swap", "LED"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(POTS_X[0], POTS_Y + 26), (POTS_X[0], 150), (Q[0][0], 150), (Q[0][0], Q[0][1] - 24)],
        [(Q[0][0] + 13, Q[0][1] + 17), (Q[1][0] - 30, Q[1][1] + 17), (Q[1][0] - 13, Q[1][1] + 17)],
        [(Q[1][0] + 13, Q[1][1] + 17), (Q[1][0] + 40, 280), (COIL[0] - 36, 280)],
        [(POTS_X[1], POTS_Y + 26), (POTS_X[1], 170), (Q[1][0], 170), (Q[1][0], Q[1][1] - 24)],
        [(COIL[0] + 36, 280), (Q[2][0] - 40, 280), (Q[2][0] - 13, Q[2][1] + 17)],
        [(D1[0], D1[1] - 40), (D1[0], 440), (COIL[0] - 12, 440), (COIL[0] - 12, 282)],
        [(D2[0], D2[1] - 40), (D2[0], 420), (COIL[0] + 12, 420), (COIL[0] + 12, 282)],
    ],
    parts=parts,
    tape=[(Q[1][0], Q[1][1] - 20, 74, 18, -9, 110)],
    wires=[((Q[0][0] + 10, Q[0][1] - 18), (Q[0][0] + 80, Q[0][1] - 90), (Q[2][0] - 90, Q[2][1] - 90), (Q[2][0] - 8, Q[2][1] - 18), (240, 180, 40))],
    leads=[],
    glue=[(660, 500, 16, 10)],
    kapton=[],
    sticker=(850, 384),
    notes=[
        (350, 112, "patched back in", 18, -4),
        (428, 322, "shrieks here", 18, 4),
        (432, 372, "touch me", 18, -3),
        (746, 196, "coil talks back", 18, 4),
        (810, 292, "crossed", 18, -4),
        (428, 420, "flat battery", 18, -3),
        (540, 524, "wobbly leg", 18, 3),
        (866, 524, "flip it", 20, -5),
    ],
    arrows=[[(920, 532), (936, 528), (950, 516)]],
    skulls=[(925, 232, 10)],
    stars=[(640, 124)],
    tag=(520, 180),
    legend=(560, 548),
)

PRODUCT = "Shriekz"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Howl": (0.0, "Off"), "Starve": (0.45, "45 %"), "Cross": (0.2, "20 %"), "Finger": (0.35, "35 %"),
        "Loose Leg": (0.25, "25 %"), "Whistle": (0.0, "Off"), "Diodes": (0.0, "Stock"), "Bend": (1, "")}
