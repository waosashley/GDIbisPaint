#!/usr/bin/env python3
"""Resume el gameplay de un nivel para sacar ideas (ritmo, modos, obstáculos), sin copiar su colocación.
  python3 tools/analiza_nivel.py nivel.txt|nivel.gdlvl"""
import base64, collections, re, sys, zlib
MODE = {12: "cubo", 13: "nave", 47: "bola", 111: "ufo", 660: "wave", 745: "robot", 1331: "araña", 1933: "swing"}
SPEED = {200: 251.16, 201: 311.58, 202: 387.42, 203: 468.0, 1334: 576.0}
OTHER = {10: "gravedad normal", 11: "gravedad invertida", 2926: "gravedad verde", 45: "espejo", 46: "espejo no", 99: "tamaño normal", 101: "mini", 286: "dual", 287: "dual no", 747: "teletransporte"}
ORB = {36: "amarillo", 141: "rosa", 1333: "rojo", 84: "azul", 1022: "verde", 1330: "negro", 1704: "dash verde", 1751: "dash rosa", 3004: "araña", 1594: "propio"}
PAD = {35: "amarilla", 140: "rosa", 1332: "roja", 67: "azul", 3005: "araña"}
SPIKE = {8, 39, 103, 392, 9, 61, 243, 244, 363, 364, 365, 366, 367, 368, 446, 447, 667, 989, 991, 1720, 1721, 1722, 1723, 1724, 1725, 1726, 1727, 1728}
SAW = {88, 89, 98, 183, 184, 185, 186, 187, 188, 397, 398, 399, 678, 679, 680, 740, 741, 742, 1619, 1620, 1701, 1702, 1703, 1705, 1706, 1707, 1708, 1709, 1710}

def decode(raw, depth=0):
    m = re.search(r"H4sI[A-Za-z0-9_\-+/=]{40,}", raw)
    if m:                                       # los .gdlvl y .gmd llevan el nivel comprimido dentro de otro archivo: se repite
        text = zlib.decompressobj(31).decompress(base64.urlsafe_b64decode(m[0].replace("+", "-").replace("/", "_")+"==="), 400 << 20).decode("utf8", "replace")
        return decode(text, depth+1) if depth < 3 else text
    return raw.split("\n", 1)[-1] if raw.startswith("{") else raw

def main():
    raw = open(sys.argv[1], encoding="utf8", errors="replace").read()
    if raw.startswith("{"): print(raw.split("\n", 1)[0][:400])
    head, *body = decode(raw).split(";"); H = dict(zip(head.split(",")[::2], head.split(",")[1::2])); objs = []
    for o in body:
        v = o.split(","); d = dict(zip(v[::2], v[1::2]))
        try: objs.append((float(d["2"]), float(d["3"]), int(d["1"]), d))
        except (KeyError, ValueError): pass
    if not objs: sys.exit("no hay objetos")
    objs.sort(key=lambda q: q[0]); v = {"0": 311.58, "1": 251.16, "2": 387.42, "3": 468.0, "4": 576.0}.get(H.get("kA4", "0"), 311.58)
    mode = {0: "cubo", 1: "nave", 2: "bola", 3: "ufo", 4: "wave", 5: "robot", 6: "araña", 7: "swing"}.get(int(H.get("kA2", 0) or 0), "?")
    t = x = 0.0; sec = []; cur = dict(m=mode, t=0.0, v=v, c=collections.Counter(), hits=[])
    def close(end):
        if end-cur["t"] > .05: sec.append((cur, end))
    for ox, oy, i, d in objs:
        if ox > x: t += (ox-x)/v; x = ox
        if i in SPEED: v = SPEED[i]; cur["c"]["velocidad %d" % round(v)] += 1
        if i in MODE: close(t); cur = dict(m=MODE[i], t=t, v=v, c=collections.Counter(), hits=[])
        n = "orbe "+ORB[i] if i in ORB else "pad "+PAD[i] if i in PAD else OTHER.get(i) or ("pincho" if i in SPIKE else "sierra" if i in SAW else None)
        if n: cur["c"][n] += 1
        if i in ORB or i in PAD: cur["hits"].append(t)
    close(t); print(f"{len(objs)} objetos, unos {t:.0f} s, {len(sec)} secciones (tiempos aproximados: no cuenta teletransportes ni plataforma)")
    for s, e in sec:
        g = [round(b-a, 2) for a, b in zip(s["hits"], s["hits"][1:]) if b-a > .04]
        print(f"{s['t']:6.1f}-{e:5.1f} s {s['m']:6}", ", ".join(f"{k}×{n}" for k, n in s["c"].most_common(9)), f"| ritmo de orbes {sorted(g)[len(g)//2]} s" if g else "")
if __name__ == "__main__": main()
