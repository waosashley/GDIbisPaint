#!/usr/bin/env python3
"""Nivel jugable con el video de fondo: los saltos caen en golpes del audio.
  python3 tools/nivel_wafers.py video_12fps.mp4 nivel.gdanim [recorrido.json]
El video va por escenas: cada una espera en el punto del nivel donde le toca y avanza pegada al jugador."""
import argparse, json, sys
import video2gd as V

S = V.SPEED; X = lambda t: t*S
CAM = 75.0       # el centro de la pantalla va 75 unidades por delante del jugador
CY = 110.0       # centro vertical fijo de la cámara (el suelo está en 0)
WIDE = 640.0; DIM = .74
END = 25.7
spikes, plats, orbs, pads, clicks = [], [], [], [], []

def jump(t): clicks.append(t)
def spike(t, n=1, base=0):                     # n pinchos centrados bajo el punto más alto del salto
    for i in range(n): spikes.append((X(t)+67+30*(i-(n-1)/2), base))
def plat(x0, x1, h):                           # plataforma de bloques enteros
    n = max(1, round((x1-x0)/30)); plats.append((x0, x0+30*n, h))

def design():
    jump(1.21); spike(1.21)
    jump(2.18); plat(X(2.18)+75, X(3.01)+30, 30)
    jump(3.01); plat(X(3.01)+90, X(3.86)+30, 60)
    jump(3.86); [spikes.append((X(3.86)+75+30*i, 0)) for i in range(2)]
    jump(5.14); spike(5.14, 2)
    jump(5.96); spike(5.96)
    jump(7.11); jump(7.44); orbs.append((X(7.44), 58)); [spikes.append((X(7.11)+60+30*i, 0)) for i in range(4)]
    jump(8.31); spike(8.31, 2)
    jump(9.06); spike(9.06)
    jump(9.75); spike(9.75)
    pads.append(X(10.26)); [spikes.append((X(10.26)+50+30*i, 0)) for i in range(2)]
    jump(11.45); plat(X(11.45)+75, X(12.16)+30, 30)
    jump(12.16); plat(X(12.16)+90, X(12.95), 60)
    jump(13.73); jump(14.02); orbs.append((X(14.02), 70)); [spikes.append((X(13.73)+60+30*i, 0)) for i in range(4)]
    jump(15.06); spike(15.06, 2)
    jump(16.09); spike(16.09)
    jump(21.41); spike(21.41, 2)
    jump(22.05); spike(22.05)
    jump(22.68); spike(22.68, 2)
    jump(23.35); spike(23.35)
    jump(24.40); jump(24.64); orbs.append((X(24.64), 80)); [spikes.append((X(24.40)+60+30*i, 0)) for i in range(4)]
SHIP = (16.62, 20.25)
GATES = [(17.35, 45, 195), (17.84, 75, 225), (18.32, 45, 195), (18.72, 60, 210), (19.36, 30, 165), (20.05, 0, 120)]   # t, suelo, techo

def run(shift=0.0, only=None):
    """Física del cubo a velocidad normal (2.1/2.2) a 240 pasos/s. Devuelve (error, recorrido)."""
    G, J, PAD = .958199*.81*60, 11.180032*.9*60, 16*.9*60     # unidades/s por paso de 1/60, unidades/s
    ck = sorted(t + (shift if only is None or only == i else 0) for i, t in enumerate(clicks)); dt = 1/240
    y = v = 0.0; t = 0.0; k = 0; used = set(); path = []; hold = 0; ship = False
    while t < END:
        t += dt; x = X(t)
        if SHIP[0] <= t < SHIP[1]:               # nave: recorrido suave por el centro de los huecos
            if not ship: ship = True; pts = [(SHIP[0], y)] + [(g, (a+b)/2-15) for g, a, b in GATES] + [(SHIP[1], 45)]
            for (t0, a), (t1, b) in zip(pts, pts[1:]):
                if t0 <= t <= t1: q = (t-t0)/(t1-t0); q = q*q*(3-2*q); y = a+(b-a)*q
            v = 0; path.append((t, y)); continue
        v -= G*60*dt; ny = y+v*dt; floor = 0.0
        for x0, x1, h in plats:
            if x+15 > x0 and x-15 < x1:
                if y >= h-10: floor = max(floor, h)          # el juego perdona unos pocos puntos al subir a un bloque
                elif x+4 > x0: return f"choca con plataforma en t={t:.2f} (y={y:.0f}, alto {h})", path
        ground = ny <= floor
        if ground: ny = floor; v = 0
        y = ny
        while k < len(ck) and t >= ck[k]:
            k += 1; o = next((o for o in orbs if o not in used and abs(o[0]-x) < 32 and abs(o[1]-(y+15)) < 32), None)
            if o: used.add(o); v = J
            elif ground: v = J
            else: return f"clic en el aire en t={t:.2f} (y={y:.0f})", path
        for p in pads:
            if p not in used and abs(p-x) < 27 and y < 8: used.add(p); v = PAD
        for sx, b in spikes:
            if abs(sx-x) < 15+5 and y < b+21 and y+30 > b+5: return f"pincho en t={t:.2f} (y={y:.0f})", path
        path.append((t, y))
    return None, path

def check():
    e, path = run()
    if e: sys.exit("NO se puede pasar: " + e)
    print("recorrido perfecto: se pasa"); worst = 1e9
    for i, c in enumerate(sorted(clicks)):
        clicks.sort(); lo = hi = 0
        while lo < 150 and not run(-(lo+5)/1000, i)[0]: lo += 5
        while hi < 150 and not run((hi+5)/1000, i)[0]: hi += 5
        print(f"  clic {c:5.2f} s: margen -{lo}/+{hi} ms" + ("   <-- justo" if lo+hi < 70 else "")); worst = min(worst, lo+hi)
    print("ventana más corta:", worst, "ms"); return path

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("out"); ap.add_argument("path", nargs="?")
    ap.add_argument("--check", action="store_true"); ap.add_argument("--rows", type=int, default=112); ap.add_argument("--colors", type=int, default=26)
    a = ap.parse_args(); design(); path = check()
    if a.path: json.dump(path, open(a.path, "w"))
    if a.check: return
    a.extra = [(253, 253, 253), (252, 244, 220), (255, 220, 60), (60, 200, 245), (150, 195, 250), (244, 184, 194), (233, 164, 143)]; a.thr, a.cut, a.move, a.fine = 30, 10, 30, []
    parts, pal, C, R, N, fps, scenes = V.analyse(a, reuse=1.0); px = WIDE/C
    out, ev = [], {}; ng = 0; NT = "64,1,67,1,96,1,121,1"
    def group(): nonlocal ng; ng += 1; return ng
    def dim(h): q = h.split("a"); q[2] = f"{float(q[2])*DIM:.2f}"; return "a".join(q)
    def box(x, y, w, h, col, z, order, groups, layer): out.append(f"1,211,2,{x:.3f},3,{y:.3f},128,{w/30:.5g},129,{h/30:.5g},21,@C,41,1,43,{col},24,{z},25,{order},20,{layer}," + (f"57,{'.'.join(f'@G{g}@' for g in groups)}," if groups else "") + NT + ";")
    def trig(x, oid, body):
        x = max(1, x); r = ev[round(x, 1)] = ev.get(round(x, 1), 0)+1
        out.append(f"1,{oid},2,{x:.3f},3,{345+30*r},36,1,20,0,{body};")
    BLACK = "0a0.00a0.04a0a0"; NEON = "-30a0.55a1.00a0a0"
    # --- cámara: altura fija; la X la lleva el juego
    cam = group(); box(300, CY, .3, .3, BLACK, -5, -10, [cam], 1); trig(1, 1914, f"51,@G{cam}@,71,@G{cam}@,101,2,10,0,30,0")
    white = [round(v*DIM) for v in max(pal, key=lambda c: c.sum())]
    for ch, c in ((1000, white), (1001, (14, 10, 18)), (1009, (14, 10, 18)), (1002, (255, 128, 190))):
        trig(1, 899, f"7,{int(c[0])},8,{int(c[1])},9,{int(c[2])},10,0,35,1,23,{ch}")
    # --- video
    gs = [group() for _ in scenes]; n = [0]*len(scenes)
    for si, fr in enumerate(scenes):
        t0, t1 = fr[0]/fps, (fr[-1]+1)/fps; trig(X(t0), 901, f"51,@G{gs[si]}@,58,1,10,{t1-t0+.02:.3f},30,0,28,0,29,0")
    for rects, iv, si in parts:
        if not rects: continue
        g = group(); ox = max(1, X(scenes[si][0]/fps))+CAM
        for x, y, w, h, v, z in rects:
            box(ox+(x+w/2-C/2)*px, CY-(y+h/2-R/2)*px, w*px+.2, h*px+.2, dim(V.hsv(pal[v])), -3, z, [g, gs[si]], si+2); n[si] += 1
        if iv[0][0] > 0: trig(1, 1049, f"51,@G{g}@,56,0")
        for s, e in iv:
            if s > 0: trig(X(s/fps), 1049, f"51,@G{g}@,56,1")
            if e < N: trig(X(e/fps), 1049, f"51,@G{g}@,56,0")
    vid = len(out)
    # --- marco de cine y línea del suelo, siempre con el jugador
    fr, neon = group(), group()
    for s in (-1, 1):
        box(1+CAM+s*(WIDE/2+100), CY, 200, 420, BLACK, -1, 0, [fr], 1); box(1+CAM+s*(WIDE/2+1), CY, 2, 420, NEON, -1, 1, [fr, neon], 1)
    box(1+CAM, 0, 1000, 2.5, NEON, 5, 5, [fr, neon], 1)
    box(1+CAM, -60, 1000, 120, BLACK, -1, 2, [fr], 1)     # suelo opaco: el video no lo tapa
    trig(1, 901, f"51,@G{fr}@,58,1,10,{END+1:.2f},30,0,28,0,29,0")
    # --- jugabilidad
    def solid(x0, x1, y0, y1, edge):
        for i in range(round((x1-x0)/30)):
            for j in range(round((y1-y0)/30)): out.append(f"1,1,2,{x0+15+30*i:.3f},3,{y0+15+30*j:.3f},24,5,25,1,20,1,64,1,67,1;")
        y0 = max(0, y0)
        box((x0+x1)/2, (y0+y1)/2, x1-x0, y1-y0, BLACK, 5, 2, [], 1)
        box((x0+x1)/2, edge, x1-x0, 3, NEON, 5, 4, [neon], 1)
        for x in (x0+1, x1-1): box(x, (y0+y1)/2, 2, y1-y0, NEON, 5, 3, [neon], 1)
    for x0, x1, h in plats: solid(x0, x1, 0, h, h-1.5)
    for t, lo, hi in GATES:
        x0 = X(t)-30
        for y0, y1, e in ((lo % 30-30 if lo % 30 else 0, lo, lo-1.5), (hi, hi+30*(1+int((300-hi)//30)), hi+1.5)):
            if lo or y0 >= hi: solid(x0, x0+60, y0, y1, e)
    for x, b in spikes: out.append(f"1,8,2,{x:.3f},3,{b+15},24,5,25,3,20,1,64,1,67,1;")
    for x, y in orbs: out.append(f"1,36,2,{x:.3f},3,{y},20,1;")
    for x in pads: out.append(f"1,35,2,{x:.3f},3,2,20,1;")
    out.append(f"1,13,2,{X(SHIP[0]):.3f},3,45,20,1;"); out.append(f"1,12,2,{X(SHIP[1]):.3f},3,60,20,1;")
    # --- golpes: destello en las líneas, temblor en los fuertes
    cols = [(255, 255, 90), (90, 235, 255), (150, 255, 130), (255, 255, 255)]
    hits = sorted([.07, .62, 1.02, 10.26, 17.35, 17.84, 18.32, 18.72, 19.36, 20.39] + clicks)
    for i, t in enumerate(hits):
        c = cols[i % 4]; trig(X(t), 1006, f"51,@G{neon}@,52,1,45,0,46,0.05,47,0.3,7,{c[0]},8,{c[1]},9,{c[2]}")
    for t in (7.44, 10.26, 14.02, 20.39, 24.64): trig(X(t), 1520, "75,3,84,0,10,0.25")
    trig(X(END), 1049, f"51,@G{cam}@,56,1")
    text = f"GDANIM1 {ng} {END:.3f}\n" + "".join(out); open(a.out, "w").write(text)
    print(f"{len(out)} objetos (video {vid}), {ng} grupos, {len(text)//1024} KB; objetos que se mueven a la vez, máximo {max(n)}")
if __name__ == "__main__": main()
