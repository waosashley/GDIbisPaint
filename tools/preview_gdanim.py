#!/usr/bin/env python3
"""Simula un .gdanim (lee los objetos y ejecuta los Toggle) y crea un video para revisarlo sin abrir el juego.
  python3 tools/preview_gdanim.py anim.gdanim salida.mp4 [audio]"""
import colorsys, subprocess, sys
import numpy as np
head, body = open(sys.argv[1]).read().split("\n", 1); dur = float(head.split()[2]); FPS = 25; K = 2
W, H = int(568*K)//2*2, int(320*K)
objs, ev, center = [], [], None; cam = None
for o in body.strip(";").split(";"):
    v = o.split(","); d = dict(zip(v[::2], v[1::2])); g = d.get("57") or d.get("51"); g = int(g.strip("@G")) if g else 0
    if d["1"] == "211":
        h, s, l = d["43"].split("a")[:3]; c = [round(255*q) for q in colorsys.hsv_to_rgb((float(h) % 360)/360, float(s), float(l))]
        objs.append((int(d["24"]), int(d["25"]), len(objs), float(d["2"]), float(d["3"]), float(d["128"])*30, float(d["129"])*30, c, g))
    elif d["1"] == "1049": ev.append((float(d["2"]), len(ev), g, d["56"] == "1"))
    elif d["1"] == "1914": cam = g
cx, cy = next((o[3], o[4]) for o in objs if o[8] == cam); objs.sort(key=lambda o: o[:3]); ev.sort()
P = [(max(0, round((x-w/2-cx)*K+W/2)), round((x+w/2-cx)*K+W/2), max(0, round((cy-y-h/2)*K+H/2)), round((cy-y+h/2)*K+H/2), c, g) for _, _, _, x, y, w, h, c, g in objs]
cmd = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-"]
if len(sys.argv) > 3: cmd += ["-i", sys.argv[3], "-shortest"]
ff = subprocess.Popen(cmd + ["-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "18", sys.argv[2]], stdin=subprocess.PIPE)
off = set(); i = 0; last = None; peak = 0
for f in range(round(dur*FPS)):
    x = (f+.5)/FPS*311.580093; ch = last is None
    while i < len(ev) and ev[i][0] <= x: (off.discard if ev[i][3] else off.add)(ev[i][2]); i += 1; ch = True
    if ch:
        im = np.zeros((H, W, 3), np.uint8); im[:] = (255, 0, 255); n = 0
        for a, b, c, d, col, g in P:
            if g not in off: im[c:d, a:b] = col; n += 1
        last = im.tobytes(); peak = max(peak, n)
    ff.stdin.write(last)
ff.stdin.close(); ff.wait(); print("objetos visibles a la vez, máximo:", peak)
