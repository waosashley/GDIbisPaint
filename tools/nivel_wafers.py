#!/usr/bin/env python3
"""Nivel jugable con el video de fondo: los saltos caen en golpes del audio.
  python3 tools/nivel_wafers.py video_12fps.mp4 nivel.gdanim [recorrido.json]
El video va por escenas: cada una espera en el punto del nivel donde le toca y avanza pegada al jugador."""
import argparse, json, multiprocessing, os, random, sys
import numpy as np
import arte as A
import gameplay as P
import video2gd as V

CAM = 75.0       # el centro de la pantalla va 75 unidades por delante del jugador
CY = 110.0       # centro vertical fijo de la cámara (el suelo está en 0)
WIDE = 640.0; DIM = .74
END = 25.7
SPEEDS = [(0, 1), (3.42, .5), (3.86, 1), (6.86, 2), (13.15, .5), (13.70, 2), (16.95, 3), (20.50, .5), (21.12, 2)]   # lento en los silencios, rápido en los golpes
P.set_speeds(SPEEDS); X, T, speed = P.X, P.T, P.speed

# Golpes del audio (sílabas y notas). Cubo: (inicio, toques, {dash: soltar}, fin)
CUBE = [(0.0, [.29, .62, 1.02, 1.22, 1.53, 1.96, 2.18, 2.50, 3.90, 4.16, 5.32, 5.53, 5.96, 6.24], {2.50: 3.02, 4.16: 5.15}, 6.90),
        (13.15, [13.74, 14.02, 14.20, 14.40, 14.65, 15.06, 15.26, 15.50, 15.68, 16.45], {15.68: 16.09}, 16.95),
        (20.50, [21.16, 21.42, 21.70, 21.87, 22.05], {}, 22.55)]
SPIDER = [(6.90, [6.97, 7.12, 7.45, 7.77, 8.05, 8.31, 8.58, 9.07, 9.22, 9.66], 10.12),
          (22.55, [22.69, 22.84, 23.13, 23.51, 23.69, 23.97], 24.30)]
WAVE = [(10.12, [10.26, 10.50, 11.03, 11.46, 11.68, 11.86, 12.17, 12.73], 13.15), (24.30, [24.41, 24.67, 25.01, 25.13, 25.40], END)]
SHIP = (16.95, 20.50)
GATES = [(17.40, 60), (17.70, 95), (17.85, 105), (18.05, 85), (18.32, 60), (18.72, 135), (19.07, 95), (19.36, 150), (19.80, 120), (20.05, 70), (20.28, 50)]   # t, centro del pasillo
GAP = 96

def wave_gen(sec, y0):
    """La wave gira en cada golpe; si dos golpes están lejos, se añaden giros en medio. Devuelve los giros [(t, y)]."""
    t0, hits, end = sec; best = None
    for seed in range(20000):
        rng = random.Random(seed); ts = []
        for a, b in zip(hits, hits[1:]+[end]):
            ts.append(a); gap = b-a; k = rng.choice([0, 0, 1, 1, 2]) if gap > .3 else 0
            if gap > .5: k = max(k, 1)
            if b == end and gap > .8: k = rng.choice([2, 3, 4])
            if k and gap/(k+1) > .14: ts += [a+gap*(j+1)/(k+1) for j in range(k)]
        y = y0; d = 1; pts = []; ok = True; t = ts[0]
        for t2 in ts[1:]+[end]:
            pts.append((t, y)); y += d*(t2-t)*speed(t); d = -d; t = t2
            if not 8 <= y <= 215 or (t2 < end and d == 1 and y > 150) or (t2 < end and d == -1 and y < 60): ok = False; break
        if not ok or (end < END and y > 45): continue
        span = max(p[1] for p in pts)-min(p[1] for p in pts); sc = span/40-abs(len(ts)-len(hits)*1.4)
        if best is None or sc > best[0]: best = (sc, pts+[(end, y)])
    if not best: sys.exit(f"wave imposible en {t0}")
    return best[1]

CLEAR = 27      # distancia del centro de la wave a las paredes del pasillo
def wave_run(sec, turns, pil, shift=0.0, i=-1, y=0.0):
    t, end = sec[0], sec[2]; path = []; ts = [q[0] for q in turns[:-1]]
    if i >= 0: ts[i] += shift; end = ts[i+1] if i+1 < len(ts) else end
    while t < end:
        t += 1/240; k = sum(t >= q for q in ts); d = -1 if k % 2 == 0 else 1; y = max(0.0, y+d*speed(t)/240); c = y+15; x = X(t)
        for x0, x1, y0, y1 in pil:
            if x0-5 < x < x1+5 and y0-5 < c < y1+5: return f"wave choca en {t:.2f}", path
        path.append((t, y, "wave", 1))
    return None, path

def build():
    path, clicks, spikes, orbs, solids, saws, taps = [], [], [], [], [], [], []       # sólidos: (x0, x1, y0, y1, momento en que se enciende)
    rng = random.Random(9)
    def add(r):
        if r[0]: sys.exit("NO se puede pasar: "+r[0])
        path.extend(r[1])
    def world(w, hits):
        for q in w[0]: solids.append((*q, next((t for (a, b), t in hits.items() if a == q[0] and b == q[1]), None)))
        spikes.extend(w[1]); orbs.extend(w[2]); saws.extend(w[3])
    with multiprocessing.Pool() as pool: cs = [P.cube_best(s, SPEEDS, pool) for s in CUBE]
    def cube(i):
        s = CUBE[i]; w, hits, flips, tp = cs[i]; sec = (s[0], s[3]); ev = P.events(tp, s[2]); n0 = len(w[0]), len(w[1])
        w = P.hug(P.variants(sec, w, ev, .035), w, X(s[1][0])+20, X(s[3])-70, rng)
        add(P.cube(sec, w, ev)); clicks.extend(s[1]); taps.extend(ev); world(w, hits)
        r = P.windows(sec, w, ev); print(f"  cubo {i+1}: orbes y pads {[o[2] for o in w[2]]}, {len(w[3])} sierras, {len(w[0])-n0[0]} bloques de pasillo, pinchos {n0[1]}->{len(w[1])}\n    ventanas (ms):", " ".join(f"-{a}/+{b}" for a, b in r), "| la más corta", min(a+b for a, b in r))
    def spider(i):
        s = SPIDER[i]; best = None
        for seed in range(120):
            w, hits = P.spider_gen(s, random.Random(seed)); r = P.spider(s, w, s[1])
            if r[0] or P.spider_forced(s, w): continue
            q = P.spider_windows(s, w); m = min(min(a) for a in q); v = len({h[3]-h[2] for h in w[0]})
            if best is None or (min(m, 40), v) > best[0]: best = ((min(m, 40), v), w, hits, r, q)
            if m >= 20 and v > 2: break
        if not best or best[0][0] < 20: sys.exit(f"araña {i+1}: sin combinación válida ({r[0]})")
        _, w, hits, r, q = best
        add(r); clicks.extend(s[1]); taps.extend(e for t in s[1] for e in ((t, "c"), (t+.05, "r"))); world(w, hits); print(f"  araña {i+1}: ventanas (ms):", " ".join(f"-{a}/+{b}" for a, b in q))
    def tunnel(pts, gap, t0, t1, w, y1=290):
        """Pasillo escalonado: dos filas de bloques a "gap" del centro del recorrido."""
        out = []; x = X(t0)
        while x < X(t1)-w/2:
            near = [y for u, y in pts if x-8 <= u <= x+w+8]
            if near:
                lo, hi = min(near)-gap, max(near)+gap; t = min(clicks+[g[0] for g in GATES], key=lambda q: abs(X(q)-x-w/2)); t = t if abs(X(t)-x-w/2) <= w/2 else None
                if lo > 5: out.append((x, x+w, max(0, lo-30), lo, t))
                out.append((x, x+w, hi, hi+30, t))
            x += w
        return out
    def wave(i):
        s = WAVE[i]; tn = wave_gen(s, 0.0); clicks.extend(s[1]); err, p0 = wave_run(s, tn, [])
        ps = tunnel([(X(t), y+15) for t, y, *_ in p0], CLEAR, tn[0][0]-.04, s[2]-(.12 if s[2] < END else 0), 30)
        add(wave_run(s, tn, [q[:4] for q in ps])); lim = []
        for k in range(len(tn)-1):
            m = 0
            while m < 150 and not wave_run(s, tn, [q[:4] for q in ps], (m+5)/1000, k)[0]: m += 5
            lim.append(m)
        solids.extend(ps); print(f"  wave {i+1}: {len(tn)-1} giros {[round(q[0], 2) for q in tn[:-1]]}, {len(ps)} bloques, retraso máximo (ms): {lim}")
    cube(0); spider(0); wave(0); cube(1)
    y = path[-1][1]; pts = [(SHIP[0], y)]+[(g, c-15) for g, c in GATES]+[(SHIP[1], 25)]; t = SHIP[0]; p0 = []
    while t < SHIP[1]:
        for (a, ya), (b, yb) in zip(pts, pts[1:]):
            if a <= t <= b: q = (t-a)/(b-a); p0.append((t, ya+(yb-ya)*q*q*(3-2*q), "nave", 1)); break
        t += 1/240
    # la ruta es la que la nave vuela de verdad con el piloto del mod, y el pasillo se hace alrededor de ella
    v = (path[-1][1]-path[-13][1])*20*.5; miss, aim, real = P.pilot([q[:2] for q in p0], y, v); AIM[:] = aim; p0 = [(t, h, "nave", 1) for t, h in real]
    lim = GAP/2-15; off = max(abs(a[1]-b[1]) for dy in (-8, 0, 8) for dv in (-90, 0, 90) for a, b in zip(P.fly(aim, max(0, y+dy), v+dv)[72:], real[72:]))
    print(f"  nave: se aparta {miss:.0f} de lo dibujado; entrando distinto cambia {off:.0f} (caben {lim:.0f})")
    if off > lim-10: sys.exit("la nave no pasa con holgura")
    path.extend(p0); solids.extend(tunnel([(X(t), y+15) for t, y, *_ in p0], GAP/2, SHIP[0]+.3, SHIP[1]-.25, 45))
    cube(2); spider(1); wave(1)
    print("recorrido completo: se pasa.", sum(k == "c" for _, k in taps)+16, "toques,", len(orbs), "orbes y pads,", len(spikes), "pinchos,", len(saws), "sierras,", len(solids), "bloques")
    return path, clicks, solids, spikes, orbs, saws, taps

AIM = []        # alturas que se le piden al piloto de la nave
def touches(path, taps):
    """Toques para que el mod juegue el nivel solo: [x, 1 pulsar / 0 soltar], y la altura que debe seguir la nave (coordenadas del juego)."""
    dash = {t for c in CUBE for t in c[2]}; ev = [(t, int(k == "c")) for t, k in taps]+[(t+.05, 0) for t, k in taps if k == "c" and t not in dash and any(c[0] <= t < c[3] for c in CUBE)]
    for (t, y, m, _), (u, z, n, _) in zip(path, path[1:]):
        if n == "wave":
            d = int(z > y) if m == n else 0
            if d != (ev[-1][1] if ev and ev[-1][2:] else 0): ev.append((t, d, 1))
        elif m == "wave": ev.append((t, 0))
    ev.append((path[-1][0], 0)); ev.sort(key=lambda e: e[0]); nave = AIM
    return {"toques": [[round(X(e[0]), 2), e[1]] for e in ev], "nave": [[round(X(q[0]), 2), round(q[1]+105, 2)] for q in nave[::6]+nave[-1:]]}

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("out"); ap.add_argument("path", nargs="?")
    ap.add_argument("--check", action="store_true"); ap.add_argument("--rows", type=int, default=112); ap.add_argument("--colors", type=int, default=26)
    a = ap.parse_args(); path, clicks, solids, spikes, orbs, saws, taps = build()
    if a.path: json.dump(path, open(a.path, "w"))
    json.dump(touches(path, taps), open(os.path.splitext(a.out)[0]+".toques.json", "w"))
    if a.check: return
    a.extra = [(253, 253, 253), (252, 244, 220), (255, 220, 60), (60, 200, 245), (150, 195, 250), (244, 184, 194), (233, 164, 143)]; a.thr, a.cut, a.move, a.fine = 30, 10, 30, []
    parts, pal, C, R, N, fps, scenes = V.analyse(a, reuse=1.0); px = WIDE/C
    out, ev = [], {}; ng = 0; NT = "64,1,67,1,96,1,121,1"
    def group(): nonlocal ng; ng += 1; return ng
    def dim(h): q = h.split("a"); q[2] = f"{float(q[2])*DIM:.2f}"; return "a".join(q)
    def box(x, y, w, h, col, z, order, groups, layer, rot=0): out.append(f"1,211,2,{x:.3f},3,{y:.3f},128,{w/30:.5g},129,{h/30:.5g},"+(f"6,{rot}," if rot else "")+f"21,@C,41,1,43,{col},24,{z},25,{order},20,{layer}," + (f"57,{'.'.join(f'@G{g}@' for g in groups)}," if groups else "") + NT + ";")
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
    low = {(round(x), b) for x, s, b in spikes if s > 0 and b > 0}; high = {(round(x), b) for x, s, b in spikes if s < 0 and b < P.C}|{(round(x), P.C) for x, s, b in spikes if s < 0 and any(q[2] == P.C and q[1]-q[0] == 30 and round((q[0]+q[1])/2) == round(x) for q in solids)}
    column = lambda x, b: any(q[1]-q[0] == 30 and round((q[0]+q[1])/2) == x and b in q[2:4] for q in solids)
    low = {q for q in low if column(*q)}; high = {q for q in high if q[1] == P.C or column(*q)}      # sin columna debajo no hay frasco ni cuchillo: lápiz
    def solid(x0, x1, y0, y1, edge, g):
        cells = lambda a, b: [a+15+30*i for i in range(int((b-a)//30))]+([b-15] if (b-a) % 30 > .5 else []) if b-a >= 30 else [(a+b)/2]
        k = min(1, (y1-y0)/30)
        for x in cells(x0, x1):
            for y in cells(y0, y1): out.append(f"1,1,2,{x:.3f},3,{y:.3f},24,5,25,1,20,1,64,1,67,1,135,1" + (f",128,1,129,{k:.3f}" if k < 1 else "") + ";")
        roof = 5
        if x1-x0 == 30 and (round((x0+x1)/2), y1) in low: r = [((x0+x1)/2+q[0], *q[1:]) for q in A.bottle(y1, int(x0)//30)]
        elif x1-x0 == 30 and (round((x0+x1)/2), y0) in high: r = [((x0+x1)/2+q[0], y0+q[1], *q[2:]) for q in A.knife(y1-y0)]
        elif y0 == 0 and 40 < x1-x0 < 76 and 14 < y1 < 62: r = [((x0+x1)/2+q[0], *q[1:]) for q in A.anvil(x1-x0, y1)]
        else: r = None
        if r is not None:
            for x, y, w, h, c, z in r: box(x, y, w, h, V.hsv(c), 5, z, [g] if z == 3 else [], 1)
            return
        for x, y, w, h, c, z in A.block(x0, x1, y0, y1, y0 > 0, int(x0)//7): box(x, y, w, h, V.hsv(c), 5, z, [g] if z == roof and c != A.K else [], 1)
    cols = [(255, 255, 90), (90, 235, 255), (150, 255, 130), (255, 255, 255)]
    def flash(t, g, c, hold=.05, fade=.3): trig(X(t), 1006, f"51,@G{g}@,52,1,45,0,46,{hold},47,{fade},7,{c[0]},8,{c[1]},9,{c[2]}")
    def lit(t):                 # el bloque que toca se enciende justo en su golpe
        g = group(); flash(t, g, cols[ng % 3], .12, .4); return g
    for x0, x1, y0, y1, t in solids: solid(x0, x1, y0, y1, y1-2 if y0 == 0 else y0+2, lit(t) if t else neon)
    def draw(rs, x, y, z, groups, order=0):
        for dx, dy, w, h, c, q, *rot in rs: box(x+dx, y+dy, w, h, V.hsv(c), z, order+q, groups, 1, *rot)
    for i, (x, side, b) in enumerate(spikes):              # el pincho real va oculto; encima, un lápiz
        out.append(f"1,8,2,{x:.3f},3,{b+15 if side > 0 else b-15},6,{0 if side > 0 else 180},24,5,25,3,20,1,64,1,67,1,135,1;")
        r = A.nozzle(i) if (round(x), b) in low and side > 0 else A.tip() if (round(x), b) in high and side < 0 else A.pencil(i); draw(r if side > 0 else A.flip(r), x, b, 5, [], 10)
    for x, y, r in saws:                                # la sierra real va oculta; encima, una estrella ninja que gira
        out.append(f"1,{1707 if r < 20 else 1706},2,{x:.3f},3,{y:.2f},20,1,64,1,67,1,135,1;"); g, c = group(), group()
        draw(A.star(r), x, y, 5, [g], 30); box(x, y, .3, .3, BLACK, 5, 29, [g, c], 1)
        trig(X(max(0, T(x)-1.6)), 1346, f"51,@G{g}@,71,@G{c}@,68,0,69,{-4 if r < 20 else -3},10,4,30,0")
    for x, y, k in orbs:                                # almohadillas: rebote automático en el golpe
        if k in P.PAD: g = y == 0 or any(q[2] == 0 and abs(q[3]-y) < .01 and q[0]-1 < x < q[1]+1 for q in solids); out.append(f"1,{35 if k == 'pad_amarilla' else 140},2,{x:.3f},3,{y+2 if g else y-2:.2f},{'' if g else '6,180,'}20,1,64,1,67,1,135,1;"); q = group(); flash(T(x), q, (255, 255, 255), .03, .3); r = A.button(k == 'pad_rosa'); draw(r if g else A.flip(r), x, y, 5, [q], 25)
    orbs = [o for o in orbs if o[2] not in P.PAD]
    ORB = {"amarillo": 36, "rosa": 141, "rojo": 1333, "verde": 1022, "dash": 1704, "arana": 3004}
    for x, y, k in orbs:                                # el orbe real va oculto; encima, un mango de su color
        out.append(f"1,{ORB[k]},2,{x:.3f},3,{y:.2f},20,1,64,1,67,1,36,1,135,1;"); g = group(); flash(T(x), g, (255, 255, 255), .03, .25); draw(A.mango(k), x, y, 5, [g], 20)
    for t0, t1 in [d for c in CUBE for d in c[2].items()]:      # línea del dash: mantener pulsado hasta el final
        y = next(q[1] for q in path if q[0] >= (t0+t1)/2)+15; x = X(t0)+34; e = X(t1)
        while x < e-8: box(x, y, 14, 4, V.hsv((60, 240, 180)), 5, 2, [], 1); x += 24
        box(e, y, 6, 26, V.hsv((60, 240, 180)), 5, 2, [], 1)
    # --- adornos de la serie: solo donde no hay nada que esquivar ni pasa el jugador
    px_, py_ = np.array([X(q[0]) for q in path]), np.array([q[1] for q in path]); used = []
    def free(x, w, y0, y1, m=16):
        k = (px_ > x-w/2-20) & (px_ < x+w/2+20)
        if not k.any() or ((py_[k] < y1+m) & (py_[k]+30 > y0-m)).any(): return False
        hit = lambda a, b, c, d: a < x+w/2 and b > x-w/2 and c < y1 and d > y0
        return not (any(hit(q[0]-4, q[1]+4, q[2]-3, q[3]+3) for q in solids) or any(hit(q[0]-16, q[0]+16, *((q[2], q[2]+32) if q[1] > 0 else (q[2]-32, q[2]))) for q in spikes)
            or any(hit(q[0]-q[2]*1.3, q[0]+q[2]*1.3, q[1]-q[2]*1.3, q[1]+q[2]*1.3) for q in saws) or any(hit(q[0]-24, q[0]+24, q[1]-24, q[1]+24) for q in orbs) or any(hit(*q) for q in used))
    THINGS = [("cucaracha", lambda: A.prop("cucaracha", .8), 23, 19), ("carro", lambda: A.prop("carro", 1.35), 60, 34), ("oso", lambda: A.prop("oso", 1.2), 36, 47), ("puerta P", lambda: A.door(1), 34, 54), ("buzon", lambda: A.prop("buzon", 1.7), 52, 45),
        ("carta1", lambda: A.prop("carta1", 1.5), 37, 35), ("tele", lambda: A.tv(.72), 52, 40), ("puerta N", lambda: A.door(1, "N"), 34, 54), ("carta3", lambda: A.prop("carta3", 1.5), 35, 41), ("carta4", lambda: A.prop("carta4", 1.5), 35, 41), ("puerta O", lambda: A.door(1, "O"), 34, 54)]
    count = {}; signs = 0; last = -1900; x = 60
    while x < X(END)+60:
        order = sorted(range(len(THINGS)), key=lambda i: (count.get(i, 0), -THINGS[i][2]*THINGS[i][3]))
        for y in (0, 30, 60, 95, 130, 165, 200):
            if signs < 4 and x > last+1900 and y in (60, 95, 130, 165) and free(x, 134, y-22, y+36, 10):
                signs += 1; last = x; used.append((x-75, x+75, y-26, y+40)); draw(A.sign(), x, y, -1, [], 10)
                out.append(f"1,914,2,{x:.3f},3,{y+17:.2f},32,.36,24,-1,25,18,21,1001,20,1,64,1,67,1,31,UFJPSElCSURPIFNBTFRBUg==;"); break
            i = next((i for i in order if (y == 0 or THINGS[i][0][:5] in ("carta",)) and (THINGS[i][0] != "cucaracha" or count.get(i, 0) < 6) and free(x, THINGS[i][2]+6, y, y+THINGS[i][3])), None)
            if i is not None and (y == 0 or count.get(i, 0) < 4):
                count[i] = count.get(i, 0)+1; w = THINGS[i][2]; used.append((x-w/2-26, x+w/2+26, y, y+THINGS[i][3])); draw(THINGS[i][1](), x, y, -1, [], 10); break
        x += 15
    print("  adornos:", {THINGS[i][0]: n for i, n in count.items()}, "carteles:", signs)
    x = 0
    while x < X(END)+500:                               # piso de baldosas
        box(x+30, -24, 57, 34, V.hsv((214, 204, 190) if x//60 % 2 else (188, 176, 164)), -1, 3, [], 1); box(x+30, -4.5, 60, 5, V.hsv((120, 84, 70)), -1, 4, [], 1); x += 60
    # --- dokis: el jugador original se oculta y ellas lo siguen en X y en Y
    trig(1, 1612, "62,0"); pl = group(); trig(1, 901, f"51,@G{pl}@,58,1,59,1,10,{END+1:.2f},30,0,28,0,29,0")
    # Seguir la Y solo suma la velocidad: no ve los teletransportes de la araña ni el ajuste al aterrizar.
    # Por eso se lleva a las dokis, cada poco, a la posición real del jugador (Move con destino P1; "mark" es su centro).
    mark = group(); box(1, 15, .3, .3, BLACK, -5, -10, [pl, mark], 1); t = .1; k = 0
    while t < END:
        out.append(f"1,901,2,{X(t):.3f},3,{315-(k%8)*3},36,1,20,0,51,@G{pl}@,100,1,101,2,138,1,395,@G{mark}@,10,0,30,0,28,0,29,0;"); k += 1
        t += 1/60 if any(a-.05 <= t <= c+.1 for a, _, c in SPIDER) or any(o[2] == "arana" and -.1 < t-T(o[0]) < .2 for o in orbs) else .08
    print("  correcciones de posición:", k)
    CAST = [(0, "monica"), (6.9, "yasuri"), (10.12, "natasha"), (13.15, "monica"), (16.95, "saori"), (20.5, "natasha"), (22.55, "yasuri"), (24.3, "monica")]
    dash = [(t, r) for c in CUBE for t, r in c[2].items()]
    spans = {}; run = -1; before = None; poses = []; phase = 0.0
    for i, (t, y, mode, g) in enumerate(path):
        if mode != before: run += 1; before = mode          # cada cambio de modo trae a la siguiente doki
        name = CAST[run][1]; nx = path[min(i+1, len(path)-1)]; dy = (nx[1]-y)*g if nx[2:] == (mode, g) else 0.0; phase += speed(t)/240
        if mode == "cubo":
            pose = "dash" if any(a <= t < b for a, b in dash) else "salta" if dy > .05 else "cae" if dy < -.05 else A.WALK[int(phase//27) % 4]
        elif mode == "arana": pose = int(phase//24) % 2
        elif mode == "nave": pose = (int(t//.07) % 2, 12 if dy < -.35 else -12 if dy > .35 else 0)
        else: pose = 32 if dy < 0 else -32 if dy > 0 else 0
        poses.append((name, mode, g, pose))
    for i in range(1, len(poses)-1):                        # nada de poses de un solo instante
        if poses[i] != poses[i-1]:
            j = i
            while j < len(poses) and poses[j] == poses[i]: j += 1
            if j-i < 6 and poses[i][:3] == poses[i-1][:3]:
                for k in range(i, j): poses[k] = poses[i-1]
    for (t, *_), (name, mode, g, pose) in zip(path, poses):
        if mode == "nave": keys = [("casco", name, mode, g, pose[1]), ("fuego", name, mode, g, pose)]
        elif mode == "wave": keys = [("todo", name, mode, g, pose)]
        else: keys = [("cabeza", name, mode, g, 0), ("cuerpo", name, mode, g, pose)]
        for key in keys:
            q = spans.setdefault(key, [])
            if q and t-q[-1][1] < .006: q[-1][1] = t
            else: q.append([t, t])
    assert run+1 == len(CAST), "faltan o sobran dokis"
    moving = -len(out)
    for (what, name, mode, g, pose), iv in spans.items():
        gr = group()
        if what == "casco": r = A.tilt(A.head(name, mode)+A.ship(name), pose)
        elif what == "fuego": r = A.tilt(A.body(name, mode, pose[0]), pose[1])
        elif what == "todo": r = A.tilt(A.head(name, mode)+A.body(name, mode, pose), pose)
        else: r = A.head(name, mode) if what == "cabeza" else A.body(name, mode, pose)
        draw(r if g > 0 else A.flip(r), 1, 15, 5, [gr, pl], 50)
        if iv[0][0] > .02: trig(1, 1049, f"51,@G{gr}@,56,0")
        for t0, t1 in iv:
            if t0 > .02: trig(X(t0), 1049, f"51,@G{gr}@,56,1")
            if t1 < END-.02: trig(X(t1+1/240), 1049, f"51,@G{gr}@,56,0")
    print("  objetos y triggers de las dokis:", moving+len(out))
    print("  poses:", len(spans), {" ".join(map(str, k)): len(v) for k, v in spans.items()})
    at = lambda t: next(q[1] for q in path if q[0] >= t)+15        # los portales van en la trayectoria, no en el suelo
    modes = [(SHIP[0], 13), (SHIP[1], 12), (WAVE[0][2], 12)]+[(w[0], 660) for w in WAVE]+[(w[0], 1331) for w in SPIDER]
    for t, i in modes+[(t, {.5: 200, 1: 201, 2: 202, 3: 203}[v]) for t, v in SPEEDS[1:]]:
        y = at(t)
        if y > 150 and (t, i) in modes: sys.exit(f"portal {i} demasiado alto")
        out.append(f"1,{i},2,{X(t):.3f},3,{max(45, y):.1f},20,1,64,1,67,1;")
    # --- golpes: destello en las líneas, temblor en los fuertes
    for i, t in enumerate(sorted([.07]+clicks+[g[0] for g in GATES])): flash(t, neon, cols[i % 4])
    for t in (6.97, 7.45, 10.26, 13.74, 16.95, 18.32, 21.16, 22.68, 24.41): trig(X(t), 1520, "75,2,84,0,10,0.2")
    trig(X(END), 1049, f"51,@G{cam}@,56,1")
    text = f"GDANIM1 {ng} {END:.3f}\n" + "".join(out); open(a.out, "w").write(text)
    print(f"{len(out)} objetos (video {vid}), {ng} grupos, {len(text)//1024} KB; objetos que se mueven a la vez, máximo {max(n)}")
if __name__ == "__main__": main()
