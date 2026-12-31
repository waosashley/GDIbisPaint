#!/usr/bin/env python3
"""Nivel jugable con el video de fondo: los saltos caen en golpes del audio.
  python3 tools/nivel_wafers.py video_12fps.mp4 nivel.gdanim [recorrido.json]
El video va por escenas: cada una espera en el punto del nivel donde le toca y avanza pegada al jugador."""
import argparse, json, multiprocessing, random, sys
import video2gd as V

CAM = 75.0       # el centro de la pantalla va 75 unidades por delante del jugador
CY = 110.0       # centro vertical fijo de la cámara (el suelo está en 0)
WIDE = 640.0; DIM = .74
END = 25.7
S1, S2, FAST = V.SPEED, 387.420132, 6.80      # velocidad normal, rápida (portal 2x) y cuándo cambia
def X(t): return t*S1 if t < FAST else FAST*S1+(t-FAST)*S2
def T(x): return x/S1 if x < FAST*S1 else FAST+(x-FAST*S1)/S2
def speed(t): return S1 if t < FAST else S2

# Golpes del audio (sílabas y notas). Cada toque cae en uno.
CUBE = [(0.0, [.62, 1.02, 1.53, 1.97, 2.50, 3.02, 3.42, 3.87, 4.15, 4.65, 5.15, 5.53, 5.97, 6.28, 6.58, 6.97, 7.45, 7.74, 8.06, 8.32, 8.59, 9.07, 9.40, 9.75], 10.12),
        (13.45, [13.74, 14.02, 14.37, 14.66, 15.06, 15.41, 15.73, 16.09, 16.44], 16.95),
        (20.60, [21.16, 21.42, 21.88, 22.23], 22.60)]
WAVE = [(10.12, [10.26, 10.50, 11.00, 11.46, 11.86, 12.17, 12.51], 13.45), (22.60, [22.68, 23.12, 23.35, 23.51, 23.81, 24.20, 24.41, 24.67, 25.01, 25.28], END)]
SHIP = (16.95, 20.60)
GATES = [(17.40, 15), (17.85, 75), (18.32, 105), (18.72, 60), (19.08, 105), (19.36, 75), (19.76, 30), (20.11, 60), (20.39, 0)]   # t, suelo; hueco de 120
GAP = 120
G, J = .958199*.81*3600, 11.180032*.9*60      # cubo: unidades/s2 y unidades/s
PINK = .72

def cube_run(sec, lay, ck, y=0.0):
    """Física del cubo a 240 pasos/s. sec=(inicio, fin); lay=(plataformas, pinchos, orbes); ck=toques."""
    plats, spikes, orbs = lay; t, end = sec; v = 0.0; k = 0; dt = 1/240; used = set(); path = []; pi = si = 0
    while t < end:
        t += dt; x = X(t); v -= G*dt; ny = y+v*dt; floor = 0.0
        while pi < len(plats) and plats[pi][1] < x-20: pi += 1
        for x0, x1, h in plats[pi:pi+3]:
            if x+15 > x0 and x-15 < x1:
                if y >= h-10: floor = max(floor, h)
                else: return f"choca con plataforma en {t:.2f}", path
        ground = ny <= floor
        if ground: ny, v = floor, 0.0
        y = ny
        while k < len(ck) and t >= ck[k]:
            k += 1; o = next((o for o in orbs if o not in used and abs(o[0]-x) < 32 and abs(o[1]-(y+15)) < 32), None)
            if o: used.add(o); v = o[2]
            elif ground: v = J
            else: return f"toque en el aire en {t:.2f}", path
        while si < len(spikes) and spikes[si][0] < x-25: si += 1
        for sx, b in spikes[si:si+3]:
            if abs(sx-x) < 20 and y < b+21 and y+30 > b+5: return f"pincho en {t:.2f}", path
        path.append((t, y, "cubo"))
    return None, path

def cube_gen(sec, clicks, rng):
    """Monta una sección: salto si está apoyado, orbe si va por el aire. Los huecos se llenan de pinchos."""
    t0, end = sec; n = len(clicks); steps = [0]
    def go(i, y0, j, h):
        """Desde el toque i a la altura y0 con impulso j. Devuelve la lista de piezas o None."""
        steps[0] += 1
        if steps[0] > 1500: return None
        tt = clicks[i]; t2 = clicks[i+1] if i+1 < n else None; y = lambda t: y0+j*(t-tt)-G*(t-tt)**2/2; opts = []
        for c in (0, 30, 60, 90, 120):
            q = j*j-2*G*(c-y0)
            if q > 330**2 and (t2 or end)-(tt+(j+q**.5)/G) >= .04 and (t2 or c == 0): opts.append(("suelo", c, tt+(j+q**.5)/G))
        if t2 is None and not opts:
            return [("fin", tt, end, y0, j)] if end < 13 or end > 20 else None      # entra volando al portal de wave
        rng.shuffle(opts)
        if h is not None and rng.random() < .7: opts.sort(key=lambda o: o[1] == h)
        if t2 and t2-tt > .15 and 6 < y(t2) < 150 and j-G*(t2-tt) > -640:
            o = [("orbe", J), ("orbe", J*PINK)]; rng.shuffle(o); opts = o+opts if rng.random() < .45 else opts+o
        for o in opts:
            if o[0] == "suelo": r = go(i+1, o[1], J, o[1]) if t2 else []; me = ("suelo", tt, o[2], y0, j, o[1], t2)
            else: r = go(i+1, y(t2), o[1], h); me = ("orbe", tt, t2, y0, j, o[1])
            if r is not None: return [me]+r
        return None
    seq = go(0, 0.0, J, 0)
    if seq is None: return None
    sup = [[X(t0)-200, X(clicks[0])+26, 0]]; orbs = []; arcs = [q[1:5] for q in seq]
    for q in seq:
        if q[0] == "orbe": d = q[2]-q[1]; orbs.append((X(q[2]), q[3]+q[4]*d-G*d*d/2+15, q[5]))
        elif q[0] == "suelo": x0 = X(q[2])-15; sup.append([x0, max(X(q[6])+26 if q[6] else X(end)+200, x0+60), q[5]])
    def at(x):
        t = T(x)
        for a, b, y, j in arcs:
            if a <= t <= b: return y+j*(t-a)-G*(t-a)**2/2
        return -1
    spikes, plats = [], []
    i = 0
    while i < len(sup)-1:
        a, b = sup[i], sup[i+1]; base = 0; lo, hi = a[1]+12, b[0]-12
        if a[2] == b[2] and a[2] and rng.random() < .6: base = a[2]; b[0] = a[0]; a[2] = -1; lo += 6; hi -= 6    # misma altura: una sola plataforma con pinchos encima
        elif a[2] == b[2] == 0: lo += 14; hi -= 14
        n = int((hi-lo)//30)
        if n > 0:
            m = (lo+hi)/2; xs = [m+30*(j-(n-1)/2) for j in range(n)]
            xs = [x for x in xs if min(at(x-24), at(x+24)) > base+38]
            if base or a[2] == b[2] == 0: xs = xs[max(0, (len(xs)-3)//2):][:3]
            spikes += [(x, base) for x in xs]
        i += 1
    plats = [tuple(p) for p in sup if p[2] > 0]
    return sorted(plats), sorted(spikes), orbs

def windows(sec, lay, clicks):
    """Cuánto se puede adelantar o atrasar cada toque sin morir (ms)."""
    out = []
    for i in range(len(clicks)):
        r = []
        for sg in (-1, 1):
            m = 0
            while m < 120:
                ck = clicks[:]; ck[i] += sg*(m+10)/1000
                w = (sec[0] if i < 2 else clicks[i-2]-.001, min(sec[1], clicks[i+3]-.02 if i+3 < len(clicks) else sec[1]))
                if cube_run(sec, lay, ck)[0]: break
                m += 10
            r.append(m)
        out.append(tuple(r))
    return out

def cube_try(arg):
    (t0, ck, end), seed = arg; rng = random.Random(seed); lay = cube_gen((t0, end), ck, rng)
    if not lay: return None
    e, pt = cube_run((t0, end), lay, ck)
    if e or pt[-1][1] > 110: return None       # muy alto para el portal: movería el suelo del modo siguiente
    for i in range(len(ck)):           # descarta pronto si un toque no perdona 30 ms por lado
        for d in (-.03, .03):
            c = ck[:]; c[i] += d
            if cube_run((t0, end), lay, c)[0]: return None
    hs = [p[2] for p in lay[0]]; div = len(set(hs))+sum(a != b for a, b in zip(hs, hs[1:]))*.4
    return min(len(lay[2]), len(ck)*.45)*1.0+div+len(lay[1])*.06, seed

def cube_best(sec, pool, n=6000):
    ok = [r for r in pool.map(cube_try, [(sec, s) for s in range(n)], 50) if r]
    if not ok: sys.exit(f"ninguna combinación válida desde {sec[0]}")
    seed = max(ok)[1]; lay = cube_gen((sec[0], sec[2]), sec[1], random.Random(seed)); print(f"  cubo {sec[0]:.2f}-{sec[2]:.2f} s: {len(ok)} de {n} combinaciones válidas"); return lay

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
        path.append((t, y, "wave"))
    return None, path

def build():
    with multiprocessing.Pool() as pool: lays = [cube_best(s, pool) for s in CUBE]
    path = []; clicks = []; plats, spikes, orbs, pil = [], [], [], []
    def add(r):
        if r[0]: sys.exit("NO se puede pasar: "+r[0])
        path.extend(r[1])
    W = []; Y0 = []
    for sec, ci in zip(WAVE, (0, 2)):
        yc = cube_run((CUBE[ci][0], CUBE[ci][2]), lays[ci], CUBE[ci][1])[1][-1][1]; Y0.append(yc)
        tn = wave_gen(sec, max(0.0, yc-speed(sec[0])*(sec[1][0]-sec[0]))); ps = []
        for (a, ya), (b, yb), (c, yc) in zip(tn, tn[1:], tn[2:]):
            x = X(b); cy = yb+15
            if yb > ya: ps.append((x-40, x+40, cy+CLEAR, 300))
            elif cy-CLEAR > 6: ps.append((x-40, x+40, 0, cy-CLEAR))
        W.append((tn, ps)); pil += ps
    def cube(i, y=0.0):
        s = CUBE[i]; add(cube_run((s[0], s[2]), lays[i], s[1], y)); clicks.extend(s[1])
        w = windows((s[0], s[2]), lays[i], s[1])
        print("   ventana de cada toque (ms):", " ".join(f"-{a}/+{b}" for a, b in w)); print("   la más corta:", min(a+b for a, b in w))
        for q, z in zip((plats, spikes, orbs), lays[i]): q += z
    def wave(i):
        tn, ps = W[i]; add(wave_run(WAVE[i], tn, ps, y=Y0[i])); clicks.extend(q[0] for q in tn[:-1]); lim = []
        for k in range(len(tn)-1):
            m = 0
            while m < 150 and not wave_run(WAVE[i], tn, ps, (m+5)/1000, k, Y0[i])[0]: m += 5
            lim.append(m)
        print(f"  wave {i+1}: {len(tn)-1} giros, retraso máximo por giro (ms): {lim}")
    cube(0); wave(0); cube(1, path[-1][1])
    y = path[-1][1]; pts = [(SHIP[0], y)]+[(g, a+GAP/2-15) for g, a in GATES]+[(SHIP[1], 40)]; t = SHIP[0]
    while t < SHIP[1]:
        for (a, ya), (b, yb) in zip(pts, pts[1:]):
            if a <= t <= b: q = (t-a)/(b-a); path.append((t, ya+(yb-ya)*q*q*(3-2*q), "nave")); break
        t += 1/240
    cube(2, path[-1][1]); wave(1)
    print("recorrido completo: se pasa.", len(clicks), "toques,", len(orbs), "orbes,", len(spikes), "pinchos,", len(plats), "plataformas")
    return path, clicks, plats, spikes, orbs, pil

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("out"); ap.add_argument("path", nargs="?")
    ap.add_argument("--check", action="store_true"); ap.add_argument("--rows", type=int, default=112); ap.add_argument("--colors", type=int, default=26)
    a = ap.parse_args(); path, clicks, plats, spikes, orbs, pil = build()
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
    def solid(x0, x1, y0, y1, edge, g):
        cells = lambda a, b: [a+15+30*i for i in range(int((b-a)//30))]+([b-15] if (b-a) % 30 > .5 else []) if b-a >= 30 else [(a+b)/2]
        k = min(1, (y1-y0)/30)
        for x in cells(x0, x1):
            for y in cells(y0, y1): out.append(f"1,1,2,{x:.3f},3,{y:.3f},24,5,25,1,20,1,64,1,67,1" + (f",128,1,129,{k:.3f}" if k < 1 else "") + ";")
        box((x0+x1)/2, (y0+y1)/2, x1-x0, y1-y0, BLACK, 5, 2, [], 1)
        box((x0+x1)/2, edge, x1-x0, 4, NEON, 5, 4, [g], 1)
        for x in (x0+1, x1-1): box(x, (y0+y1)/2, 2, y1-y0, NEON, 5, 3, [g], 1)
    cols = [(255, 255, 90), (90, 235, 255), (150, 255, 130), (255, 255, 255)]
    def flash(t, g, c, hold=.05, fade=.3): trig(X(t), 1006, f"51,@G{g}@,52,1,45,0,46,{hold},47,{fade},7,{c[0]},8,{c[1]},9,{c[2]}")
    def lit(t):                 # el bloque que toca se enciende justo en su golpe
        g = group(); flash(t, g, cols[ng % 3], .12, .4); return g
    after = lambda x: min((c for c in clicks if X(c) > x), default=END)
    for x0, x1, h in plats: solid(x0, x1, 0, h, h-2, lit(max([c for c in clicks if X(c) <= x1], default=1)))
    for t, lo in GATES:
        x0 = X(t)-22; g = lit(t)
        if lo: solid(x0, x0+44, 0, lo, lo-2, g)
        solid(x0, x0+44, lo+GAP, 300, lo+GAP+2, g)
    for x0, x1, y0, y1 in pil: solid(x0, x1, y0, y1, y1-2 if y0 == 0 else y0+2, lit(T((x0+x1)/2)))
    for x, b in spikes: out.append(f"1,8,2,{x:.3f},3,{b+15},24,5,25,3,20,1,64,1,67,1;")
    for x, y, j in orbs: out.append(f"1,{36 if j == J else 141},2,{x:.3f},3,{y:.2f},20,1;")
    at = lambda t: next(q[1] for q in path if q[0] >= t)+15        # los portales van en la trayectoria, no en el suelo
    for t, i in ((FAST, 202), (SHIP[0], 13), (SHIP[1], 12), (WAVE[0][0], 660), (WAVE[1][0], 660), (WAVE[0][2], 12)):
        y = at(t); print(f"  portal {i} en {t:.2f} s, altura {y:.0f}")
        if y > 150 and i != 202: sys.exit("portal demasiado alto")
        out.append(f"1,{i},2,{X(t):.3f},3,{max(45, y):.1f},20,1;")
    # --- golpes: destello en las líneas, temblor en los fuertes
    for i, t in enumerate(sorted([.07]+clicks+[g[0] for g in GATES])): flash(t, neon, cols[i % 4])
    for t in (6.97, 7.45, 10.26, 13.74, 18.32, 21.16, 22.68, 24.41): trig(X(t), 1520, "75,2,84,0,10,0.2")
    trig(X(END), 1049, f"51,@G{cam}@,56,1")
    text = f"GDANIM1 {ng} {END:.3f}\n" + "".join(out); open(a.out, "w").write(text)
    print(f"{len(out)} objetos (video {vid}), {ng} grupos, {len(text)//1024} KB; objetos que se mueven a la vez, máximo {max(n)}")
if __name__ == "__main__": main()
