#!/usr/bin/env python3
"""Convierte un video de dibujos animados en una animación para Geometry Dash (.gdanim).

  python3 tools/video2gd.py video.mp4 salida.gdanim [--rows 128] [--colors 20]

Idea: en cada plano se separa lo que está quieto (se coloca una vez) de las zonas que cambian (boca, manos...).
Cada zona se reduce a unas pocas poses, y triggers Toggle muestran la pose que toca en cada momento.
Necesita ffmpeg y numpy."""
import argparse, multiprocessing, subprocess
import numpy as np

SPEED = 311.580093   # unidades por segundo del jugador a velocidad normal
VIEW = 320.0         # alto visible de la pantalla en unidades

def read(path, w, h, sel=""):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-vf", f"{sel}scale={w}:{h}:flags=area", "-vsync", "0", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                         stdout=subprocess.PIPE, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, h, w, 3)

def probe(path):
    o = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height,r_frame_rate", "-of", "csv=p=0", path],
                       stdout=subprocess.PIPE, check=True, text=True).stdout.strip().split(",")
    a, b = o[2].split("/")
    return int(o[0]), int(o[1]), int(a) / int(b)

def components(m):
    """Zonas conectadas (4 vecinos) de una máscara pequeña."""
    lab = np.zeros(m.shape, int); n = 0; H, W = m.shape
    for y, x in zip(*np.nonzero(m)):
        if lab[y, x]: continue
        n += 1; st = [(y, x)]; lab[y, x] = n
        while st:
            a, b = st.pop()
            for c, d in ((a+1, b), (a-1, b), (a, b+1), (a, b-1)):
                if 0 <= c < H and 0 <= d < W and m[c, d] and not lab[c, d]: lab[c, d] = n; st.append((c, d))
    return lab, n

def grow(m, r):
    for _ in range(r):
        p = np.pad(m, 1); m = p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]
    return m

def kmeans(px, k, it=25):
    # cada tono cuenta por la raíz de su área: los detalles pequeños también consiguen color
    key, inv, cnt = np.unique(px.astype(int)//10 @ np.array([1, 32, 1024]), return_inverse=True, return_counts=True)
    good = np.nonzero(cnt > 12)[0]; rng = np.random.default_rng(1)
    acc = np.stack([np.bincount(inv.ravel(), px[:, i]) for i in range(3)], 1)/cnt[:, None]
    px = np.repeat(acc[good], np.maximum(1, np.sqrt(cnt[good])).astype(int), 0).astype(np.float32)
    c = [px[rng.integers(len(px))]]
    d = ((px - c[0])**2).sum(1)
    for _ in range(k-1):
        c.append(px[rng.choice(len(px), p=d/d.sum())] if d.sum() > 0 else px[0]); d = np.minimum(d, ((px - c[-1])**2).sum(1))
    c = np.array(c)
    for _ in range(it):
        l = nearest(px, c)
        for i in range(k):
            if (l == i).any(): c[i] = np.median(px[l == i], 0)
    return c

def chroma(p):
    """Espacio donde el tono pesa más que el brillo: un iris celeste no debe acabar blanco."""
    p = np.asarray(p, np.float32); y = p @ np.array([.3, .59, .11], np.float32)
    return np.stack([y, (p[:, 0]-y)*1.5, (p[:, 2]-y)*1.5], 1)

def nearest(px, c):
    px, c = chroma(px), chroma(c); return ((px**2).sum(1)[:, None] - 2*px @ c.T + (c**2).sum(1)).argmin(1)

def to_cells(img, pal, ss, line):
    """Cada celda toma el color dominante: bordes limpios, sin tonos intermedios. Las líneas oscuras pesan más."""
    H, W = img.shape[:2]
    lab = nearest(img.reshape(-1, 3), pal).reshape(H//ss, ss, W//ss, ss).transpose(0, 2, 1, 3).reshape(H//ss, W//ss, -1)
    cnt = np.stack([(lab == i).sum(-1) for i in range(len(pal))], -1).astype(float)
    cnt[..., line] *= 1.6
    return cnt.argmax(-1)

def despeckle(c, k=4):
    """Quita motas de menos de k celdas (ruido de compresión) dándoles el color vecino más común."""
    c = c.copy(); H, W = c.shape; seen = np.zeros(c.shape, bool)
    for y in range(H):
        for x in range(W):
            if seen[y, x] or c[y, x] < 0: continue
            v = c[y, x]; st = [(y, x)]; seen[y, x] = True; comp = []; nb = {}
            while st:
                i, j = st.pop(); comp.append((i, j))
                for m, n in ((i+1, j), (i-1, j), (i, j+1), (i, j-1)):
                    if 0 <= m < H and 0 <= n < W:
                        if c[m, n] == v:
                            if not seen[m, n]: seen[m, n] = True; st.append((m, n))
                        elif c[m, n] >= 0: nb[c[m, n]] = nb.get(c[m, n], 0)+1
            if len(comp) < k and nb:
                w = max(nb, key=nb.get)
                for q in comp: c[q] = w
    return c

def cover(need, allow):
    """Rectángulos dentro de `allow` que cubren todo `need`, eligiendo el que más celdas nuevas tapa."""
    H, W = need.shape; need = need.copy(); out = []
    for y in range(H):
        x = 0
        while x < W:
            if not need[y, x]: x += 1; continue
            l = x
            while l > 0 and allow[y, l-1]: l -= 1
            r = x+1
            while r < W and allow[y, r]: r += 1
            best = (0, 0); d = 1; gain = 0; hist = []
            while True:
                hist.append(need[y+d-1])
                g = int(np.count_nonzero(need[y:y+d, l:r]))
                if g > best[0]: best = (g, l, r, d)
                if y+d >= H or not allow[y+d, x]: break
                row = allow[y+d]
                bad = np.nonzero(~row[l:x])[0]
                if len(bad): l = l+int(bad[-1])+1
                bad = np.nonzero(~row[x:r])[0]
                if len(bad): r = x+int(bad[0])
                d += 1
            _, l, r, d = best; sub = need[y:y+d, l:r]
            ys, xs = np.nonzero(sub)     # recorta lo que no aporta
            l2, r2, d2 = l+xs.min(), l+xs.max()+1, ys.max()+1
            need[y:y+d2, l2:r2] = False; out.append((int(l2), y, int(r2-l2), int(d2)))
            x = max(x, 0)
            if not need[y, x]: x += 1
    return out

def mesh(cell, free=None):
    """Capas: cada color puede extenderse por debajo de los que van encima. `free` = celdas que otra pieza tapará."""
    cols = [int(v) for v in np.unique(cell) if v >= 0]
    if free is None: free = np.zeros(cell.shape, bool)
    def build(order):
        out = []; above = (cell >= 0) | free
        for z, v in enumerate(order):
            own = cell == v
            rs = min((cover(own, above), [(y, x, h, w) for x, y, w, h in cover(own.T, above.T)]), key=len)
            out += [(x, y, w, h, v, z) for x, y, w, h in rs]; above = above & ~own
        return out
    area = {v: int((cell == v).sum()) for v in cols}
    best = build(sorted(cols, key=lambda v: -area[v])); order = sorted(cols, key=lambda v: -area[v])
    for i in range(len(order)-1):       # mejora local del orden de capas
        t = order[:]; t[i], t[i+1] = t[i+1], t[i]; r = build(t)
        if len(r) < len(best): best, order = r, t
    return best

def job(a): return mesh(a[0], a[1])

def hsv(c):
    r, g, b = [v/255 for v in c]; mx, mn = max(r, g, b), min(r, g, b); d = mx-mn
    h = 0 if d == 0 else 60*(((g-b)/d) % 6) if mx == r else 60*((b-r)/d+2) if mx == g else 60*((r-g)/d+4)
    h = round(h) % 360
    return f"{h-360 if h > 180 else h}a{(d/mx if mx else 0):.2f}a{mx:.2f}a0a0"

def cluster(frames, thr):
    """Agrupa cuadros casi iguales. Compara por bloques: una boca distinta cuenta aunque el resto no cambie.
    Devuelve la pose de cada cuadro y la media de cada pose (que además quita ruido)."""
    B = 12
    def small(f):
        h, w = f.shape[:2]; f = np.pad(f, ((0, -h % B), (0, -w % B), (0, 0)), mode="edge")
        return f.astype(np.float32)
    def dist(p, q):
        d = np.abs(p - q).max(-1); h, w = d.shape
        return d.reshape(h//B, B, w//B, B).mean((1, 3)).max()
    reps, sums, n, seq = [], [], [], []
    for f in frames:
        g = small(f); ds = [dist(g, r) for r in reps]
        i = int(np.argmin(ds)) if ds else -1
        if i < 0 or ds[i] > thr: reps.append(g); sums.append(f.astype(np.float32)); n.append(1); seq.append(len(reps)-1)
        else: sums[i] += f; n[i] += 1; seq.append(i)
    return seq, [s/k for s, k in zip(sums, n)]

def analyse(a, reuse=1e9):
    """Escenas, zonas y poses del video. `reuse`: segundos máximos para volver a usar una escena anterior."""
    vw, vh, fps = probe(a.video); ss = 3
    R = a.rows; C = round(R*vw/vh); F = read(a.video, C*ss, R*ss); N = len(F)
    px = VIEW/R
    cs_all = F.reshape(N, R, ss, C, ss, 3).mean((2, 4)).astype(np.float32)
    # Tramos: mientras la imagen se parezca a la del comienzo. Tramos parecidos = misma escena (se reutiliza).
    dist = lambda p, q: float(np.abs(p - q).mean())
    segs = [[0, 1]]
    for f in range(1, N):
        if dist(cs_all[f], cs_all[segs[-1][0]]) > a.cut: segs.append([f, f+1])
        else: segs[-1][1] = f+1
    scenes = []
    for s, e in segs:
        m = np.median(cs_all[s:e], 0)
        for sc in scenes:
            if s - sc[1][-1] <= reuse*fps and dist(sc[0], m) < a.cut*.6: sc[1] += range(s, e); break
        else: scenes.append([m, list(range(s, e))])
    pal = kmeans(np.concatenate([np.median(F[sc[1]], 0).reshape(-1, 3)[::7 if len(sc[1]) >= 8 else 60] for sc in scenes]), a.colors)
    if getattr(a, "extra", None):      # colores que no deben perderse (piel muy parecida al blanco, por ejemplo)
        ex = np.array(a.extra, np.float32); far = ((pal[:, None] - ex[None])**2).sum(-1).min(1) > 14**2
        pal = np.concatenate([pal[far], ex])
    line = int(pal.sum(1).argmin())
    print(f"{N} cuadros a {fps:g}/s, lienzo {C}x{R}, {len(segs)} tramos, {len(scenes)} escenas")

    def spans(fr):
        iv = []
        for f in fr:
            if iv and iv[-1][1] == f: iv[-1][1] = f+1
            else: iv.append([f, f+1])
        return iv
    jobs, meta = [], []
    for si, (_, fr) in enumerate(scenes):
        S = F[fr]; cs = cs_all[fr]
        if any(int(t*fps) in fr for t in a.fine):
            c0 = min(fr, key=lambda f: min(abs(f-t*fps) for t in a.fine))
            hi = read(a.video, C*2*ss, R*2*ss, f"select='between(n,{c0-2},{c0+2})',")
            jobs.append((despeckle(to_cells(np.median(hi, 0), pal, ss, line), 3), None)); meta.append((spans(fr), si, 0))
            print(f"  escena {si+1}: {len(fr)} cuadros desde {fr[0]/fps:.2f} s, detalle doble"); continue
        srt = np.sort(cs, 0); q = max(0, int(len(fr)*.01))
        move = grow((srt[len(fr)-1-q] - srt[q]).max(-1) > a.move, 1)
        if len(fr) < 8: move[:] = False       # un paso de un fundido: basta una imagen
        lab, n = components(move)
        med = np.median(S, 0); base = despeckle(to_cells(med, pal, ss, line)); mc = med.reshape(R, ss, C, ss, 3).mean((1, 3))
        jobs.append((base, None)); meta.append((spans(fr), si, 0)); info = []
        for k in range(1, n+1):
            m = lab == k; ys, xs = np.nonzero(m); y0, y1, x0, x1 = ys.min(), ys.max()+1, xs.min(), xs.max()+1
            seq, poses = cluster(S[:, y0*ss:y1*ss, x0*ss:x1*ss], a.thr); info.append(len(poses))
            for p, img in enumerate(poses):
                # solo las celdas distintas del fondo de la escena
                t = despeckle(to_cells(img, pal, ss, line)); b = base[y0:y1, x0:x1]
                d = np.abs(img.reshape(y1-y0, ss, x1-x0, ss, 3).mean((1, 3)) - mc[y0:y1, x0:x1]).max(-1)
                t[~m[y0:y1, x0:x1] | (t == b) | (d < 16)] = -1
                c = np.full((R, C), -1); c[y0:y1, x0:x1] = t
                if not (t >= 0).any(): continue
                jobs.append((c, None)); meta.append((spans([f for f, z in zip(fr, seq) if z == p]), si, 30))
        print(f"  escena {si+1}: {len(fr)} cuadros desde {fr[0]/fps:.2f} s, poses por zona {info}")
    with multiprocessing.Pool() as pool: ms = pool.map(job, jobs, 1)
    # las escenas de detalle doble vuelven a la misma escala que el resto
    ms = [[(x*k, y*k, w*k, h*k, v, z) for x, y, w, h, v, z in r] for r, k in ((r, .5 if j[0].shape[0] == 2*R else 1) for r, j in zip(ms, jobs))]
    parts = [([(x, y, w, h, v, z+z0) for x, y, w, h, v, z in r], iv, si) for r, (iv, si, z0) in zip(ms, meta)]
    for si in range(len(scenes)):
        q = [len(p[0]) for p in parts if p[2] == si]; print(f"  escena {si+1}: fondo {q[0]}, poses {sum(q[1:])} objetos")

    return parts, pal, C, R, N, fps, [sc[1] for sc in scenes]

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("out")
    ap.add_argument("--rows", type=int, default=128); ap.add_argument("--colors", type=int, default=20)
    ap.add_argument("--thr", type=float, default=30); ap.add_argument("--cut", type=float, default=10); ap.add_argument("--fine", type=float, nargs="*", default=[], help="segundos de escenas quietas con letra pequeña: doble detalle"); ap.add_argument("--move", type=float, default=30)
    a = ap.parse_args()
    parts, pal, C, R, N, fps, _ = analyse(a); px = VIEW/R

    # --- texto de objetos. @C = canal, @Gn@ = grupo n. El mod los cambia por números libres.
    out = []; CX, CY = 2400.0, 1200.0; f2x = lambda f: max(2.0, f/fps*SPEED)
    cam = len(parts)+1; tail = "64,1,67,1,96,1,121,1"
    out.append(f"1,211,2,{CX:g},3,{CY:g},128,40,129,24,21,@C,41,1,43,0a0.00a0.00a0a0,24,-5,25,-10,20,1,{tail};")  # fondo negro
    out.append(f"1,211,2,{CX:g},3,{CY:g},128,0.01,129,0.01,21,@C,41,1,43,0a0.00a0.00a0a0,24,-5,25,-9,20,1,57,@G{cam}@,{tail};")  # centro de la cámara
    for g, (rects, _, si) in enumerate(parts, 1):
        for x, y, w, h, v, z in rects:
            out.append(f"1,211,2,{CX+(x+w/2-C/2)*px:.3f},3,{CY-(y+h/2-R/2)*px:.3f},128,{(w*px+.2)/30:.5g},129,{(h*px+.2)/30:.5g},21,@C,41,1,43,{hsv(pal[v])},24,-3,25,{z},20,{si+2},57,@G{g}@,{tail};")
    blocks = len(out); ev = {}
    def trig(x, body):
        row = ev.get(round(x, 1), 0); ev[round(x, 1)] = row+1
        out.append(f"1,{body[0]},2,{x:.3f},3,{15+30*(row+8)},36,1,20,0,{body[1]};")
    trig(1, (1914, f"51,@G{cam}@,71,@G{cam}@,10,0,30,0"))
    for g, (_, iv, _) in enumerate(parts, 1):
        if iv[0][0] > 0: trig(1, (1049, f"51,@G{g}@,56,0"))
        for s, e in iv:
            if s > 0: trig(f2x(s), (1049, f"51,@G{g}@,56,1"))
            if e < N: trig(f2x(e), (1049, f"51,@G{g}@,56,0"))
    trig(f2x(N), (1049, f"51,@G{cam}@,56,1"))   # no cambia nada: evita que el nivel acabe antes que el video
    text = f"GDANIM1 {cam} {N/fps:.3f}\n" + "".join(out)
    open(a.out, "w").write(text)
    print(f"{blocks} bloques + {len(out)-blocks} triggers = {len(out)} objetos, {cam} grupos, {len(text)//1024} KB")
if __name__ == "__main__": main()
