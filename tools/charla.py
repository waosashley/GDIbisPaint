#!/usr/bin/env python3
"""El otro lado del chat del mod. La dirección va en GD_SERVIDOR; la clave, en GD_CLAVE o la pone el proxy.
  charla.py escuchar [segundos]   espera algo nuevo (mensaje, nota, prueba o nivel enviado), lo imprime y termina
  charla.py responder "texto"     contesta en el juego
  charla.py pedir ID              pide al juego que descargue y mande ese nivel
  charla.py bajar NOMBRE CARPETA  une los trozos de un archivo mandado desde el juego y los borra del servidor
  charla.py poner                 ofrece poner el último nivel en el editor abierto (hay que aceptarlo allá)
  charla.py fuera                 marca que ya no se escucha"""
import json, os, sys, time, urllib.error, urllib.request
URL = os.environ["GD_SERVIDOR"].rstrip("/"); ME = os.environ.get("GD_ESTADO", "charla.json")

def call(path, data=None, method="GET"):
    r = urllib.request.Request(URL+path, data=data, method=method)
    if os.environ.get("GD_CLAVE"): r.add_header("Authorization", "Bearer "+os.environ["GD_CLAVE"])
    with urllib.request.urlopen(r, timeout=30) as f: return f.read()

def load():
    try: return json.load(open(ME))
    except FileNotFoundError: return {"leido": {}, "niveles": None, "mensajes": []}

def save(s, state):
    s["estado"] = state; json.dump(s, open(ME, "w"), ensure_ascii=False)
    call("/niveles/chat.json", json.dumps({"estado": state, "vivo": time.time(), "poner": s.get("poner", ""), "pedidos": s.get("pedidos", [])[-20:], "mensajes": s["mensajes"][-40:]}, ensure_ascii=False).encode(), "PUT")

def news(s):
    out = []
    for f in json.loads(call("/partidas")):
        name, size = f["nombre"], f["bytes"]
        if s["leido"].get(name, [0, 0])[0] == size: continue
        rows = [l for l in call("/partidas/"+name).decode().split("\n") if l.strip()]
        for l in rows[s["leido"].get(name, [0, 0])[1]:]:
            d = json.loads(l)["dato"]
            if "chat" in d:
                s["mensajes"].append({"de": "yo", "texto": str(d["chat"])[:300], "id": str(d.get("id", ""))}); out.append(("CHAT", {k: d.get(k) for k in ("chat", "archivo", "x", "y")}))
            elif "nota" in d: out.append(("NOTA", d))
            else: out.append(("PRUEBA", {k: v for k, v in d.items() if k not in ("ruta", "toques")}))
        s["leido"][name] = [size, len(rows)]
    lv = {f["nombre"]: f["fecha"] for f in json.loads(call("/niveles")) if f["nombre"].endswith((".nivel.txt", ".captura.png"))}
    if s["niveles"] is not None: out += [("ARCHIVO", n) for n, d in lv.items() if s["niveles"].get(n) != d]
    s["niveles"] = lv
    return out

def main():
    s = load(); cmd = sys.argv[1]
    if cmd == "responder":
        s["mensajes"].append({"de": "claude", "texto": sys.argv[2], "id": "c%d" % time.time_ns()}); return save(s, sys.argv[3] if len(sys.argv) > 3 else "escuchando")
    if cmd == "pedir":
        s.setdefault("pedidos", []).append(int(sys.argv[2])); call("/niveles/pedidos.txt", "\n".join(map(str, s["pedidos"][-20:])).encode(), "PUT")
        return save(s, s.get("estado", "leyendo"))
    if cmd == "bajar":
        name = os.path.basename(sys.argv[2]); dst = os.path.join(sys.argv[3], name)
        parts = sorted(f["nombre"] for f in json.loads(call("/niveles")) if f["nombre"].startswith(name+".parte"))
        if not parts: sys.exit("no está")
        with open(dst, "xb") as o:
            for p in parts: o.write(call("/niveles/"+p))
        for p in parts: call("/niveles/"+p, method="DELETE")
        return print(dst, os.path.getsize(dst), "bytes,", len(parts), "partes")
    if cmd == "poner": s["poner"] = str(time.time_ns()); return save(s, "escuchando")
    if cmd == "fuera": return save(s, "fuera")
    end = time.time()+float(sys.argv[2] if len(sys.argv) > 2 else 6600); beat = 0
    while time.time() < end:
        try:
            s = load()              # otra orden pudo cambiarlo mientras tanto
            if time.time()-beat > 60: save(s, "escuchando"); beat = time.time()
            if new := news(s):
                for k, d in new: print(k, json.dumps(d, ensure_ascii=False))
                return save(s, "leyendo" if any(k == "CHAT" for k, _ in new) else "escuchando")
        except (urllib.error.URLError, OSError) as e: print("sin conexión:", e, file=sys.stderr); time.sleep(15)
        time.sleep(4)
    save(s, "fuera"); print("FIN: nadie escribió")
if __name__ == "__main__": main()
