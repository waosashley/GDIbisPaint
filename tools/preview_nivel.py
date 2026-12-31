#!/usr/bin/env python3
"""Simula un nivel de nivel_wafers.py: ejecuta sus triggers y dibuja lo que vería el jugador.
  python3 tools/preview_nivel.py nivel.gdanim recorrido.json salida.mp4 audio"""
import colorsys, json, re, subprocess, sys
import numpy as np
from nivel_wafers import X, T
CAM, CY, FPS, K = 75, 110, 30, 2; W, H = 1136, 640
head, body = open(sys.argv[1]).read().split("\n", 1); path = json.load(open(sys.argv[2])); dur = float(head.split()[2])
objs, ev, seen, moved = [], [], {}, {}
for i, o in enumerate(body.strip(";").split(";")):
    v = o.split(","); d = dict(zip(v[::2], v[1::2])); k = d["1"]; seen[k] = seen.get(k, 0)+1
    g = [int(q) for q in re.findall(r"\d+", d.get("57", ""))]; x, y = float(d["2"]), float(d["3"])
    if d.get("135") == "1": continue
    if k == "901" and d.get("100") == "1": continue      # corrección de posición: aquí ya se dibuja en su sitio
    if k in ("1049", "901", "1006"): ev.append((x, i, k, int(d["51"].strip("@G")), d))
    elif k == "211":
        h, s, l = [float(q) for q in d["43"].split("a")[:3]]; c = tuple(round(255*q) for q in colorsys.hsv_to_rgb(h % 360/360, s, l))
        objs.append((int(d["24"]), int(d["25"]), i, x, y, float(d["128"])*30, float(d["129"])*30, c, g, float(d.get("6", 0))*1000 if d.get("6") else 0))
    elif k in ("8", "36", "141", "1022", "1333", "1704", "200", "201", "203", "1331", "35", "12", "13", "660", "202", "140", "1706", "1707"): objs.append((5, 3, i, x, y, 30, 30, (255, 255, 255), g, -8 if k == "8" and d.get("6") == "180" else int(k)))
    if k == "899" and d["23"] == "1000": bg = tuple(int(d[q]) for q in "789")
tt = [q[0] for q in path]; objs.sort(); ev.sort(key=lambda e: e[:2]); print("objetos por tipo:", seen)
ff = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-", "-i", sys.argv[4],
     "-shortest", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", sys.argv[3]], stdin=subprocess.PIPE)
off, follow, lock, pulse = set(), set(), {}, {}; i = 0; peak = 0
def advance(g, p):
    a, b = lock[g]; return max(0, min(p, b)-a)
for f in range(round(dur*FPS)):
    t = (f+.5)/FPS; p = X(t); cx = p+CAM
    while i < len(ev) and ev[i][0] <= p:
        x, _, k, g, d = ev[i]; i += 1
        if k == "1049": (off.discard if d["56"] == "1" else off.add)(g)
        elif k == "901": follow.update([g] if d.get("59") == "1" else []); lock[g] = (x, X(T(x)+float(d["10"])))
        else: pulse[g] = (t, tuple(int(d[q]) for q in "789"))
    py = path[min(len(path)-1, int(np.searchsorted(tt, t)))][1]; im = np.zeros((H, W, 3), np.uint8); im[:] = bg; gy = round((CY-0)*K+H/2); im[gy:] = (14, 10, 18); n = 0
    q = min(len(path)-1, max(0, np.searchsorted(tt, t))); y, mode, grav = path[q][1:]; a = round(-CAM*K+W/2)-30; e = round((CY-y-30)*K+H/2)
    if mode == "wave":
        for b in range(q, max(0, q-200), -1):       # estela
            if path[b][2] != "wave": break
            u = round((X(path[b][0])-cx)*K+W/2); w = round((CY-path[b][1]-15)*K+H/2); im[max(0, w-5):w+5, max(0, u-3):max(0, u+3)] = (90, 235, 255)
        if "1612" not in seen: im[e+18:e+42, a+18:a+42] = (255, 255, 255)
    for z, o, _, x, y, w, h, c, g, kind in objs:
        if any(q in off for q in g): continue
        for q in g:
            if q in lock: x += advance(q, p)
            if q in follow: y += py
            if q in pulse and t-pulse[q][0] < .35: a = 1-(t-pulse[q][0])/.35; c = tuple(int(u*(1-a)+r*a) for u, r in zip(c, pulse[q][1]))
        a, b = round((x-w/2-cx)*K+W/2), round((x+w/2-cx)*K+W/2); e, j = round((CY-y-h/2)*K+H/2), round((CY-y+h/2)*K+H/2)
        if b <= 0 or a >= W or j <= 0 or e >= H: continue
        n += 1
        if abs(kind) >= 3000:                    # rectángulo girado
            r = np.radians(kind/1000); u, q0 = (x-cx)*K+W/2, (CY-y)*K+H/2; R = int((w+h)*K/2+3); ya, xa = max(0, int(q0)-R), max(0, int(u)-R); Y, Xx = np.mgrid[ya:min(H, int(q0)+R), xa:min(W, int(u)+R)]
            m = (abs((Xx+.5-u)*np.cos(r)+(Y+.5-q0)*np.sin(r)) <= w*K/2) & (abs(-(Xx+.5-u)*np.sin(r)+(Y+.5-q0)*np.cos(r)) <= h*K/2); im[Y[m], Xx[m]] = c
        elif kind in (8, -8):
            for r in range(60):
                m = r/2; yy = e+r if kind == 8 else j-1-r
                if 0 <= yy < H: im[yy, max(0, int(a+30-m)):max(0, int(a+30+m))] = (255, 255, 255) if r > 56 or m < 3 else (0, 0, 0); im[yy, max(0, int(a+30-m)):max(0, int(a+33-m))] = 255; im[yy, max(0, int(a+27+m)):max(0, int(a+30+m))] = 255
        elif kind in (36, 141, 1022, 1333, 1704): Y, Xx = np.ogrid[:H, :W]; m = (Y-(e+30))**2+(Xx-(a+30))**2 < 30**2; im[m] = {36: (255, 230, 40), 141: (255, 110, 220), 1022: (70, 255, 90), 1333: (255, 60, 40), 1704: (0, 255, 170)}[kind]
        elif kind in (35, 140): m = round((CY-y)*K+H/2); im[m-5:m+5, max(0, a+5):max(0, b-5)] = (255, 230, 40) if kind == 35 else (255, 110, 220)
        elif kind in (1706, 1707):               # sierra: gira
            R = 2*(21.6 if kind == 1706 else 12); Y, Xx = np.ogrid[:H, :W]; u, w0 = Xx-(a+30), Y-(e+30); q0 = np.hypot(u, w0); m = q0 < R*(.88+.12*np.sign(np.sin(8*np.arctan2(w0, u)+t*9))); im[m & (q0 > R*.8-3)] = (255, 255, 255); im[m & (q0 < R*.88-3)] = 0; im[q0 < 5] = (255, 255, 255)
        elif kind in (12, 13, 660, 200, 201, 202, 203, 1331): im[max(0, e-60):j+60, max(0, a+15):max(0, b-15)] = {12: (80, 255, 120), 13: (255, 120, 220), 660: (80, 220, 255), 200: (255, 160, 40), 201: (90, 160, 255), 202: (90, 255, 120), 203: (255, 120, 255), 1331: (190, 90, 255)}[kind]
        else: im[max(0, e):max(0, j), max(0, a):max(0, b)] = c
    q = min(len(path)-1, max(0, np.searchsorted(tt, t))); y, mode, grav = path[q][1:]; a = round(-CAM*K+W/2)-30; e = round((CY-y-30)*K+H/2)
    if mode == "wave": pass
    elif "1612" not in seen:
        if mode == "nave": im[e+44:e+62, a-14:a+74] = (255, 120, 220)
        im[e:e+60, a:a+60] = 0; im[e+4:e+56, a+4:a+56] = (90, 235, 255); im[e+18:e+42, a+18:a+42] = 0
        if mode == "arana": im[e+4:e+56, a+4:a+56] = (190, 90, 255); im[e+14:e+26, a+12:a+48] = 255
        f0 = e+52 if grav > 0 else e; im[f0:f0+8, a:a+60] = (255, 230, 40)      # lado de los pies
    peak = max(peak, n); ff.stdin.write(im.tobytes())
ff.stdin.close(); ff.wait(); print("visibles a la vez, máximo:", peak)
