#!/usr/bin/env python3
"""make_skin.py - draws Series 9's guitar-pedal artwork and writes its hand-made MPC skin.

Run from anywhere:  python3 "plugins/Series 9/tools/make_skin.py"
Writes "plugins/Series 9/skins/" (TUI.json, Q-Links.json and every PNG). build.py copies that folder
verbatim into "Plugin Skins/".

Look: a stompbox on a pedalboard. The enclosure is powder-coated die-cast metal that changes colour
and silkscreen with the ENGINE (8 film-strip frames), with four pedal knobs, a 9-position voice
selector, an octave switch and two stomp footswitches with LEDs. Beside it: a TRACKING panel (LED
ladder of the 16 band meters + input trims) and a MODEL panel (engine, reverb, width, volume).
The TRIM page is the inside of the pedal: a circuit board with sixteen trimpots.
All artwork is original and generated here with Pillow (fonts: the SDK's Titillium Web, SIL OFL).

Parameter indices MUST match src/Series9.cpp.
"""
import json, math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "skins")
FONTS = os.path.normpath(os.path.join(HERE, "..", "..", "..", "tools", "fonts"))
os.makedirs(OUT, exist_ok=True)

# ---------------------------------------------------------------- parameter map (src/Series9.cpp)
(P_MASTER, P_EFFECT, P_DRY, P_MOD, P_CTRL, P_ENGINE, P_VOICE, P_ENGAGE, P_LATCH, P_SENS, P_GATE, P_FOCUS,
 P_ATTACK, P_RELEASE, P_TONE, P_BRIGHT, P_OCTAVE, P_REVERB, P_WIDTH) = range(19)
P_LED0 = 19            # 16 band meters
P_INLEVEL = 35
ENGINES = ["Tonewheel", "Combo", "Tape", "Keys", "Synth", "Ensemble", "Bass", "Pixel"]
MODNAME = ["ROTOR SPEED", "VIBRATO", "WOW", "TREMOLO", "FILTER ENV", "ENSEMBLE", "DRIVE", "ARP RATE"]
CTRLNAME = ["DRIVE", "BRIGHT", "SWELL", "DECAY", "CUTOFF", "SWELL", "CUTOFF", "CRUSH"]

# ---------------------------------------------------------------- palette
BOARD = (18, 17, 20)
PANEL = (30, 29, 33)
CREAM = (246, 236, 214)
AMBER = (255, 176, 46)
GREY = (150, 146, 140)
WINDOW = (14, 13, 15)
# enclosure colour, silkscreen ink, accent per engine
ENC = [
    ((150, 86, 46), CREAM, (255, 196, 110)),        # Tonewheel: walnut orange
    ((196, 36, 46), CREAM, (255, 210, 120)),        # Combo: red
    ((136, 112, 40), CREAM, (255, 220, 140)),        # Tape: olive mustard
    ((22, 128, 124), CREAM, (150, 255, 230)),       # Keys: teal
    ((92, 52, 152), (244, 234, 255), (200, 160, 255)),  # Synth: purple
    ((46, 102, 150), CREAM, (170, 220, 255)),           # Ensemble: steel blue
    ((50, 50, 56), CREAM, (255, 160, 60)),               # Bass: charcoal
    ((236, 66, 156), (255, 255, 255), (255, 230, 120)), # Pixel: hot pink
]

def hexc(rgb, a=255): return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])

def font(style, size):
    f = {"Bold": "TitilliumWeb-Bold.ttf", "SemiBold": "TitilliumWeb-SemiBold.ttf", "Black": "TitilliumWeb-Black.ttf",
         "Regular": "TitilliumWeb-Regular.ttf", "Light": "TitilliumWeb-Light.ttf"}[style]
    try: return ImageFont.truetype(os.path.join(FONTS, f), int(size))
    except Exception: return ImageFont.load_default()

SS = 2  # supersampling

def save(img, name):
    img.save(os.path.join(OUT, name))
    return name

def glow(layer, radius, strength=1.0):
    g = layer.filter(ImageFilter.GaussianBlur(radius))
    if strength != 1.0:
        g.putalpha(g.split()[3].point(lambda v: min(255, int(v * strength))))
    return g

def grain(img, amount=10, seed=1, box=None):
    """Powder-coat / tolex grain: random light/dark speckle."""
    rnd = random.Random(seed)
    w, h = img.size
    n = Image.effect_noise((w, h), 64).convert("L")
    n = n.point(lambda v: 128 + int((v - 128) * amount / 64))
    lay = Image.merge("RGBA", (n, n, n, Image.new("L", (w, h), 40)))
    base = img.copy()
    out = ImageChops.overlay(base.convert("RGB"), lay.convert("RGB")).convert("RGBA")
    out.putalpha(img.split()[3])
    return out

def mix(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

# ---------------------------------------------------------------- pedal geometry (absolute, 1280 x 628)
EX, EY, EW, EH = 256, 8, 768, 612                 # enclosure
KNOB_CX = [EX + 96 + i * 192 for i in range(4)]   # pedal knob centres
KNOB_Y = 46                                        # top of pedal knob images (112 px)
VOICE = (EX + 196, 254, 196)                       # voice selector x, y, size
OCT_X = [EX + 448 + i * 100 for i in range(3)]; OCT_Y = 358
VNAME = (EX + 440, 262, 300, 44)                   # voice name window
FS = [(EX + 158, 494), (EX + 470, 494)]            # footswitches (120 x 120)
LED = [(EX + 86, 508), (EX + 398, 508)]            # LEDs (40 x 40)
LP = (14, 8, 226, 612)                             # left panel
RP = (1040, 8, 226, 612)                           # right panel

def screw(d, cx, cy, r):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(196, 198, 202, 255), outline=(90, 90, 96, 255), width=max(1, r // 6))
    d.ellipse([cx - r * 0.7, cy - r * 0.7, cx + r * 0.7, cy + r * 0.7], fill=(170, 172, 178, 255))
    w = max(2, r // 4)
    d.line([(cx - r * 0.55, cy - r * 0.55), (cx + r * 0.55, cy + r * 0.55)], fill=(70, 70, 76, 255), width=w)
    d.line([(cx - r * 0.55, cy + r * 0.55), (cx + r * 0.55, cy - r * 0.55)], fill=(70, 70, 76, 255), width=w)

def window(d, box, r=8):
    x, y, w, h = box
    d.rounded_rectangle([x, y, x + w, y + h], radius=r, fill=WINDOW + (255,), outline=(0, 0, 0, 255), width=2)
    d.line([(x + r, y + h - 1), (x + w - r, y + h - 1)], fill=(255, 255, 255, 40), width=1)

# ---------------------------------------------------------------- engine icons (silkscreen line art)
def icon(d, e, cx, cy, s, ink):
    col = ink + (255,)
    lw = max(2, int(s * 0.045))
    if e == 0:   # drawbars
        hs = [0.9, 0.7, 1.0, 0.55, 0.8, 0.35, 0.6, 0.25, 0.45]
        for i, h in enumerate(hs):
            x = cx - s * 0.48 + i * s * 0.12
            d.rectangle([x, cy - s * 0.4, x + s * 0.07, cy - s * 0.4 + s * 0.8 * h], fill=col)
            d.rectangle([x - s * 0.015, cy - s * 0.4 + s * 0.8 * h, x + s * 0.085, cy - s * 0.4 + s * 0.8 * h + s * 0.08], fill=col)
    elif e == 1:   # keyboard
        x0, y0, w, h = cx - s * 0.5, cy - s * 0.3, s, s * 0.6
        d.rectangle([x0, y0, x0 + w, y0 + h], outline=col, width=lw)
        for i in range(1, 7): d.line([(x0 + w * i / 7, y0), (x0 + w * i / 7, y0 + h)], fill=col, width=lw)
        for i in [1, 2, 4, 5, 6]: d.rectangle([x0 + w * i / 7 - w * 0.045, y0, x0 + w * i / 7 + w * 0.045, y0 + h * 0.6], fill=col)
    elif e == 2:   # tape reels
        for dx in (-0.25, 0.25):
            x = cx + dx * s; r = s * 0.22
            d.ellipse([x - r, cy - r, x + r, cy + r], outline=col, width=lw)
            d.ellipse([x - r * 0.25, cy - r * 0.25, x + r * 0.25, cy + r * 0.25], fill=col)
            for a in range(3):
                ang = a * 2.094
                d.line([(x + math.cos(ang) * r * 0.3, cy + math.sin(ang) * r * 0.3), (x + math.cos(ang) * r * 0.85, cy + math.sin(ang) * r * 0.85)], fill=col, width=lw)
        d.line([(cx - 0.25 * s, cy + s * 0.22), (cx - 0.05 * s, cy + s * 0.36), (cx + 0.05 * s, cy + s * 0.36), (cx + 0.25 * s, cy + s * 0.22)], fill=col, width=lw)
    elif e == 3:   # tine + hammer
        for i in range(5):
            y = cy - s * 0.32 + i * s * 0.16
            L = s * (0.85 - i * 0.12)
            d.line([(cx - s * 0.45, y), (cx - s * 0.45 + L, y)], fill=col, width=lw)
            d.ellipse([cx - s * 0.47, y - s * 0.03, cx - s * 0.41, y + s * 0.03], fill=col)
    elif e == 4:   # saw wave into a filter curve
        pts = []
        for i in range(4):
            x = cx - s * 0.5 + i * s * 0.25
            pts += [(x, cy + s * 0.25), (x + s * 0.25, cy - s * 0.25)]
        d.line(pts, fill=col, width=lw)
        d.line([(cx - s * 0.5, cy + s * 0.35), (cx + s * 0.5, cy + s * 0.35)], fill=col, width=max(1, lw // 2))
    elif e == 5:   # f-hole pair
        for dx in (-0.2, 0.2):
            x = cx + dx * s
            d.arc([x - s * 0.1, cy - s * 0.42, x + s * 0.1, cy - s * 0.18], 180, 360 + 90, fill=col, width=lw)
            d.line([(x, cy - s * 0.3), (x, cy + s * 0.3)], fill=col, width=lw)
            d.arc([x - s * 0.1, cy + s * 0.18, x + s * 0.1, cy + s * 0.42], 0, 270, fill=col, width=lw)
            d.line([(x - s * 0.06, cy), (x + s * 0.06, cy)], fill=col, width=lw)
    elif e == 6:   # big slow sine with a down arrow (sub)
        pts = [(cx - s * 0.5 + t * s / 60, cy + math.sin(t / 60 * 2 * math.pi) * s * 0.28) for t in range(61)]
        d.line(pts, fill=col, width=lw + 1)
        d.polygon([(cx + s * 0.38, cy - s * 0.38), (cx + s * 0.5, cy - s * 0.38), (cx + s * 0.44, cy - s * 0.26)], fill=col)
    elif e == 7:   # pixel star sprite (original)
        grid = ["...#...", "...#...", "..###..", "#######", ".#####.", ".##.##.", "##...##"]
        p = s * 0.12
        for r, row in enumerate(grid):
            for c, ch in enumerate(row):
                if ch == "#":
                    x = cx - 3.5 * p + c * p; y = cy - 3.5 * p + r * p
                    d.rectangle([x, y, x + p * 0.92, y + p * 0.92], fill=col)

def ticks(d, cx, cy, r0, r1, ink, n=11, a0=135, a1=405):
    for i in range(n):
        a = math.radians(a0 + (a1 - a0) * i / (n - 1))
        d.line([(cx + math.cos(a) * r0, cy + math.sin(a) * r0), (cx + math.cos(a) * r1, cy + math.sin(a) * r1)],
               fill=ink + (230,), width=3 if i in (0, n - 1, n // 2) else 2)

def text(d, xy, s, f, fill, anchor="mm"):
    d.text(xy, s, font=f, fill=fill, anchor=anchor)

# ---------------------------------------------------------------- enclosure: colour body (per engine, half
# resolution, stretched), one sharp shared overlay, engine badge and MOD/CTRL captions (per engine, small).
BODY_SCALE = 2
BADGE = (EX + 12, 254, 180, 214)          # engine name + icon
SUBW = 184                                # MOD / CTRL function captions

def shadow_text(d, xy, s, f, fill=CREAM, anchor="mm", off=2):
    d.text((xy[0] + off, xy[1] + off), s, font=f, fill=(0, 0, 0, 150), anchor=anchor)
    d.text(xy, s, font=f, fill=fill + (255,) if len(fill) == 3 else fill, anchor=anchor)

def enclosure_body(e):
    base = ENC[e][0]
    W, H = EW // BODY_SCALE, EH // BODY_SCALE
    body = Image.new("RGBA", (W, H), (0, 0, 0, 0)); bd = ImageDraw.Draw(body)
    for y in range(H):
        t = y / H
        bd.line([(0, y), (W, y)], fill=mix(mix(base, (255, 255, 255), 0.12), mix(base, (0, 0, 0), 0.25), t) + (255,))
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle([3, 2, W - 6, H - 6], radius=19, fill=255)
    body.putalpha(mask)
    body = grain(body, 9, seed=e + 3)
    return body

def enclosure_overlay():
    W, H = EW * SS, EH * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(img, "RGBA")
    S = lambda v: v * SS
    d.rounded_rectangle([S(6), S(4), W - S(12), H - S(12)], radius=S(38), outline=(255, 255, 255, 70), width=S(3))
    d.rounded_rectangle([S(12), S(10), W - S(18), H - S(18)], radius=S(33), outline=(0, 0, 0, 80), width=S(2))
    for (x, y) in [(30, 28), (EW - 36, 28), (30, EH - 38), (EW - 36, EH - 38)]:
        screw(d, S(x), S(y), S(9))
    for i, cx in enumerate(KNOB_CX):
        x = cx - EX; cy = KNOB_Y + 56 - EY
        ticks(d, S(x), S(cy), S(62), S(72), CREAM)
        shadow_text(d, (S(x), S(cy + 86)), ["EFFECT", "DRY", "MOD", "CTRL"][i], font("Bold", S(24)), off=S(1))
        window(d, (S(x - 88), S(cy + 102), S(176), S(36)), S(8))
    vx, vy, vs = VOICE
    shadow_text(d, (S(vx - EX + vs / 2), S(vy - EY + vs + 16)), "VOICE", font("Bold", S(24)), off=S(1))
    nx, ny, nw, nh = VNAME
    window(d, (S(nx - EX), S(ny - EY), S(nw), S(nh)), S(9))
    shadow_text(d, (S(OCT_X[1] - EX + 46), S(OCT_Y - EY - 22)), "OCTAVE", font("Bold", S(24)), off=S(1))
    d.rounded_rectangle([S(OCT_X[0] - EX - 8), S(OCT_Y - EY - 6), S(OCT_X[2] - EX + 100), S(OCT_Y - EY + 62)], radius=S(12), fill=(0, 0, 0, 110))
    for (fx, fy), (lxx, lyy), nm in zip(FS, LED, ["ENGAGE", "LATCH"]):
        shadow_text(d, (S(lxx - EX + 20), S(lyy - EY + 66)), nm, font("Bold", S(24)), off=S(1))
        cxl, cyl = S(lxx - EX + 20), S(lyy - EY + 20)
        d.ellipse([cxl - S(24), cyl - S(24), cxl + S(24), cyl + S(24)], fill=(180, 182, 188, 255), outline=(60, 60, 66, 255), width=S(2))
        d.ellipse([cxl - S(19), cyl - S(19), cxl + S(19), cyl + S(19)], fill=(40, 38, 40, 255))
        d.regular_polygon((S(fx - EX + 60), S(fy - EY + 60), S(58)), 6, fill=(0, 0, 0, 90))
    shadow_text(d, (S(EW - 98), S(EH - 82)), "SERIES 9", font("Black", S(32)), off=S(2))
    shadow_text(d, (S(EW - 98), S(EH - 50)), "ECHOSCAPE", font("Bold", S(22)), off=S(1))
    return img.resize((EW, EH), Image.LANCZOS)

def badge(e):
    bw, bh = BADGE[2], BADGE[3]
    img = Image.new("RGBA", (bw * SS, bh * SS), (0, 0, 0, 0)); d = ImageDraw.Draw(img, "RGBA")
    S = lambda v: v * SS
    nm = ENGINES[e].upper()
    f = font("Black", S(34))
    while f.getlength(nm) > S(bw - 6): f = font("Black", f.size - 2)
    shadow_text(d, (S(bw / 2), S(26)), nm, f, off=S(2))
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0)); icon(ImageDraw.Draw(sh), e, S(bw / 2) + S(2), S(118) + S(2), S(120), (0, 0, 0))
    sh.putalpha(sh.split()[3].point(lambda v: v * 150 // 255))
    img.alpha_composite(sh)
    icon(d, e, S(bw / 2), S(118), S(120), CREAM)
    shadow_text(d, (S(bw / 2), S(198)), "ENGINE %d" % (e + 1), font("Bold", S(22)), off=S(1))
    return img.resize((bw, bh), Image.LANCZOS)

def sublabel(s):
    img = Image.new("RGBA", (SUBW * SS, 28 * SS), (0, 0, 0, 0)); d = ImageDraw.Draw(img, "RGBA")
    shadow_text(d, (SUBW * SS / 2, 14 * SS), s, font("Bold", 22 * SS), off=SS)
    return img.resize((SUBW, 28), Image.LANCZOS)

# ---------------------------------------------------------------- pedalboard background
def jack(d, x, y, flip=False):
    d.rounded_rectangle([x - 18, y - 14, x + 18, y + 14], radius=4, fill=(150, 152, 158, 255), outline=(60, 60, 64, 255), width=2)
    d.ellipse([x - 9, y - 9, x + 9, y + 9], fill=(30, 30, 34, 255))

def cable(img, pts, col=(26, 26, 30), hi=(90, 90, 100), w=16):
    lay = Image.new("RGBA", img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    curve = []
    (x0, y0), (x1, y1), (x2, y2), (x3, y3) = pts
    for i in range(80):
        t = i / 79
        a = (1 - t) ** 3; b = 3 * (1 - t) ** 2 * t; c = 3 * (1 - t) * t * t; e = t ** 3
        curve.append((a * x0 + b * x1 + c * x2 + e * x3, a * y0 + b * y1 + c * y2 + e * y3))
    d.line(curve, fill=(0, 0, 0, 150), width=w + 6, joint="curve")
    img.alpha_composite(lay.filter(ImageFilter.GaussianBlur(5)))
    lay = Image.new("RGBA", img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    d.line(curve, fill=col + (255,), width=w, joint="curve")
    d.line([(x, y - w * 0.22) for x, y in curve], fill=hi + (120,), width=max(2, w // 5), joint="curve")
    img.alpha_composite(lay)

def side_panel(img, box, title):
    x, y, w, h = box
    lay = Image.new("RGBA", img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    d.rounded_rectangle([x + 4, y + 8, x + w + 4, y + h + 6], radius=22, fill=(0, 0, 0, 160))
    img.alpha_composite(lay.filter(ImageFilter.GaussianBlur(8)))
    p = Image.new("RGBA", img.size, (0, 0, 0, 0)); pd = ImageDraw.Draw(p)
    pd.rounded_rectangle([x, y, x + w, y + h], radius=22, fill=PANEL + (255,))
    p = grain(p, 6, seed=x)
    img.alpha_composite(p)
    d = ImageDraw.Draw(img, "RGBA")
    d.rounded_rectangle([x, y, x + w, y + h], radius=22, outline=(70, 68, 74, 255), width=2)
    for (sx, sy) in [(x + 18, y + 18), (x + w - 18, y + 18), (x + 18, y + h - 18), (x + w - 18, y + h - 18)]:
        screw(d, sx, sy, 7)
    text(d, (x + w / 2, y + 26), title, font("Black", 24), CREAM + (255,))

def bg_pedal():
    W, H = 1280, 628
    img = Image.new("RGBA", (W, H), BOARD + (255,))
    # pedalboard rails
    d = ImageDraw.Draw(img, "RGBA")
    for y in range(0, H, 6):
        d.line([(0, y), (W, y)], fill=(255, 255, 255, 5))
    for y in (120, 500):
        d.rectangle([0, y, W, y + 34], fill=(28, 27, 31, 255))
        d.line([(0, y), (W, y)], fill=(60, 58, 64, 255), width=2)
    img = grain(img, 7, seed=2)
    side_panel(img, LP, "TRACKING")
    side_panel(img, RP, "MODEL")
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([EX + 12, EY + 16, EX + EW - 4, EY + EH - 2], radius=40, fill=(0, 0, 0, 190))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10)))
    d = ImageDraw.Draw(img, "RGBA")
    x0 = LP[0] + 16
    window(d, (x0, 46, 194, 284), 10)
    text(d, (x0 + 14, 309), "IN", font("Bold", 22), (220, 214, 200, 255), anchor="lm")
    text(d, (RP[0] + RP[2] / 2, 214), "8 ENGINES", font("Bold", 22), (220, 214, 200, 255))
    text(d, (RP[0] + RP[2] / 2, 242), "x 9 VOICES", font("Bold", 22), (220, 214, 200, 255))
    text(d, (RP[0] + RP[2] / 2, 288), "POLY · NO MIDI", font("SemiBold", 22), (200, 196, 186, 255))
    return img

def bg_trim():
    W, H = 1280, 628
    img = Image.new("RGBA", (W, H), (10, 52, 34, 255))
    img = grain(img, 10, seed=7)
    d = ImageDraw.Draw(img, "RGBA")
    rnd = random.Random(4)
    # copper traces
    for _ in range(70):
        x, y = rnd.randint(0, W), rnd.randint(0, H)
        pts = [(x, y)]
        for _ in range(rnd.randint(2, 5)):
            if rnd.random() < 0.5: x += rnd.choice([-1, 1]) * rnd.randint(30, 160)
            else: y += rnd.choice([-1, 1]) * rnd.randint(20, 120)
            pts.append((x, y))
        d.line(pts, fill=(40, 120, 76, 200), width=rnd.choice([2, 3, 4]))
        d.ellipse([pts[-1][0] - 5, pts[-1][1] - 5, pts[-1][0] + 5, pts[-1][1] + 5], fill=(200, 170, 90, 255), outline=(120, 100, 50, 255))
    # chips
    for (x, y, w, h) in [(860, 30, 150, 64), (1050, 34, 120, 56), (40, 32, 110, 52)]:
        d.rounded_rectangle([x, y, x + w, y + h], radius=4, fill=(24, 24, 26, 255))
        for i in range(8):
            px = x + 8 + i * (w - 16) / 7
            d.rectangle([px - 3, y - 8, px + 3, y], fill=(190, 190, 196, 255)); d.rectangle([px - 3, y + h, px + 3, y + h + 8], fill=(190, 190, 196, 255))
        d.ellipse([x + 6, y + 6, x + 14, y + 14], fill=(60, 60, 64, 255))
    # silkscreen header
    text(d, (180, 70), "", font("Bold", 22), CREAM)
    text(d, (640, 48), "SERIES 9  ·  INSIDE THE PEDAL", font("Black", 34), (240, 240, 230, 255))
    text(d, (640, 92), "TRIMPOTS: input, feel, voice and output", font("SemiBold", 24), (220, 232, 220, 255))
    text(d, (640, 126), "ECHOSCAPE  ·  REV. A", font("Bold", 22), (200, 220, 205, 255))
    names = ["INPUT", "FEEL", "VOICE", "OUTPUT"]
    for c in range(4):
        x = 14 + c * 316
        d.rounded_rectangle([x, 166, x + 304, 618], radius=14, outline=(230, 236, 226, 200), width=2)
        tw = font("Black", 22).getlength(names[c]) + 24
        d.rectangle([x + 20, 154, x + 20 + tw, 178], fill=(10, 52, 34, 255))
        text(d, (x + 32, 166), names[c], font("Black", 22), (240, 240, 230, 255), anchor="lm")
    return img

# ---------------------------------------------------------------- controls
def pedal_knob_strip(size=112, frames=64):
    S = size * SS
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    base = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(base)
    c = S / 2
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 0)); ImageDraw.Draw(sh).ellipse([c - S * 0.44, c - S * 0.4, c + S * 0.48, c + S * 0.5], fill=(0, 0, 0, 170))
    base.alpha_composite(sh.filter(ImageFilter.GaussianBlur(S * 0.04)))
    # chrome skirt
    for i in range(40):
        r = S * 0.45 - i * S * 0.002
        t = i / 39
        d.ellipse([c - r, c - r, c + r, c + r], fill=mix((120, 122, 128), (230, 232, 238), t) + (255,))
    # knurled black cap
    r = S * 0.34
    d.ellipse([c - r, c - r, c + r, c + r], fill=(26, 25, 28, 255))
    for k in range(48):
        a = k * 2 * math.pi / 48
        d.line([(c + math.cos(a) * r * 0.86, c + math.sin(a) * r * 0.86), (c + math.cos(a) * r, c + math.sin(a) * r)], fill=(70, 68, 74, 255), width=SS)
    r2 = S * 0.27
    d.ellipse([c - r2, c - r2, c + r2, c + r2], fill=(36, 35, 38, 255))
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0)); ImageDraw.Draw(hl).ellipse([c - r2 * 0.8, c - r2 * 0.95, c + r2 * 0.2, c - r2 * 0.1], fill=(255, 255, 255, 28))
    base.alpha_composite(hl.filter(ImageFilter.GaussianBlur(S * 0.02)))
    for f in range(frames):
        t = f / (frames - 1)
        img = base.copy(); dd = ImageDraw.Draw(img)
        a = math.radians(135 + 270 * t)
        dd.line([(c + math.cos(a) * S * 0.08, c + math.sin(a) * S * 0.08), (c + math.cos(a) * S * 0.33, c + math.sin(a) * S * 0.33)], fill=CREAM + (255,), width=int(S * 0.05))
        strip.paste(img.resize((size, size), Image.LANCZOS), (0, f * size))
    return strip

def small_knob_strip(size=56, frames=64, color=AMBER, trimpot=False):
    S = size * SS
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for f in range(frames):
        t = f / (frames - 1)
        img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        c = S / 2; R = S * 0.45
        d.arc([c - R, c - R, c + R, c + R], 135, 405, fill=(60, 58, 64, 255), width=int(S * 0.08))
        if t > 0.005:
            arc = Image.new("RGBA", (S, S), (0, 0, 0, 0))
            ImageDraw.Draw(arc).arc([c - R, c - R, c + R, c + R], 135, 135 + 270 * t, fill=color + (255,), width=int(S * 0.08))
            img.alpha_composite(arc.filter(ImageFilter.GaussianBlur(S * 0.03))); img.alpha_composite(arc)
        r = S * 0.32
        if trimpot:
            d.ellipse([c - r, c - r, c + r, c + r], fill=(40, 90, 200, 255), outline=(20, 40, 110, 255), width=SS * 2)
            a = math.radians(135 + 270 * t)
            for off in (0,):
                d.line([(c - math.cos(a) * r * 0.75, c - math.sin(a) * r * 0.75), (c + math.cos(a) * r * 0.75, c + math.sin(a) * r * 0.75)], fill=(235, 240, 250, 255), width=int(S * 0.07))
        else:
            d.ellipse([c - r, c - r, c + r, c + r], fill=(24, 23, 26, 255), outline=(110, 108, 116, 255), width=SS * 2)
            a = math.radians(135 + 270 * t)
            d.line([(c + math.cos(a) * S * 0.06, c + math.sin(a) * S * 0.06), (c + math.cos(a) * S * 0.29, c + math.sin(a) * S * 0.29)], fill=CREAM + (255,), width=int(S * 0.06))
        strip.paste(img.resize((size, size), Image.LANCZOS), (0, f * size))
    return strip

def voice_strip(size=196, frames=9):
    """9-position rotary: black dial plate printed 1..9, cream chicken-head pointer."""
    S = size * SS
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    base = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(base)
    c = S / 2
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 0)); ImageDraw.Draw(sh).ellipse([c - S * 0.47, c - S * 0.44, c + S * 0.5, c + S * 0.5], fill=(0, 0, 0, 150))
    base.alpha_composite(sh.filter(ImageFilter.GaussianBlur(S * 0.03)))
    d.ellipse([c - S * 0.48, c - S * 0.48, c + S * 0.48, c + S * 0.48], fill=(16, 15, 18, 255), outline=(120, 118, 124, 255), width=SS * 2)
    angs = [135 + 270 * i / 8 for i in range(9)]
    for i, ang in enumerate(angs):
        a = math.radians(ang)
        text(d, (c + math.cos(a) * S * 0.39, c + math.sin(a) * S * 0.39), str(i + 1), font("Bold", S * 0.13), CREAM + (255,))
    # knob body
    for i in range(24):
        r = S * 0.27 - i * S * 0.002
        d.ellipse([c - r, c - r, c + r, c + r], fill=mix((110, 112, 118), (210, 212, 218), i / 23) + (255,))
    r = S * 0.21
    d.ellipse([c - r, c - r, c + r, c + r], fill=(28, 27, 30, 255))
    for f in range(frames):
        img = base.copy(); dd = ImageDraw.Draw(img)
        a = math.radians(angs[f])
        ca, sa = math.cos(a), math.sin(a)
        # chicken-head pointer
        tip = (c + ca * S * 0.31, c + sa * S * 0.31)
        back = (c - ca * S * 0.17, c - sa * S * 0.17)
        px, py = -sa, ca
        poly = [tip, (c + px * S * 0.07, c + py * S * 0.07), (back[0] + px * S * 0.11, back[1] + py * S * 0.11),
                (back[0] - px * S * 0.11, back[1] - py * S * 0.11), (c - px * S * 0.07, c - py * S * 0.07)]
        dd.polygon(poly, fill=(240, 230, 208, 255), outline=(120, 110, 96, 255))
        dd.line([(c, c), tip], fill=(30, 28, 30, 255), width=int(S * 0.018))
        dd.ellipse([tip[0] - S * 0.02, tip[1] - S * 0.02, tip[0] + S * 0.02, tip[1] + S * 0.02], fill=(220, 40, 40, 255))
        strip.paste(img.resize((size, size), Image.LANCZOS), (0, f * size))
    return strip

def footswitch(on, size=120):
    S = size * SS
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    c = S / 2
    d.regular_polygon((c, c, S * 0.36), 6, fill=(150, 152, 158, 255), outline=(70, 70, 76, 255))
    d.regular_polygon((c, c, S * 0.3), 6, fill=(190, 192, 198, 255))
    r = S * (0.22 if on else 0.25)
    for i in range(20):
        rr = r - i * S * 0.003
        d.ellipse([c - rr, c - rr + (S * 0.01 if on else 0), c + rr, c + rr + (S * 0.01 if on else 0)], fill=mix((110, 112, 118) if on else (150, 152, 160), (225, 227, 234) if not on else (180, 182, 190), i / 19) + (255,))
    if on:
        ring = Image.new("RGBA", (S, S), (0, 0, 0, 0)); ImageDraw.Draw(ring).ellipse([c - S * 0.4, c - S * 0.4, c + S * 0.4, c + S * 0.4], outline=AMBER + (160,), width=int(S * 0.03))
        img.alpha_composite(glow(ring, S * 0.03, 1.4)); img.alpha_composite(ring)
    return img.resize((size, size), Image.LANCZOS)

def led_strip(color, size=40):
    S = size * SS
    strip = Image.new("RGBA", (size, size * 2), (0, 0, 0, 0))
    for f in range(2):
        img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = S / 2
        if f:
            g = Image.new("RGBA", (S, S), (0, 0, 0, 0)); ImageDraw.Draw(g).ellipse([c - S * 0.45, c - S * 0.45, c + S * 0.45, c + S * 0.45], fill=color + (120,))
            img.alpha_composite(g.filter(ImageFilter.GaussianBlur(S * 0.12)))
            d.ellipse([c - S * 0.3, c - S * 0.3, c + S * 0.3, c + S * 0.3], fill=mix(color, (255, 255, 255), 0.3) + (255,))
            d.ellipse([c - S * 0.12, c - S * 0.18, c + S * 0.02, c - S * 0.06], fill=(255, 255, 255, 200))
        else:
            d.ellipse([c - S * 0.3, c - S * 0.3, c + S * 0.3, c + S * 0.3], fill=mix(color, (0, 0, 0), 0.75) + (255,))
            d.ellipse([c - S * 0.12, c - S * 0.18, c + S * 0.02, c - S * 0.06], fill=(255, 255, 255, 60))
        strip.paste(img.resize((size, size), Image.LANCZOS), (0, f * size))
    return strip

def ladder_strip(w=178, h=14, frames=10):
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for f in range(frames):
        t = f / (frames - 1)
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        d.rounded_rectangle([0, 1, w - 1, h - 2], radius=3, fill=(46, 30, 12, 255))
        if t > 0:
            lit = int((w - 2) * t)
            core = Image.new("RGBA", (w, h), (0, 0, 0, 0)); cd = ImageDraw.Draw(core)
            cd.rounded_rectangle([1, 2, max(4, lit), h - 3], radius=3, fill=mix((255, 120, 20), (255, 226, 150), t) + (255,))
            img.alpha_composite(glow(core, 2, 1.3)); img.alpha_composite(core)
        strip.paste(img, (0, f * h))
    return strip

def oct_button(label, on, w=92, h=56):
    S = SS
    img = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    box = [2 * S, 2 * S, (w - 2) * S, (h - 2) * S]
    if on:
        d.rounded_rectangle(box, radius=10 * S, fill=(250, 238, 212, 255), outline=(255, 255, 255, 255), width=2 * S)
        text(d, (w * S / 2, h * S / 2), label, font("Black", 28 * S), (30, 26, 24, 255))
    else:
        d.rounded_rectangle(box, radius=10 * S, fill=(24, 23, 26, 255), outline=(110, 106, 112, 255), width=2 * S)
        text(d, (w * S / 2, h * S / 2), label, font("Bold", 28 * S), (210, 204, 194, 255))
    return img.resize((w, h), Image.LANCZOS)

# ---------------------------------------------------------------- JSON with ordered/duplicate keys (as in Capsule)
class O:
    def __init__(self, *pairs): self.pairs = list(pairs)

def dumps(v, ind=0):
    sp_ = "  " * ind
    if isinstance(v, O):
        if not v.pairs: return "{}"
        inner = ",\n".join("%s  %s: %s" % (sp_, json.dumps(k), dumps(x, ind + 1)) for k, x in v.pairs)
        return "{\n%s\n%s}" % (inner, sp_)
    if isinstance(v, list):
        if not v: return "[]"
        if all(not isinstance(x, (O, list)) for x in v): return "[" + ", ".join(dumps(x) for x in v) + "]"
        return "[\n" + ",\n".join(sp_ + "  " + dumps(x, ind + 1) for x in v) + "\n" + sp_ + "]"
    if isinstance(v, float): return repr(v)
    return json.dumps(v)

def bg_data(colour="0", image=""):
    return O(("version", 1), ("focussed", O(("version", 1), ("colour", colour), ("image", image))),
             ("unfocussed", O(("version", 1), ("colour", colour), ("image", image))))

def bounds(rect, focus="No", show="Show", when="Always"):
    return O(("version", 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", show),
             ("whenVisible", when), ("boundsType", "Absolute"), ("bounds", rect))

def entry(name, typ, data, rect, remap=None, focus="No", show="Show", when="Always"):
    return O(("version", 2),
             ("componentData", O(("version", 1), ("name", name), ("type", typ), ("data", data))),
             ("handle remapping", O(("version", 1), ("map", [O(("key", k), ("value", v)) for k, v in (remap or [])]))),
             ("bounds", bounds(rect, focus, show, when)))

def comp(children, actions=None, bg=None, ignore=False):
    return O(("version", 2), ("actions", actions or []), ("backgroundData", bg or bg_data()),
             ("ignoreMousePresses", ignore), ("disableCoarseDataWheel", False), ("componentsData", children))

def action(on, handler, handle="Data", extra=""):
    return O(("version", 1), ("onAction", on), ("handler", handler), ("handleName", handle), ("additionalData", extra))

def tstyle(size, colour, just="left verticallyCentred", style="Bold", case="Original"):
    return O(("version", 1), ("font", O(("version", 1), ("name", "Titillium Web"), ("style", style), ("height", float(size)))),
             ("colour", colour), ("justification", just), ("case", case))

def label(kind, size, colour, just="left verticallyCentred", text=None, handle="Data", style="Bold", case="Original"):
    pairs = [("version", 1), ("textStyle", tstyle(size, colour, just, style, case)), ("type", kind), ("handleName", handle)]
    if kind == "Text": pairs.append(("text", text))
    return O(*pairs)

def image(img):
    return O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", img))

def film(img, frames, handle, animated=False):
    p = [("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", img), ("numFrames", frames), ("handleName", handle)]
    if animated: p.append(("animated", True))
    return O(*p)

FOCUS = O(("version", 1), ("backgroundColour", "1affb02e"), ("outlineColour", hexc(AMBER)), ("backgroundInset", 2.0), ("outlineThickness", 2.0))
STD_ACTIONS = lambda overlay: [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", "Data", overlay),
                               action("Enter Pressed", "Show Overlay", "Data", overlay)]

def knob_entry(strip, frames, rect):
    return entry("knob", "Knob", O(("version", 4), ("knobType", "FilmStrip"), ("filmStrip", strip), ("numFrames", frames),
                                   ("invert", False), ("dragOrientation", "Vertical"), ("handleName", "Data")), rect)

def pedal_knob_comp():
    """Pedal knob 112 px with the value in the dark window below (name is silkscreened on the box)."""
    W, H = 176, 196
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (W, H), when="WhenFocussed"),
            knob_entry("knob_pedal.png", 64, "32 4 112 112"),
            entry("value", "Label", label("Value", 24, hexc(CREAM), "horizontallyCentred verticallyCentred", style="SemiBold"), "6 158 164 36")]
    return comp(kids, STD_ACTIONS("knob overlay"))

def side_knob_comp(strip="knob_side.png", w=212, h=68):
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (w, h), when="WhenFocussed"),
            knob_entry(strip, 64, "4 6 56 56"),
            entry("name", "Label", label("Name", 22, hexc(GREY, 255), case="Upper Case"), "68 2 %d 30" % (w - 72)),
            entry("value", "Label", label("Value", 24, hexc(CREAM), style="SemiBold"), "68 32 %d 32" % (w - 72))]
    return comp(kids, STD_ACTIONS("knob overlay"))

def trim_knob_comp(w=296, h=108):
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (w, h), when="WhenFocussed"),
            knob_entry("knob_trim.png", 64, "8 18 72 72"),
            entry("name", "Label", label("Name", 22, hexc((214, 230, 214)), case="Upper Case"), "92 18 %d 30" % (w - 100)),
            entry("value", "Label", label("Value", 26, hexc((255, 255, 246)), style="SemiBold"), "92 52 %d 36" % (w - 100))]
    return comp(kids, STD_ACTIONS("knob overlay"))

def trim_menu_comp(w=296, h=108):
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (w, h), when="WhenFocussed"),
            knob_entry("knob_trim.png", 64, "8 18 72 72"),
            entry("name", "Label", label("Name", 22, hexc((214, 230, 214)), case="Upper Case"), "92 18 %d 30" % (w - 100)),
            entry("value", "Label", label("Value", 26, hexc((255, 255, 246)), style="SemiBold"), "92 52 %d 36" % (w - 100))]
    return comp(kids, STD_ACTIONS("menu overlay"))

def browse_comp(w=196, h=130, overlay="menu overlay"):
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (w, h), when="WhenFocussed"),
            entry("name", "Label", label("Name", 22, hexc(GREY, 255), case="Upper Case"), "12 8 %d 28" % (w - 24)),
            entry("val", "Knob", O(("version", 4), ("knobType", "ValueSlider"),
                                   ("textStyle", tstyle(32, hexc(CREAM), "left verticallyCentred", "Bold")),
                                   ("dragOrientation", "Vertical"), ("handleName", "Data")), "12 40 %d 48" % (w - 24)),
            entry("hint", "Label", label("Text", 22, hexc((196, 190, 180)), text="drag · double-tap"), "12 92 %d 30" % (w - 24))]
    return comp(kids, STD_ACTIONS(overlay))

def voice_comp(size=196):
    kids = [entry("focus", "Focus", FOCUS, "0 0 %d %d" % (size, size), when="WhenFocussed"),
            knob_entry("voice_dial.png", 9, "0 0 %d %d" % (size, size))]
    return comp(kids, STD_ACTIONS("knob overlay"))

def overlay_knob():
    data = O(("version", 2), ("version", 1),
             ("actions", [O(("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"), ("handleName", "Focus Lost"), ("additionalData", ""))]),
             ("overlayType", "Knob With Header"), ("scaleType", "Linear"), ("polarityType", "Unipolar"),
             ("showMinusSign", True), ("handleName", "Data"))
    return comp([entry("overlay", "KnobOverlay", data, "0 0 1280 800", focus="Yes")], ignore=True)

def overlay_menu():
    data = O(("version", 1), ("version", 1),
             ("actions", [O(("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"), ("handleName", "Focus Lost"), ("additionalData", ""))]),
             ("withNumbers", False), ("handleName", "Data"))
    return comp([entry("overlay", "MenuOverlay", data, "0 0 1280 800", focus="Yes")], ignore=True)

def P(i): return "Parameter %d" % i

def ref(name, comp_name, rect, param):
    return entry(name, comp_name, O(("version", 1), ("handleName", "Data")), rect, remap=[("Data", P(param))], focus="Yes", show="Hide")

def toggle_button(name, on_img, off_img, rect, param, bid=1, n=1):
    return entry(name, "Button", O(("version", 2), ("onImage", on_img), ("offImage", off_img), ("buttonId", bid),
                                   ("numButtonsInGroup", n), ("handleName", P(param)), ("gestureBehaviour", "Instant")), rect, focus="Yes")

# ---------------------------------------------------------------- pages
SIDE_Y = [344, 414, 484, 554]

def pedal_page():
    kids = [entry("bg", "Image", image("bg_pedal.png"), "0 0 1280 628"),
            entry("body", "Image", film("enc_body.png", 8, P(P_ENGINE)), "%d %d %d %d" % (EX, EY, EW, EH)),
            entry("overlay", "Image", image("enc_overlay.png"), "%d %d %d %d" % (EX, EY, EW, EH)),
            entry("badge", "Image", film("enc_badge.png", 8, P(P_ENGINE)), "%d %d %d %d" % BADGE),
            entry("modfn", "Image", film("sub_mod.png", 8, P(P_ENGINE)), "%d %d %d 28" % (KNOB_CX[2] - SUBW // 2, 18, SUBW)),
            entry("ctrlfn", "Image", film("sub_ctrl.png", 8, P(P_ENGINE)), "%d %d %d 28" % (KNOB_CX[3] - SUBW // 2, 18, SUBW))]
    a = kids.append
    # left panel: LED ladder (band 1 = bottom) + input trims
    for b in range(16):
        a(entry("led%d" % b, "Image", film("ladder.png", 10, P(P_LED0 + b)), "%d %d 178 14" % (LP[0] + 24, 54 + (15 - b) * 15)))
    a(entry("inlvl", "Image", film("ladder_in.png", 10, P(P_INLEVEL)), "%d 302 142 14" % (LP[0] + 60)))
    for k, prm in enumerate([P_SENS, P_GATE, P_FOCUS, P_TONE]):
        a(ref("side%d" % k, "sideKnob", "%d %d 212 68" % (LP[0] + 8, SIDE_Y[k]), prm))
    # pedal knobs
    for i, (cx, prm) in enumerate(zip(KNOB_CX, [P_EFFECT, P_DRY, P_MOD, P_CTRL])):
        a(ref("pk%d" % i, "pedalKnob", "%d %d 176 196" % (cx - 88, KNOB_Y - 4), prm))
    # voice selector + name
    vx, vy, vs = VOICE
    a(ref("voice", "voiceDial", "%d %d %d %d" % (vx, vy, vs, vs), P_VOICE))
    nx, ny, nw, nh = VNAME
    a(entry("vname", "Label", label("Value", 26, hexc(CREAM), "horizontallyCentred verticallyCentred", handle=P(P_VOICE), style="SemiBold"),
            "%d %d %d %d" % (nx + 4, ny + 2, nw - 8, nh - 4)))
    # octave radio buttons
    for k, lab in enumerate(["-1", "0", "+1"]):
        a(toggle_button("oct%d" % k, "oct_%d_on.png" % k, "oct_%d_off.png" % k, "%d %d 92 56" % (OCT_X[k], OCT_Y), P_OCTAVE, bid=k, n=3))
    # LEDs (drawn before the footswitches, never under them)
    a(entry("led_engage", "Image", film("led_red.png", 2, P(P_ENGAGE)), "%d %d 40 40" % LED[0]))
    a(entry("led_latch", "Image", film("led_amber.png", 2, P(P_LATCH)), "%d %d 40 40" % LED[1]))
    a(toggle_button("fs_engage", "fs_on.png", "fs_off.png", "%d %d 120 120" % FS[0], P_ENGAGE))
    a(toggle_button("fs_latch", "fs_on.png", "fs_off.png", "%d %d 120 120" % FS[1], P_LATCH))
    # right panel
    a(ref("engine", "engineBrowse", "%d 44 212 130" % (RP[0] + 7), P_ENGINE))
    for k, prm in enumerate([P_REVERB, P_WIDTH, P_MASTER]):
        a(ref("rs%d" % k, "sideKnob", "%d %d 212 68" % (RP[0] + 7, SIDE_Y[k + 1]), prm))
    a(entry("rshint", "Label", label("Text", 22, hexc((200, 196, 186)), "horizontallyCentred verticallyCentred", text="more on TRIM"),
            "%d 330 212 30" % (RP[0] + 7), remap=[("Data", P(P_MASTER))]))
    return comp(kids, bg=bg_data(hexc(BOARD)))

TRIM_COLS = [[P_SENS, P_GATE, P_FOCUS, P_OCTAVE], [P_ATTACK, P_RELEASE, P_TONE, P_BRIGHT],
             [P_MOD, P_CTRL, P_ENGINE, P_VOICE], [P_EFFECT, P_DRY, P_REVERB, P_WIDTH]]

def trim_page():
    kids = [entry("bg", "Image", image("bg_trim.png"), "0 0 1280 628")]
    menu = {P_OCTAVE, P_ENGINE, P_VOICE}
    for c, col in enumerate(TRIM_COLS):
        for r, prm in enumerate(col):
            kids.append(ref("t%d_%d" % (c, r), "trimMenu" if prm in menu else "trimKnob", "%d %d 296 108" % (18 + c * 316, 180 + r * 108), prm))
    return comp(kids, bg=bg_data(hexc((10, 52, 34))))

# ---------------------------------------------------------------- Q-Links
def qmap(cols):
    q = {}
    for c in range(4):
        for r in range(4):
            q["Q-Link %d" % (13 + c - 4 * r)] = cols[c][r]
    return O(*[("Q-Link %d" % n, q["Q-Link %d" % n]) for n in range(1, 17)])

PEDAL_COLS = [[P_SENS, P_GATE, P_FOCUS, P_TONE], [P_EFFECT, P_DRY, P_MOD, P_CTRL],
              [P_VOICE, P_OCTAVE, P_ENGAGE, P_LATCH], [P_ENGINE, P_REVERB, P_WIDTH, P_MASTER]]

def qrects():
    pad = 5
    def box(rs):
        x0 = min(r[0] for r in rs) - pad; y0 = min(r[1] for r in rs) - pad
        x1 = max(r[0] + r[2] for r in rs) + pad; y1 = min(628, max(r[1] + r[3] for r in rs) + pad)
        return "%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0)
    left = [(LP[0] + 8, y, 212, 68) for y in SIDE_Y]
    knobs = [(cx - 88, KNOB_Y - 4, 176, 196) for cx in KNOB_CX] + [(KNOB_CX[k] - SUBW // 2, 18, SUBW, 28) for k in (2, 3)]
    vx, vy, vs = VOICE
    mid = [BADGE, (vx, vy, vs, vs)] + [(x, OCT_Y, 92, 56) for x in OCT_X] + [(fx, fy, 120, 120) for fx, fy in FS]
    right = [(RP[0] + 7, 44, 212, 130)] + [(RP[0] + 7, y, 212, 68) for y in SIDE_Y[1:]]
    return [box(left), box(knobs), box(mid), box(right)]

def main():
    # ---- artwork
    save(bg_pedal().convert("RGB"), "bg_pedal.png")
    save(bg_trim().convert("RGB"), "bg_trim.png")
    bw, bh = EW // BODY_SCALE, EH // BODY_SCALE
    strip = Image.new("RGBA", (bw, bh * 8), (0, 0, 0, 0))
    for e in range(8): strip.paste(enclosure_body(e), (0, e * bh))
    save(strip, "enc_body.png")
    save(enclosure_overlay(), "enc_overlay.png")
    strip = Image.new("RGBA", (BADGE[2], BADGE[3] * 8), (0, 0, 0, 0))
    for e in range(8): strip.paste(badge(e), (0, e * BADGE[3]))
    save(strip, "enc_badge.png")
    for nm, names in (("sub_mod.png", MODNAME), ("sub_ctrl.png", CTRLNAME)):
        strip = Image.new("RGBA", (SUBW, 28 * 8), (0, 0, 0, 0))
        for e in range(8): strip.paste(sublabel(names[e]), (0, e * 28))
        save(strip, nm)
    save(pedal_knob_strip(), "knob_pedal.png")
    save(small_knob_strip(56, 64, AMBER), "knob_side.png")
    save(small_knob_strip(72, 64, (255, 236, 150), trimpot=True), "knob_trim.png")
    save(voice_strip(), "voice_dial.png")
    save(footswitch(True), "fs_on.png"); save(footswitch(False), "fs_off.png")
    save(led_strip((255, 40, 40)), "led_red.png"); save(led_strip((255, 170, 30)), "led_amber.png")
    save(ladder_strip(), "ladder.png"); save(ladder_strip(142, 14), "ladder_in.png")
    for k, lab in enumerate(["-1", "0", "+1"]):
        save(oct_button(lab, True), "oct_%d_on.png" % k); save(oct_button(lab, False), "oct_%d_off.png" % k)

    # ---- components
    defs = [("knob overlay", overlay_knob()), ("menu overlay", overlay_menu()),
            ("pedalKnob", pedal_knob_comp()), ("sideKnob", side_knob_comp()),
            ("trimKnob", trim_knob_comp()), ("trimMenu", trim_menu_comp()),
            ("engineBrowse", browse_comp()), ("voiceDial", voice_comp())]

    tabs = [O(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
              ("componentDefinition", pedal_page()),
              ("qlinkBoundsData", qrects())),
            O(("version", 1), ("tabName", "TRIM"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
              ("componentDefinition", trim_page()),
              ("qlinkBoundsData", ["%d 172 304 446" % (14 + c * 316) for c in range(4)]))]

    repl = [O(("key", P(P_ENGINE)), ("value", ENGINES)),
            O(("key", P(P_OCTAVE)), ("value", ["-1 Oct", "Normal", "+1 Oct"])),
            O(("key", P(P_ENGAGE)), ("value", ["Bypass", "On"])),
            O(("key", P(P_LATCH)), ("value", ["Off", "Hold"]))]

    tui = O(("pageData", O(("version", 1),
        ("componentDefinitions", O(("version", 2), ("importFiles", []),
                                   ("localComponentDefinitions", [O(("key", k), ("value", v)) for k, v in defs]))),
        ("replacementStrings", repl),
        ("info", O(("version", 1), ("type", "CompleteDescription"))),
        ("tabs", tabs))))
    with open(os.path.join(OUT, "TUI.json"), "w") as f: f.write(dumps(tui) + "\n")

    maps = [O(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(PEDAL_COLS))),
            O(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(TRIM_COLS)))]
    prog = PEDAL_COLS[1] + PEDAL_COLS[2] + PEDAL_COLS[3] + PEDAL_COLS[0]
    ql = O(("version", 4), ("info", O(("version", 1), ("type", "CompleteDescription"))),
           ("Screen Mode Q-Links", O(("version", 4), ("map", maps))),
           ("Program Mode Q-Links", O(*[("Q-Link %d" % (n + 1), prog[n]) for n in range(16)])))
    with open(os.path.join(OUT, "Q-Links.json"), "w") as f: f.write(dumps(ql) + "\n")
    print("skin written to", os.path.normpath(OUT))

if __name__ == "__main__":
    main()
