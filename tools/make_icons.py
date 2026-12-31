#!/usr/bin/env python3
"""Dibuja los iconos propios del mod (blancos, 96x96). Uso: python3 tools/make_icons.py"""
import math, os
from PIL import Image, ImageDraw
S = 4; N = 96 * S; W = (255, 255, 255, 255); D = (255, 255, 255, 110)
OUT = os.path.join(os.path.dirname(__file__), "..", "resources")
def new():
    im = Image.new("RGBA", (N, N)); return im, ImageDraw.Draw(im)
def p(*v): return [(x * S, y * S) for x, y in v]
def line(d, pts, w=8, c=W, close=False):
    q = p(*pts); q = q + q[:1] if close else q
    d.line(q, fill=c, width=w * S)
    for x, y in q: d.ellipse([x - w*S/2, y - w*S/2, x + w*S/2, y + w*S/2], fill=c)
def poly(d, pts, c=W): d.polygon(p(*pts), fill=c)
def ell(d, x, y, r, w=0, c=W, ry=None):
    ry = ry or r; b = [(x-r)*S, (y-ry)*S, (x+r)*S, (y+ry)*S]
    d.ellipse(b, outline=c, width=w*S) if w else d.ellipse(b, fill=c)
def rect(d, a, b, x, y, w=0, c=W, r=6):
    d.rounded_rectangle([a*S, b*S, x*S, y*S], r*S, outline=c if w else None, fill=None if w else c, width=max(1, w)*S)
def arc(d, x, y, r, a, b, w=8, c=W): d.arc([(x-r)*S, (y-r)*S, (x+r)*S, (y+r)*S], a, b, fill=c, width=w*S)
def dash(d, pts, w=6, n=7):
    for i in range(len(pts)):
        a, b = pts[i], pts[(i+1) % len(pts)]; L = math.dist(a, b); k = max(1, round(L/14))
        for j in range(k):
            t, u = j/k, (j+.55)/k
            line(d, [(a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t), (a[0]+(b[0]-a[0])*u, a[1]+(b[1]-a[1])*u)], w)
def star(d, x, y, r, c=W): poly(d, [(x+math.cos(i*math.pi/4-math.pi/2)*(r if i%2==0 else r*.35), y+math.sin(i*math.pi/4-math.pi/2)*(r if i%2==0 else r*.35)) for i in range(8)], c)
I = {}
def icon(f): I[f.__name__[2:]] = f; return f
@icon
def i_undo(d): arc(d, 50, 56, 24, 180, 60, 9); poly(d, [(8, 56), (44, 56), (26, 78)])
@icon
def i_redo(d): arc(d, 46, 56, 24, 120, 360, 9); poly(d, [(88, 56), (52, 56), (70, 78)])
@icon
def i_brush(d): line(d, [(82, 12), (46, 52)], 12); poly(d, [(36, 48), (52, 62), (40, 80), (12, 86), (22, 62)])
@icon
def i_eraser(d): poly(d, [(56, 14), (84, 42), (62, 64), (34, 36)]); line(d, [(34, 36), (14, 56), (34, 76), (50, 76), (62, 64)], 6); line(d, [(50, 82), (84, 82)], 6)
@icon
def i_smudge(d): line(d, [(40, 60), (40, 18)], 16); line(d, [(56, 62), (56, 44)], 14); line(d, [(70, 64), (70, 48)], 12); rect(d, 32, 52, 76, 86, r=12); line(d, [(36, 72), (20, 56)], 12)
@icon
def i_blur(d): poly(d, [(48, 8), (70, 46), (26, 46)]); ell(d, 48, 58, 27)
@icon
def i_liquify(d):
    for y in (26, 48, 70): line(d, [(12+i*3, y+9*math.sin(i*.5)) for i in range(25)], 7)
@icon
def i_fill(d): poly(d, [(42, 18), (76, 50), (44, 82), (12, 50)]); line(d, [(42, 30), (30, 8)], 7); poly(d, [(82, 56), (92, 76), (72, 76)]); ell(d, 82, 78, 10)
@icon
def i_picker(d): line(d, [(74, 22), (62, 34)], 22); line(d, [(48, 28), (68, 48)], 9); line(d, [(54, 42), (24, 72)], 14); line(d, [(24, 72), (14, 82)], 7)
@icon
def i_lasso(d): ell(d, 50, 38, 36, 7, ry=24); ell(d, 28, 62, 8, 6); line(d, [(28, 70), (36, 80), (26, 90)], 6)
@icon
def i_select(d): dash(d, [(16, 16), (80, 16), (80, 80), (16, 80)])
@icon
def i_ellsel(d):
    for i in range(12): a = i*30; arc(d, 48, 48, 36, a, a+17, 7)
@icon
def i_wand(d): line(d, [(16, 82), (54, 44)], 10); star(d, 66, 30, 22); star(d, 28, 26, 12); star(d, 80, 64, 11)
@icon
def i_move(d):
    line(d, [(48, 20), (48, 76)], 7); line(d, [(20, 48), (76, 48)], 7)
    for a in range(4):
        r = lambda x, y: (48+x*math.cos(a*math.pi/2)-y*math.sin(a*math.pi/2), 48+x*math.sin(a*math.pi/2)+y*math.cos(a*math.pi/2))
        poly(d, [r(42, 0), r(24, -13), r(24, 13)])
@icon
def i_shape(d): rect(d, 12, 12, 58, 58, 7, r=3); ell(d, 62, 62, 24, 7)
@icon
def i_text(d): rect(d, 16, 14, 80, 28, r=2); rect(d, 41, 14, 55, 84, r=2)
@icon
def i_filter(d): line(d, [(48, 8), (48, 8)], 1); star(d, 40, 50, 36); star(d, 76, 22, 16); ell(d, 78, 76, 7)
@icon
def i_hand(d):
    for x, y in ((30, 34), (43, 20), (56, 20), (69, 30)): line(d, [(x, y), (x, 60)], 10)
    rect(d, 25, 50, 74, 86, r=14); line(d, [(30, 74), (14, 54)], 10)
@icon
def i_layers(d): poly(d, [(48, 10), (88, 32), (48, 54), (8, 32)]); line(d, [(10, 50), (48, 71), (86, 50)], 7); line(d, [(10, 66), (48, 87), (86, 66)], 7)
@icon
def i_back(d): line(d, [(80, 48), (20, 48)], 10); line(d, [(44, 22), (18, 48), (44, 74)], 10)
@icon
def i_full(d):
    for a, b, c in (((14, 36), (14, 14), (36, 14)), ((60, 14), (82, 14), (82, 36)), ((82, 60), (82, 82), (60, 82)), ((36, 82), (14, 82), (14, 60))): line(d, [a, b, c], 8)
@icon
def i_stab(d): line(d, [(12+i*3, 30+(9 if i % 4 < 2 else -9)) for i in range(25)], 5, D); line(d, [(12+i*3, 66-14*math.sin(i*math.pi/24)) for i in range(25)], 8)
@icon
def i_sym(d): dash(d, [(48, 8), (48, 88)], 5); poly(d, [(38, 24), (38, 74), (8, 74)]); line(d, [(58, 26), (58, 72), (86, 72)], 5, close=True)
@icon
def i_photo(d): rect(d, 8, 16, 88, 80, 7); ell(d, 30, 36, 8); poly(d, [(16, 72), (40, 48), (52, 60), (64, 42), (80, 72)])
@icon
def i_eye(d): arc(d, 48, 72, 44, 213, 327, 7); arc(d, 48, 24, 44, 33, 147, 7); ell(d, 48, 48, 13)
@icon
def i_eyeoff(d): arc(d, 48, 24, 44, 33, 147, 7, D); line(d, [(24, 56), (18, 66)], 6, D); line(d, [(48, 66), (48, 78)], 6, D); line(d, [(72, 56), (78, 66)], 6, D)
@icon
def i_menu(d):
    for y in (24, 48, 72): line(d, [(16, y), (80, y)], 9)
@icon
def i_plus(d): line(d, [(48, 16), (48, 80)], 11); line(d, [(16, 48), (80, 48)], 11)
@icon
def i_minus(d): line(d, [(16, 48), (80, 48)], 11)
@icon
def i_copy(d): rect(d, 12, 12, 62, 62, 7); rect(d, 34, 34, 84, 84)
@icon
def i_trash(d): line(d, [(16, 24), (80, 24)], 8); line(d, [(38, 14), (58, 14)], 8); poly(d, [(22, 34), (74, 34), (68, 86), (28, 86)])
@icon
def i_up(d): line(d, [(18, 62), (48, 32), (78, 62)], 11)
@icon
def i_down(d): line(d, [(18, 34), (48, 64), (78, 34)], 11)
@icon
def i_merge(d): line(d, [(48, 10), (48, 50)], 9); poly(d, [(24, 44), (72, 44), (48, 68)]); line(d, [(14, 82), (82, 82)], 9)
@icon
def i_flip(d): line(d, [(48, 10), (48, 86)], 5, D); poly(d, [(38, 22), (38, 74), (6, 48)]); poly(d, [(58, 22), (58, 74), (90, 48)])
@icon
def i_lock(d): rect(d, 20, 42, 76, 86); arc(d, 48, 42, 19, 180, 360, 8)
@icon
def i_ok(d): line(d, [(14, 50), (38, 76), (82, 22)], 12)
@icon
def i_no(d): line(d, [(20, 20), (76, 76)], 12); line(d, [(76, 20), (20, 76)], 12)
@icon
def i_place(d): rect(d, 10, 56, 42, 88, r=2); rect(d, 54, 56, 86, 88, r=2); line(d, [(48, 8), (48, 34)], 9); poly(d, [(28, 28), (68, 28), (48, 50)])
@icon
def i_folder(d): poly(d, [(8, 20), (38, 20), (46, 30), (88, 30), (88, 80), (8, 80)])
@icon
def i_save(d): rect(d, 12, 66, 84, 84, r=3); line(d, [(48, 10), (48, 38)], 10); poly(d, [(26, 32), (70, 32), (48, 56)])
@icon
def i_circle(d): ell(d, 48, 48, 40)
for n, f in I.items():
    im, d = new(); f(d); im.resize((96, 96), Image.LANCZOS).save(os.path.join(OUT, f"ip_{n}.png"))
# Icono del mod: lienzo con un trazo y un cubo al estilo GD
im, d = new(); rect(d, 4, 4, 92, 92, c=(38, 44, 66, 255), r=18); rect(d, 14, 14, 82, 82, c=W, r=8)
line(d, [(20+i*2, 62-12*math.sin(i*.28)) for i in range(29)], 8, (255, 90, 140, 255))
rect(d, 22, 22, 42, 42, c=(20, 20, 20, 255), r=2); rect(d, 25, 25, 39, 39, c=(80, 220, 90, 255), r=1)
line(d, [(82, 18), (62, 44)], 10, (255, 180, 40, 255)); poly(d, [(56, 40), (66, 48), (52, 58)], (20, 20, 20, 255))
im.resize((336, 336), Image.LANCZOS).save(os.path.join(OUT, "..", "logo.png"))
# Hoja de revisión
if os.environ.get("SHEET"):
    s = Image.new("RGBA", (10*104, 104*((len(I)+9)//10)), (45, 45, 50, 255))
    for k, n in enumerate(I): q = Image.open(os.path.join(OUT, f"ip_{n}.png")); s.paste(q, (k%10*104+4, k//10*104+4), q)
    s.save(os.environ["SHEET"])
print(len(I), "iconos")
