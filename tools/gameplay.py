"""Motor de gameplay: simula cubo (con gravedad, orbes y dash), araña y wave a 240 pasos/s, y genera secciones
cuyos toques caen en golpes de audio dados. Altura "local": distancia a la superficie hacia la que cae el jugador."""
import multiprocessing, random, sys

C = 240.0                                  # altura del techo; con gravedad invertida se camina por él
#        velocidad: unidades/s, impulso y gravedad del cubo (constantes del juego)
SP = {.5: (251.160093, 10.620032, .940199), 1: (311.580093, 11.180032, .958199), 2: (387.420132, 11.420032, .957199), 3: (468.000072, 11.230032, .961199)}
SEG = []                                   # (t, x, velocidad)
def set_speeds(lst):
    SEG.clear(); x = 0.0
    for i, (t, s) in enumerate(lst):
        if i: x += (t-lst[i-1][0])*SP[lst[i-1][1]][0]
        SEG.append((t, x, s))
def seg(t):
    r = SEG[0]
    for q in SEG:
        if q[0] <= t: r = q
    return r
def X(t): a = seg(t); return a[1]+(t-a[0])*SP[a[2]][0]
def T(x):
    r = SEG[0]
    for q in SEG:
        if q[1] <= x: r = q
    return r[0]+(x-r[1])/SP[r[2]][0]
def speed(t): return SP[seg(t)[2]][0]
def phys(t): _, j, g = SP[seg(t)[2]]; return j*54, g*2916.0      # impulso (u/s) y gravedad (u/s2)
KIND = {"amarillo": 1.0, "rosa": .72, "rojo": 1.38, "verde": 1.0}
PAD = {"pad_amarilla": 864.0, "pad_rosa": 561.6}      # impulso de las almohadillas (16 y 16*.65 por paso)

def cube(sec, world, ev, y=0.0, stop=None):
    """world=(sólidos (x0,x1,y0,y1), pinchos (x, lado, base), orbes y pads (x,y,tipo), sierras (x,y,radio)); ev=[(t, 'c'|'r')]. Devuelve (error, recorrido)."""
    solids, spikes, orbs, saws = world; pads = [o for o in orbs if o[2] in PAD]; orbs = [o for o in orbs if o[2] not in PAD]; wi = 0; t, end = sec; end = stop or end; v = 0.0; g = 1; k = 0; dt = 1/240; used = set(); path = []; dash = False; pi = si = 0
    xs = SEG and X(t); G = phys(t)[1]; n = 0
    while t < end:
        t += dt; n += 1
        if n % 6 == 1: S = speed(t); G = phys(t)[1]
        xs += S*dt; x = xs; ly = y if g > 0 else C-30-y
        if not dash: v -= G*dt
        else: v = 0.0
        ny = ly+v*dt; floor = 0.0 if g > 0 else -1e9
        while pi < len(solids) and solids[pi][1] < x-400: pi += 1
        for x0, x1, y0, y1 in solids[pi:pi+14]:
            if x+15 > x0 and x-15 < x1:
                h, lo = (y1, y0) if g > 0 else (C-y0, C-y1)
                if ly >= h-10: floor = max(floor, h)
                elif ly+30 > lo+2: return f"choca en {t:.2f}", path
        for p in pads:
            if p not in used and abs(p[0]-x) < 27 and -12 < ny-(p[1] if g > 0 else C-p[1]) <= 4: used.add(p); v = PAD[p[2]]; floor = -1e9; dash = False
        ground = ny <= floor
        if ground: ny, v = floor, 0.0
        if ny < -50: return f"cae al vacío en {t:.2f}", path
        ly = ny; y = ly if g > 0 else C-30-ly
        while k < len(ev) and t >= ev[k][0]:
            kind = ev[k][1]; k += 1
            if kind == "r": dash = False; continue
            o = next((o for o in orbs if o not in used and abs(o[0]-x) < 32 and abs(o[1]-(y+15)) < 32), None); J = phys(t)[0]
            if o:
                used.add(o)
                if o[2] == "dash": dash = True; v = 0.0
                elif o[2] == "arana":           # al instante a la otra superficie
                    g = -g; y = 0.0 if g > 0 else C-30.0; v = 0.0
                else:
                    v = J*KIND[o[2]]
                    if o[2] == "verde": g = -g
            elif ground: v = J
            else: return f"toque en el aire en {t:.2f}", path
        while si < len(spikes) and spikes[si][0] < x-60: si += 1
        for sx, side, b in spikes[si:si+12]:
            if abs(sx-x) < 20:
                a = y-b if side > 0 else b-30-y
                if -30 < a < 21: return f"pincho en {t:.2f}", path
        while wi < len(saws) and saws[wi][0] < x-60: wi += 1
        for sx, sy, r in saws[wi:wi+8]:
            if max(abs(sx-x)-15, 0)**2+max(abs(sy-y-15)-15, 0)**2 < r*r: return f"sierra en {t:.2f}", path
        path.append((t, y, "cubo", g))
    return None, path

def cube_gen(sec, clicks, dashes, rng):
    t0, end = sec; n = len(clicks); steps = [0]; LIM = 195
    def go(i, tt, y0, j, h, g, last):
        steps[0] += 1
        if steps[0] > 900: return None
        G = phys(tt)[1]; J = phys(tt)[0]; t2 = clicks[i+1] if i+1 < n else None; opts = []; y = lambda t: y0+j*(t-tt)-G*(t-tt)**2/2
        if y0+(j*j/2/G if j > 0 else 0) > LIM: return None
        need = t2 or end
        for c in (0, 30, 60, 90, 120):
            q = j*j-2*G*(c-y0)
            if q <= (330**2 if j else 250**2): continue
            tl = tt+(j+q**.5)/G
            if need-tl >= .04 and (t2 or (c == 0 and g > 0)): opts.append(("suelo", c, tl))
        if t2 is None and not opts: return None
        rng.shuffle(opts); opts.sort(key=lambda o: o[1] == h or o[1] == 0 and rng.random() < .5)
        if t2 in dashes: opts = []
        if t2 and t2 not in dashes and i+2 < n and t2-tt > .15:
            vy = j-G*(t2-tt); c = y(t2)-4
            if vy < -150 and c > -8 and rng.random() < .45:         # rebote: la almohadilla está donde cae en el golpe
                kd = rng.choice(["pad_rosa", "pad_rosa", "pad_amarilla"]); tl = t2
                if c < 14: c = 0.0; tl = tt+(j+(j*j-2*G*(4-y0))**.5)/G
                if c < 95: opts.insert(0, ("pad", kd, c, tl))
            if y(t2) > 30 and clicks[i+2]-t2 > .16 and clicks[i+2] not in dashes and last != "arana" and rng.random() < .3: opts.insert(0, ("arana",))
        if t2 and t2-tt > .13 and 12 < y(t2) < 165 and j-G*(t2-tt) > -650:
            if t2 in dashes: o = [("orbe", "dash")] if y(t2) > 45 else []
            else:
                o = [("orbe", k) for k in ("amarillo", "rosa", "rojo", "verde", "verde")]; rng.shuffle(o); o.sort(key=lambda q: q[1] == last)
            opts = o+opts if rng.random() < .62 else opts+o
        for o in opts:
            if o[0] == "suelo":
                r = go(i+1, t2, o[1], phys(t2)[0], o[1], g, last) if t2 else []; me = ("suelo", tt, o[2], y0, j, g, o[1], t2)
            elif o[0] == "pad": r = go(i+1, o[3], o[2]+4, PAD[o[1]], h, g, o[1]); me = ("pad", tt, o[3], y0, j, g, o[1], o[2])
            elif o[0] == "arana": t3 = clicks[i+2]; r = go(i+2, t3, 0.0, phys(t3)[0], 0, -g, "arana"); me = ("arana", tt, t2, y0, j, g, t3)
            elif o[1] == "dash":
                tr = dashes[t2]; r = go(i+1, tr, y(t2), 0.0, h, g, last); me = ("dash", tt, t2, y0, j, g, tr)
            elif o[1] == "verde": r = go(i+1, t2, C-30-y(t2), J, None, -g, "verde"); me = ("orbe", tt, t2, y0, j, g, "verde")
            else: r = go(i+1, t2, y(t2), J*KIND[o[1]], h, g, o[1]); me = ("orbe", tt, t2, y0, j, g, o[1])
            if r is not None: return [me]+r
        return None
    seq = go(0, clicks[0], 0.0, phys(clicks[0])[0], 0, 1, None)
    if seq is None: return None
    sup = [(X(t0)-200, X(clicks[0])+26, 0, 1, clicks[0])]; orbs, arcs, pads = [], [], []
    for q in seq:
        kind, a, b, y0, j, g = q[:6]; arcs.append((a, b, y0, j, g)); G = phys(a)[1]; yb = y0+j*(b-a)-G*(b-a)**2/2; real = yb+15 if g > 0 else C-15-yb
        if kind == "pad":
            c = q[7]; orbs.append((X(b)+4, c if g > 0 else C-c, q[6])); sup.append((X(b)-18, X(b)+34, c, g, b)); pads.append(b)
        elif kind == "arana": orbs.append((X(b), real, "arana")); sup.append((X(b)-60, X(q[6])+26, 0, -g, b)); arcs.append((b, q[6], 0.0, None, -g))
        elif kind == "orbe": orbs.append((X(b), real, q[6]))
        elif kind == "dash": orbs.append((X(b), real, "dash")); arcs.append((b, q[6], yb, None, g))
        else: x0 = X(b)-15; sup.append((x0, max(X(q[7])+26 if q[7] else X(end)+60, x0+60), q[6], g, q[7] or b))
    def at(x):
        t = T(x)
        for a, b, y, j, g in arcs:
            if a <= t <= b: return (y if j is None else y+j*(t-a)-phys(a)[1]*(t-a)**2/2), g
        return -1, 0
    solids = [(a, b, 0, h) if g > 0 else (a, b, C-h, C+60) for a, b, h, g, _ in sup if h > 0]; hits = {(a, b): t for a, b, h, g, t in sup}
    inv = [(X(a), X(b)) for a, b, _, _, g in arcs if g < 0]; inv += [(a, b) for a, b, h, g, _ in sup if g < 0]; inv.sort(); base = []
    for a, b in inv:                      # techo continuo donde la gravedad está invertida
        if base and a-50 <= base[-1][1]: base[-1][1] = max(base[-1][1], b+50)
        else: base.append([a-50, b+50])
    solids += [(a, b, C, C+60) for a, b in base]; spikes = []; x = X(clicks[0])+40
    while x < X(end)-20:
        (ya, ga), (yb, gb) = at(x-24), at(x+24); g = at(x)[1]
        if g and ga == gb == g and min(ya, yb) > 38 and not any(a-27 < x < b+27 for a, b, h, s, _ in sup if s == g): spikes.append((x, g, 0 if g > 0 else C))
        x += 30
    pads = [min(clicks, key=lambda c: abs(c-b)) for b in pads]
    return (sorted(solids), sorted(spikes), orbs, []), hits, sum(q[6] == "verde" for q in seq if q[0] == "orbe"), [c for c in clicks if c not in pads]

def fly(aim, y, v=0.0, look=14):
    """Vuelo real de la nave con el piloto del mod (src/ui/Auto.cpp): aim = [(t, altura)] a 240 pasos/s. Medido con las autopruebas de v8 y v10 (±8)."""
    F = phys(aim[0][0])[1]; last = y; out = []
    for t, want in aim:
        hold = y+(y-last)*look < want; last = y
        a = F*(.5 if v <= 0 else .4) if hold else -F*(.48 if v > 0 else .32)
        v = max(-345.6, min(432.0, v+a/240)); y += v/240
        if y <= 0: y = 0.0; v = max(0.0, v)
        out.append((t, y))
    return out
def pilot(want, y, v):
    """Lo que hay que pedirle al piloto para que vuele cerca de want: se adelanta y corrige lo que se desvía."""
    best = None; aim = [q[1] for q in want]; n = len(want)
    for lead in (10, 18, 26, 34):
        cur = aim[:]
        for _ in range(60):
            f = fly([(q[0], c) for q, c in zip(want, cur)], y, v); e = [a[1]-b[1] for a, b in zip(f, want)]; m = max(map(abs, e[60:]))
            if best is None or m < best[0]: best = (m, [(q[0], c) for q, c in zip(want, cur)], f)
            cur = [max(-20.0, min(240.0, c-.25*e[min(n-1, i+lead)])) for i, c in enumerate(cur)]
    return best

def events(clicks, dashes): return sorted([(t, "c") for t in clicks]+[(r, "r") for r in dashes.values()])
def windows(sec, world, ev, lim=120, step=10):
    out = []
    for i in range(len(ev)):
        r = []
        for sg in (-1, 1):
            m = 0
            while m < lim:
                e = ev[:]; e[i] = (e[i][0]+sg*(m+step)/1000, e[i][1])
                if (i and e[i][0] <= e[i-1][0]) or (i+1 < len(e) and e[i][0] >= e[i+1][0]): break
                if cube(sec, world, e, stop=min(sec[1], ev[min(i+3, len(ev)-1)][0]+.5))[0]: break
                m += step
            r.append(m)
        out.append(tuple(r))
    return out
def variants(sec, world, ev, tol):
    """Recorridos de quien toca un poco antes o después: lo que debe seguir pudiéndose pasar."""
    out = []
    for i in range(-1, len(ev)):
        for d in (-tol, tol) if i >= 0 else (0, -tol*.6, tol*.6):
            e = [(t+(d if i < 0 or k == i else 0)-(.09 if i == k and d < 0 and q == "r" else 0), q) for k, (t, q) in enumerate(ev)]
            err, p = cube(sec, world, e, stop=sec[1] if i < 0 else min(sec[1], ev[min(i+3, len(ev)-1)][0]+.5))
            if not err or i >= 0: out.append(p)
    return out
def hug(paths, world, x0, x1, rng):
    """Cierra el espacio libre: sierras, columnas con pinchos y bloques colgantes pegados al recorrido, sin tocar ninguna variante."""
    import numpy as np
    pts = np.array([(X(t), y) for p in paths for (t, y, *_), (_, z, *_) in zip(p, p[1:]) for y in ([y] if abs(z-y) < 60 else np.arange(min(y, z), max(y, z), 12))])
    solids, spikes, orbs, saws = [list(q) for q in world]; add = []; x = x0; side = 1
    def far(x, y, r): return not len(pts) or (np.maximum(abs(pts[:, 0]-x)-15, 0)**2+np.maximum(abs(pts[:, 1]+15-y)-15, 0)**2).min() > (r+5)**2
    def clear(x, w, a, b): return all(q[1] < x-w or q[0] > x+w or q[3] < a or q[2] > b for q in solids) and all(abs(o[0]-x) > w+20 or not a-24 < o[1] < b+24 for o in orbs)
    while x < x1:
        near = pts[abs(pts[:, 0]-x) < 42]; x += 30
        if not len(near): continue
        cx = x-30; lo, hi = near[:, 1].min(), near[:, 1].max()+30; side = -side
        for s in (side, -side):
            kind = rng.choice(["sierra", "bloque", "bloque"]); done = False
            if kind == "bloque" and s < 0 and lo > 62:                  # columna con pincho encima
                h = (lo-34)//10*10
                if clear(cx, 17, 0, h+28): solids.append((cx-15, cx+15, 0, h)); spikes.append((cx, 1, h)); add.append((cx-15, cx+15)); done = True
            if kind == "bloque" and s > 0 and hi < 205 and not done:    # bloque colgante con pincho debajo
                b = -(-(hi+34)//10)*10
                if clear(cx, 17, b-28, 330): solids.append((cx-15, cx+15, b, max(b+30, 270))); spikes.append((cx, -1, b)); done = True
            if not done:
                r = rng.choice([12, 21.6]); y = lo-r-6 if s < 0 else hi+r+6
                if 8 < y < 250 and far(cx, y, r) and clear(cx, r, y-r, y+r) and all((q[0]-cx)**2+(q[1]-y)**2 > (r+q[2]+16)**2 for q in saws): saws.append((cx, y, r)); done = True
            if done: x += rng.choice([15, 15, 30]); break
    spikes = [q for q in spikes if not any(a-14 < q[0] < b+14 and q[2] == 0 and q[1] > 0 for a, b in add)]
    return (sorted(solids), sorted(spikes), orbs, sorted(saws))
def cube_try(arg):
    (t0, clicks, dashes, end), segs, seed, tol = arg; set_speeds(segs); rng = random.Random(seed); r = cube_gen((t0, end), clicks, dashes, rng)
    if not r: return None
    w, _, flips, taps = r; ev = events(taps, dashes)
    if cube((t0, end), w, ev)[0]: return None
    for i in range(len(ev)):
        for d in (-tol, tol):
            e = ev[:]; e[i] = (e[i][0]+d, e[i][1])
            if cube((t0, end), w, e, stop=min(end, ev[min(i+3, len(ev)-1)][0]+.5))[0]: return None
    kinds = [o[2] for o in w[2]]
    return len(set(kinds))*2.5+min(3, sum(k in PAD for k in kinds))*1.5+min(2, kinds.count("arana"))*2+min(flips, 5)*1.2+len([s for s in w[0] if s[3]-s[2] != 60])*.6-sum(a == b for a, b in zip(kinds, kinds[1:]))*.8, seed
def cube_best(sec, segs, pool, n=2400):
    for tol in (.035, .03, .025):       # se queda con la tolerancia más amplia que tenga solución
        ok = [r for r in pool.imap_unordered(cube_try, [(sec, segs, s, tol) for s in range(n)], 40) if r]
        if ok: break
    if not ok: sys.exit(f"cubo desde {sec[0]}: ninguna combinación válida")
    print(f"  cubo {sec[0]:.2f}-{sec[3]:.2f} s: {len(ok)} de {n} combinaciones válidas (±{tol*1000:.0f} ms)"); return cube_gen((sec[0], sec[3]), sec[1], sec[2], random.Random(max(ok)[1]))

def spider_gen(sec, rng):
    """Cada toque cambia de superficie al instante. Donde el jugador no está, hay pinchos."""
    t0, clicks, end = sec; ts = [t0]+clicks+[end]; sup = []; g = 1; inner = []
    for i, (a, b) in enumerate(zip(ts, ts[1:])):
        m = lambda t: .055*speed(t)+10; h = 0 if i in (0, len(ts)-2) else rng.choice([0, 30, 30, 60])
        x0 = X(a)-(m(a) if i else 60); x1 = X(b)+(m(b) if i < len(ts)-2 else 60); prev = next((s for s in reversed(sup) if s[3] == g), None)
        if prev and x0 < prev[1]+20:            # vuelve al mismo soporte: pinchos encima, donde estaría quien no tocara
            p, q = X(ts[i-1]), X(a); n = max(1, int((q-p-2*(20+.05*speed(a)))//30)+1); h = prev[2]
            inner += [((p+q)/2+30*(j-(n-1)/2), g, h if g > 0 else C-h) for j in range(n)]
            sup[sup.index(prev)] = (prev[0], x1, h, g, prev[4])
        else: sup.append((x0, x1, h, g, a if i else clicks[0]))
        g = -g
    solids = [(a, b, 0, h) if g > 0 else (a, b, C-h, C+60) for a, b, h, g, _ in sup if h]; solids.append((X(clicks[0])-60, X(end)+10, C, C+60)); spikes = []
    for g in (1, -1):
        s = [q for q in sup if q[3] == g]
        gaps = [(p[1], q[0]) for p, q in zip(s, s[1:])]
        if g < 0: gaps = [(X(clicks[0])-60, s[0][0])]+gaps+[(s[-1][1], X(end)-10)]
        for a, b in gaps:
            n = max(1, round((b-a)/30)); spikes += [((a+b)/2+30*(i-(n-1)/2), g, 0 if g > 0 else C) for i in range(n)]
    return (sorted(solids), sorted(spikes+inner), [], []), {(a, b): t for a, b, h, g, t in sup}
def spider_forced(sec, world):
    """Toques que sobran: los que, al saltárselos, dejan llegar vivo al siguiente."""
    c = sec[1]; return [t for i, t in enumerate(c) if not spider(sec, world, c[:i], c[i+1] if i+1 < len(c) else sec[2])[0]]
def spider(sec, world, clicks, stop=None):
    solids, spikes, *_ = world; t0, _, end = sec; g = 1; k = 0; t = t0; path = []; y = 0.0
    def sup(x, g): return max([0.0]+[(s[3] if g > 0 else C-s[2]) for s in solids if x+13 > s[0] and x-13 < s[1] and (s[2] == 0) == (g > 0)])
    h = 0.0
    while t < (stop or end):
        t += 1/240; x = X(t); n = sup(x, g)
        if n > h+10: return f"choca en {t:.2f}", path
        h = max(n, h-900/240)                 # cae al bajar de un bloque
        if k < len(clicks) and t >= clicks[k]: k += 1; g = -g; h = sup(x, g)
        for sx, side, b in spikes:
            b = b if side > 0 else C-b
            if side == g and abs(sx-x) < 20 and b-28 < h < b+21: return f"pincho en {t:.2f}", path
        path.append((t, h if g > 0 else C-30-h, "arana", g))
    return None, path
def spider_windows(sec, world):
    out = []; c = sec[1]
    for i in range(len(c)):
        r = []
        for sg in (-1, 1):
            m = 0
            while m < 120:
                e = c[:]; e[i] += sg*(m+10)/1000
                if (i and e[i] <= e[i-1]) or (i+1 < len(e) and e[i] >= e[i+1]) or spider(sec, world, e, min(sec[2], c[min(i+2, len(c)-1)]+.1))[0]: break
                m += 10
            r.append(m)
        out.append(tuple(r))
    return out
