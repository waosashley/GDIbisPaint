#!/usr/bin/env python3
"""Nivel jugable con el video de fondo: los saltos caen en golpes del audio.
  python3 tools/nivel_wafers.py video_12fps.mp4 nivel.gdanim [recorrido.json]
El video va por escenas: cada una espera en el punto del nivel donde le toca y avanza pegada al jugador."""
import argparse, json, multiprocessing, os, random, sys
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
CUBE = [(0.0, [.62, 1.22, 1.53, 1.97, 2.19, 2.50, 3.87, 4.15, 4.50, 4.82, 5.15, 5.53, 5.97, 6.28], {2.50: 3.35}, 6.90),
        (13.15, [13.74, 14.02, 14.37, 14.66, 15.06, 15.41, 15.73, 16.44], {15.73: 16.09}, 16.95),
        (20.50, [21.16, 21.42, 21.71, 22.05], {}, 22.55)]
SPIDER = [(6.90, [6.97, 7.12, 7.45, 7.60, 7.74, 8.06, 8.32, 8.59, 9.07, 9.22, 9.48, 9.75], 10.12),
          (22.55, [22.68, 22.90, 23.12, 23.25, 23.51, 23.81, 24.02, 24.20], 24.30)]
WAVE = [(10.12, [10.26, 10.50, 11.00, 11.46, 11.86, 12.17, 12.51], 13.15), (24.30, [24.41, 24.67, 24.84, 25.01, 25.15, 25.28], END)]
SHIP = (16.95, 20.50)
GATES = [(17.40, 15), (17.85, 60), (18.32, 90), (18.72, 45), (19.08, 90), (19.36, 60), (19.76, 15), (20.11, 45), (20.39, 0)]   # t, suelo
GAP = 130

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

CLEAR = 36      # distancia del centro de la wave a la punta de cada pilar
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
    path, clicks, spikes, orbs, solids = [], [], [], [], []       # solids: (x0, x1, y0, y1, momento en que se enciende)
    def add(r):
        if r[0]: sys.exit("NO se puede pasar: "+r[0])
        path.extend(r[1])
    def world(w, hits):
        for q in w[0]: solids.append((*q, next((t for (a, b), t in hits.items() if a == q[0] and b == q[1]), None)))
        spikes.extend(w[1]); orbs.extend(w[2])
    with multiprocessing.Pool() as pool: cs = [P.cube_best(s, SPEEDS, pool) for s in CUBE]
    def cube(i):
        s = CUBE[i]; w, hits, flips = cs[i]; ev = P.events(s[1], s[2]); add(P.cube((s[0], s[3]), w, ev, max(0, path[-1][1]) if path and i != 0 else 0.0)); clicks.extend(s[1]); world(w, hits)
        r = P.windows((s[0], s[3]), w, ev); print(f"  cubo {i+1}: orbes {[o[2] for o in w[2]]}\n    ventanas (ms):", " ".join(f"-{a}/+{b}" for a, b in r), "| la más corta", min(a+b for a, b in r))
    def spider(i):
        s = SPIDER[i]
        for seed in range(300):
            w, hits = P.spider_gen(s, random.Random(seed)); r = P.spider(s, w, s[1])
            if r[0]: continue
            q = P.spider_windows(s, w)
            if min(min(a) for a in q) >= 40 and len({h[3]-h[2] for h in w[0]}) > 1: break
        else: sys.exit(f"araña {i+1}: sin combinación válida ({r[0]})")
        add(r); clicks.extend(s[1]); world(w, hits); print(f"  araña {i+1}: ventanas (ms):", " ".join(f"-{a}/+{b}" for a, b in q))
    def wave(i):
        s = WAVE[i]; tn = wave_gen(s, 0.0); ps = []
        for (a, ya), (b, yb), (c, yc) in zip(tn, tn[1:], tn[2:]):
            x = X(b); cy = yb+15
            if yb > ya: ps.append((x-40, x+40, cy+CLEAR, 300))
            elif cy-CLEAR > 6: ps.append((x-40, x+40, 0, cy-CLEAR))
        add(wave_run(s, tn, ps)); clicks.extend(q[0] for q in tn[:-1]); lim = []
        for k in range(len(tn)-1):
            m = 0
            while m < 150 and not wave_run(s, tn, ps, (m+5)/1000, k)[0]: m += 5
            lim.append(m)
        solids.extend((*p, T((p[0]+p[1])/2)) for p in ps); print(f"  wave {i+1}: {len(tn)-1} giros, retraso máximo (ms): {lim}")
    cube(0); spider(0); wave(0); cube(1)
    y = path[-1][1]; pts = [(SHIP[0], y)]+[(g, a+GAP/2-15) for g, a in GATES]+[(SHIP[1], 40)]; t = SHIP[0]
    while t < SHIP[1]:
        for (a, ya), (b, yb) in zip(pts, pts[1:]):
            if a <= t <= b: q = (t-a)/(b-a); path.append((t, ya+(yb-ya)*q*q*(3-2*q), "nave", 1)); break
        t += 1/240
    for t, lo in GATES:
        if lo: solids.append((X(t)-22, X(t)+22, 0, lo, t))
        solids.append((X(t)-22, X(t)+22, lo+GAP, 300, t))
    cube(2); spider(1); wave(1)
    # Soltar el dash antes de tiempo no debe matar: se quitan los últimos pinchos de debajo
    late = [(r-.13, r+.3) for c in CUBE for r in c[2].values()]; spikes[:] = [q for q in spikes if not any(a < T(q[0]) < b for a, b in late)]
    print("recorrido completo: se pasa.", len(clicks), "toques,", len(orbs), "orbes,", len(spikes), "pinchos,", len(solids), "bloques")
    return path, clicks, solids, spikes, orbs

def touches(path):
    """Toques para que el mod juegue el nivel solo: [x, 1 pulsar / 0 soltar], y la altura que debe seguir la nave (coordenadas del juego)."""
    rel = {t: r for c in CUBE for t, r in c[2].items()}; ev = []
    for sec in CUBE+SPIDER:
        for t in sec[1]: ev += [(t, 1), (rel.get(t, t+.05), 0)]
    for (t, y, m, _), (u, z, n, _) in zip(path, path[1:]):
        if n == "wave":
            d = int(z > y) if m == n else 0
            if d != (ev[-1][1] if ev and ev[-1][2:] else 0): ev.append((t, d, 1))
        elif m == "wave": ev.append((t, 0))
    ev.sort(key=lambda e: e[0]); nave = [q for q in path if q[2] == "nave"]
    return {"toques": [[round(X(e[0]), 2), e[1]] for e in ev], "nave": [[round(X(q[0]), 2), round(q[1]+105, 2)] for q in nave[::6]+nave[-1:]]}

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("out"); ap.add_argument("path", nargs="?")
    ap.add_argument("--check", action="store_true"); ap.add_argument("--rows", type=int, default=112); ap.add_argument("--colors", type=int, default=26)
    a = ap.parse_args(); path, clicks, solids, spikes, orbs = build()
    if a.path: json.dump(path, open(a.path, "w"))
    json.dump(touches(path), open(os.path.splitext(a.out)[0]+".toques.json", "w"))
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
    def solid(x0, x1, y0, y1, edge, g):
        cells = lambda a, b: [a+15+30*i for i in range(int((b-a)//30))]+([b-15] if (b-a) % 30 > .5 else []) if b-a >= 30 else [(a+b)/2]
        k = min(1, (y1-y0)/30)
        for x in cells(x0, x1):
            for y in cells(y0, y1): out.append(f"1,1,2,{x:.3f},3,{y:.3f},24,5,25,1,20,1,64,1,67,1,135,1" + (f",128,1,129,{k:.3f}" if k < 1 else "") + ";")
        roof = 5
        for x, y, w, h, c, z in A.block(x0, x1, y0, y1, y0 > 0, int(x0)//7): box(x, y, w, h, V.hsv(c), 5, z, [g] if z == roof and c != A.K else [], 1)
    cols = [(255, 255, 90), (90, 235, 255), (150, 255, 130), (255, 255, 255)]
    def flash(t, g, c, hold=.05, fade=.3): trig(X(t), 1006, f"51,@G{g}@,52,1,45,0,46,{hold},47,{fade},7,{c[0]},8,{c[1]},9,{c[2]}")
    def lit(t):                 # el bloque que toca se enciende justo en su golpe
        g = group(); flash(t, g, cols[ng % 3], .12, .4); return g
    for x0, x1, y0, y1, t in solids: solid(x0, x1, y0, y1, y1-2 if y0 == 0 else y0+2, lit(t) if t else neon)
    def draw(rs, x, y, z, groups, order=0):
        for dx, dy, w, h, c, q, *rot in rs: box(x+dx, y+dy, w, h, V.hsv(c), z, order+q, groups, 1, *rot)
    for i, (x, side) in enumerate(spikes):              # el pincho real va oculto; encima, un lápiz
        out.append(f"1,8,2,{x:.3f},3,{15 if side > 0 else P.C-15},6,{0 if side > 0 else 180},24,5,25,3,20,1,64,1,67,1,135,1;")
        r = A.pencil(i); draw(r if side > 0 else A.flip(r), x, 0 if side > 0 else P.C, 5, [], 10)
    ORB = {"amarillo": 36, "rosa": 141, "rojo": 1333, "verde": 1022, "dash": 1704}
    for x, y, k in orbs:                                # el orbe real va oculto; encima, un mango de su color
        out.append(f"1,{ORB[k]},2,{x:.3f},3,{y:.2f},20,1,64,1,67,1,36,1,135,1;"); g = group(); flash(T(x), g, (255, 255, 255), .03, .25); draw(A.mango(k), x, y, 5, [g], 20)
    for t0, t1 in [d for c in CUBE for d in c[2].items()]:      # línea del dash: mantener pulsado hasta el final
        y = next(q[1] for q in path if q[0] >= (t0+t1)/2)+15; x = X(t0)+34; e = X(t1)
        while x < e-8: box(x, y, 14, 4, V.hsv((60, 240, 180)), 5, 2, [], 1); x += 24
        box(e, y, 6, 26, V.hsv((60, 240, 180)), 5, 2, [], 1)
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
        t += 1/60 if any(a-.05 <= t <= c+.1 for a, _, c in SPIDER) else .08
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
