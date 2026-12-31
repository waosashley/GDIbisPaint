"""Arte del nivel: dokis en pixel art, naves, mangos (orbes), lápices (pinchos) y bloques con estilo de escuela.
Todo se devuelve como rectángulos (x, y, ancho, alto, color, orden) alrededor de un origen, y hacia arriba."""
import json, os
import numpy as np
import video2gd as V

K, W, GR, SKY = (12, 8, 12), (246, 244, 238), (176, 176, 172), (120, 196, 236)
DOKI = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "dokis.json")))

def pixels(img, pal, k, cx=None, base=0.0, z=0):
    """Mapa de colores -> rectángulos; cx = columna que queda en x=0, base = altura de la fila de abajo."""
    img = np.asarray(img); H, w = img.shape; cx = w/2 if cx is None else cx
    return [((x+a/2-cx)*k, base+(H-y-b/2)*k, a*k+.12, b*k+.12, tuple(pal[v]), z+q) for x, y, a, b, v, q in V.mesh(img)]
def ascii_art(rows, pal, k, **kw):
    keys = list(pal); n = max(map(len, rows)); img = [[keys.index(c) if c in pal else -1 for c in r.ljust(n)] for r in rows]
    return pixels(img, [pal[c] for c in keys], k, **kw)
def flip(rs): return [(x, -y, w, h, c, z) for x, y, w, h, c, z in rs]

SHIP = ["..........................KK....", "KKKK....................KKPPK...", "KPPPKKKKKKKKKKKKKKKKKKKKPPPPPKK.", "KRPPPPPPPPPPPPPPPPPPPPPPPPPWWPPK", ".KRPPPWWPPPWWPPPWWPPPPPPPPPPPPPK",
        "..KRRPPPPPPPPPPPPPPPPPPPPPPPRRK.", "...KKRRRRRRRRRRRRRRRRRRRRRKKKK..", ".....KKKKKKKKKKKKKKKKKKKKK......"]
SPIDER = ["......KKKKKKKKKKKK......", "...KKKPPPPPPPPPPPPKKK...", ".KKPKPPPPPPPPPPWWWWKPKK.", "KPKKKRRRRRRRRRRRRRRKKKPK", "KPK.KKKKKKKKKKKKKKKK.KPK", "KPK..KPK........KPK..KPK", "KKK..KKK........KKK..KKK"]
WAVE = ["KKK.................", "KPPKKK..............", "KRPPPPKKKK..........", ".KRPPPPPPPKKKK......", ".KRPPWWPPPPPPPKKKK..", ".KRPPPPPPPPPPPPPPPKK", ".KRRRRRRRRRRRRKKKK..", "KRRRRRRRKKKK........", "KRRRKKKK............", "KKKK................"]
CUBE = ["KKKKKKKKKKKKKKKKKKKK", "KPPPPPPPPPPPPPPPPPPK", "KPWWPPWWPPWWPPWWPPPK", "KRRRRRRRRRRRRRRRRRRK", "KKKKKKKKKKKKKKKKKKKK"]
def halo(img, k, **kw):
    """Silueta blanca un poco más grande: separa a la doki del video."""
    return [(x, y, w+3.2, h+3.2, (255, 255, 255), -9) for x, y, w, h, _, _ in pixels(np.where(np.asarray(img) >= 0, 0, -1), [W], k, **kw)]
def shape(rows): n = max(map(len, rows)); return [[-1 if c == "." else 0 for c in r.ljust(n, ".")] for r in rows]
BODY = {   # de perfil, mirando a la derecha. K contorno, W mangas y medias, S piel, G vestido y zapatos, B brazalete
 "camina0": ["......KKKKK.......", ".....KGGGGGK......", ".....KGKBBGK......", ".....KGKWWWKK.....", "....KGGGKKWWSK....", "....KGGGGGKKKK....", "....KKSSKSSKK.....", "...KWWKK.KWWK.....", "..KWWK....KWWK....", ".KGGK.....KGGGK...", ".KKK......KKKKK..."],
 "camina1": ["......KKKKK.......", ".....KGGGGGK......", ".....KGKBKGK......", ".....KGKWKGK......", ".....KGKWKGK......", "....KGGKSKGGK.....", ".....KKSSSKK......", "......KWWWK.......", "......KWWWK.......", "......KGGGGK......", "......KKKKKK......"],
 "camina2": ["......KKKKK.......", ".....KGGGGGK......", "....KBBKGGGK......", "...KWWKGGGGK......", "..KSKKGGGGGGK.....", "..KKKKGGGGGGK.....", "....KSSKKSSK......", "....KWWK.KWWK.....", "...KWWK...KWWK....", "...KGGK....KGGGK..", "...KKK.....KKKKK.."],
 "salta":   ["......KKKKK.......KKK", ".....KGGGGGK...KKKSSK", ".....KGGGGGKKKKWWWSSK", ".....KGGGKBBWWWWKKKK.", "....KGGGGGKKKKKK.....", "....KGGGGGGK.........", "...KKSSKKSSSKK.......", "..KWWKK.KKWWWK.......", ".KWWK.....KWWK.......", ".KGK......KGGGK......", ".KK.......KKKKK......"],
 "cae":     ["......KKKKK.......KKK", ".....KGGGGGK...KKKSSK", "KKKKKKGGGGGKKKKWWWKKK", "SWWWBKGGGGGKBWWWKK...", "KKKKKKGGGGGGKKKK.....", "...KGGGGGGGGGK.......", "....KSSKKKSSK........", "....KWWK.KWWK........", "....KWWK..KWWK.......", "....KGGGK.KGGGK......", "....KKKKK.KKKKK......"],
 "dash":    ["......KKKKK..........", ".....KGGGGGKKKKKKKK..", "..KKKGGGGGGKBWWWWSSK.", ".KGGGGGGGGGKKKKKKKK..", "KKSSKGGGGGK..........", "KWWSSKKKKK...........", "KGWWKSSK.............", "KGGKWWWK.............", ".KKKGGK..............", "...KKK..............."]}
BODY["dash"].append(".")
BCX = 8.5                                  # columna del centro del cuerpo
WALK = ["camina0", "camina1", "camina2", "camina1"]
LEGS = [["KPK..KPK........KPK..KPK", "KPK..KKK........KPK..KKK", "KKK.............KKK....."], ["KPK..KPK........KPK..KPK", "KKK..KPK........KKK..KPK", ".....KKK.............KKK"]]
FIRE = [["....KKK", ".KKYYOK", "KYYYOOK", ".KKYYOK", "....KKK"], ["..KKKKK", "KKYYYOK", "KYYOOOK", "KKYYYOK", "..KKKKK"]]
def tilt(rs, deg):
    """Gira la pieza alrededor del jugador; los rectángulos llevan su ángulo como séptimo dato (sentido horario)."""
    q = np.radians(-deg); c, s = np.cos(q), np.sin(q); return [(x*c-y*s, x*s+y*c, w, h, col, z, deg) for x, y, w, h, col, z in rs]
def colors(name):
    h = tuple(DOKI[name]["pal"][3]); pal = {"K": K, "P": h, "R": tuple(int(v*.68) for v in h), "W": W}
    if name == "natasha": pal["P"], pal["R"] = (238, 92, 130), (170, 50, 90)
    return pal
def dress(name): return {"K": K, "W": (252, 252, 252), "S": (252, 244, 214), "G": (104, 104, 104), "B": (206, 44, 44) if name == "monica" else (252, 252, 252)}

# --- cabezas de perfil, sacadas de los dibujos de referencia; "neck" es la columna y la fila del cuello
SIDE = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "perfil.json")))
def head(name, mode):
    """Cabeza de perfil (y torso si va en una nave). El origen es el centro del jugador; sus pies están en -15."""
    P = DOKI[name]["pal"]; pal = [K, tuple(P[3]), (252, 244, 214), (252, 252, 252), tuple(P[5]), (206, 44, 44)]
    img = np.asarray(SIDE[name]["img"]); cx, row = SIDE[name]["neck"]; row = round(row)
    k, neck = {"cubo": (1.0, -15+10*1.0), "nave": (1.0, -3.5), "arana": (1.0, -2.5), "wave": (.85, -.5)}[mode]
    if mode != "cubo": img = img[:row+4]                            # el pelo largo no atraviesa la nave
    base = neck-(len(img)-row)*k; r = halo(img, k, base=base, cx=cx)+pixels(img, pal, k, base=base, cx=cx, z=20)
    if mode != "cubo":
        t = BODY["camina1"][:5]; r += halo(shape(t), k, base=neck-4*k, cx=BCX)+ascii_art(t, dress(name), k, base=neck-4*k, cx=BCX, z=0)
    return r
def body(name, mode, pose):
    pal = colors(name)
    if mode == "cubo": return halo(shape(BODY[pose]), 1.0, base=-15, cx=BCX)+ascii_art(BODY[pose], dress(name), 1.0, base=-15, cx=BCX, z=0)
    if mode == "arana": r = SPIDER[:5]+LEGS[pose]; return halo(shape(r), 1.6, base=-15)+ascii_art(r, pal, 1.6, base=-15, z=45)
    if mode == "nave": return [(x-28, y, w, h, c, z) for x, y, w, h, c, z in ascii_art(FIRE[pose], {"K": K, "Y": (255, 236, 90), "O": (255, 140, 40)}, 1.5, base=-12.5, z=40)]
    return halo(shape(WAVE), 1.35, base=-8)+ascii_art(WAVE, pal, 1.35, base=-8, z=45)
def ship(name): return halo(shape(SHIP), 1.55, base=-15)+ascii_art(SHIP, colors(name), 1.55, base=-15, z=45)

MANGO = ["........KKK.KK..", ".......KVVVKTK..", "......KVVVVKTK..", ".....KKKKKKKKKK.", "...KKMMMMMMMMMK.", "..KMMLLMMMMMMMMK", ".KMMLLMMMMMMMMMK", ".KMLLMMMMMMMMMDK", "KMMLMMMMMMMMMMDK", "KMMMMMMMMMMMMDDK", "KMMMMMMMMMMMDDK.", "KBMMMMMMMMMDDK..", "KBBMMMMMMDDDK...", ".KBBBMMDDDKK....", "..KKBBDDKK......", "....KKKK........"]
FRUIT = {"arana": (170, 90, 240), "amarillo": (255, 206, 40), "rosa": (255, 118, 196), "rojo": (240, 62, 50), "verde": (96, 220, 74), "dash": (40, 226, 168)}
def mango(kind):
    c = FRUIT[kind]; d = tuple(int(v*.74) for v in c); l = tuple(int(v+(255-v)*.6) for v in c)
    r = ascii_art(MANGO, {"K": K, "M": c, "D": d, "L": l, "B": tuple(int(a*.75+b*.25) for a, b in zip(c, (255, 90, 30))), "V": (70, 170, 60), "T": (120, 78, 40)}, 2.3, base=-18)
    if kind == "dash":                    # flecha: mantener presionado
        r += [(1, -4, 17, 5, W, 30)]+[(9-i*2, -4, 2.2, 5+i*4, W, 31) for i in range(1, 4)]
    return r

PENCILS = [(236, 70, 70), (250, 190, 40), (70, 150, 235), (90, 190, 90), (190, 100, 220)]
def pencil(i):
    """Lápiz afilado: ocupa lo mismo que el pincho de 30x30. Origen en el centro de la base."""
    c = PENCILS[i % len(PENCILS)]; d = tuple(int(v*.7) for v in c); wood = (240, 206, 150); rs = []
    for j in range(10):                   # de abajo a arriba, 3 unidades por fila
        w = 28-2.7*j; y = 1.5+3*j; rs.append((0, y, w+2.6, 3.1, K, 0))
        if j < 9:
            col = c if j < 3 else wood if j < 7 else c; rs.append((0, y, max(1.4, w-1.6), 3.1, col, 1))
            if j < 3: rs.append((w*.27, y, w*.3, 3.1, d, 2))
    return rs+[(0, .7, 30, 1.6, K, 3)]

def block(x0, x1, y0, y1, hanging, seed):
    """Edificio de la escuela: paredes claras, ventanales, cornisa y contorno grueso. Coordenadas del nivel."""
    if x1-x0 > 260 and y0 >= 200:         # techo largo de un pasillo: losa con lámparas
        w = x1-x0; r = [((x0+x1)/2, (y0+y1)/2, w, y1-y0, K, 2), ((x0+x1)/2, (y0+y1)/2+1, w-4, y1-y0-6, W, 3), ((x0+x1)/2, y0+4.5, w-4, 4, (92, 110, 160), 5)]
        return r+[(x0+60+120*i, y0+13, 44, 6, c, q) for i in range(int(w//120)) for c, q in ((K, 5),)]+[(x0+60+120*i, y0+13, 41, 3.4, (255, 240, 150), 6) for i in range(int(w//120))]
    w, h = x1-x0, y1-y0; cx, cy = (x0+x1)/2, (y0+y1)/2; r = [(cx, cy, w, h, K, 2), (cx, cy, w-4, h-4, W, 3)]
    edge = y0+4.5 if hanging else y1-4.5; roof = [(150, 74, 84), (92, 110, 160), (110, 90, 130), (176, 110, 70)][seed % 4]
    if h > 12: r += [(cx, edge, w-4, 5, roof, 5), (cx, edge+(3.2 if hanging else -3.2), w-4, 1.6, K, 5)]
    a, b = (y0+9, y1-3) if hanging else (y0+3, y1-9); n = max(1, round((w-6)/22)); m = int((b-a)//21); step = (w-6)/n
    if m == 0 and b-a > 9: m = 1
    for j in range(m):
        ph = (b-a)/m; y = a+ph*(j+.5); H = min(ph-5, 16)
        for i in range(n):
            x = x0+3+step*(i+.5); ww = min(step-5, 16)
            if ww < 4 or H < 4: continue
            door = j == 0 and not hanging and h > 45 and i == n//2 and n > 1
            r += [(x, y, ww+2.4, H+2.4, K, 6), (x, y, ww, H, (150, 104, 70) if door else SKY, 7)]
            if door: r.append((x+ww*.28, y, 1.8, 1.8, (250, 210, 70), 8))
            else: r += [(x, y, 1.3, H, K, 8), (x-ww*.25, y+H*.22, ww*.28, H*.3, (206, 236, 250), 8)]
    return r
