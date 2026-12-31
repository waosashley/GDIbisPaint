#!/usr/bin/env python3
"""Sube una versión del mod al servidor para que el juego la ofrezca. GD_SERVIDOR y GD_CLAVE, como en charla.py.
  publicar_mod.py mod.geode "qué cambia" """
import hashlib, json, os, sys, urllib.request, zipfile
URL = os.environ["GD_SERVIDOR"].rstrip("/"); NAME = "waosashley.gdibispaint.geode"
def put(name, data):
    r = urllib.request.Request(f"{URL}/niveles/{name}", data=data, method="PUT", headers={"Authorization": "Bearer "+os.environ["GD_CLAVE"]})
    with urllib.request.urlopen(r, timeout=60) as f: return json.load(f)["sha256"]
data = open(sys.argv[1], "rb").read(); z = zipfile.ZipFile(sys.argv[1]); info = json.loads(z.read("mod.json")); sha = hashlib.sha256(data).hexdigest()
if info["id"] != "waosashley.gdibispaint" or not {f"{info['id']}.android{b}.so" for b in (32, 64)} <= set(z.namelist()): sys.exit("no es el mod completo (64 y 32 bits)")
if put(NAME, data) != sha: sys.exit("la subida llegó mal")
put("mod.json", json.dumps({"version": info["version"], "archivo": NAME, "sha256": sha, "notas": sys.argv[2]}, ensure_ascii=False).encode())
print("publicada", info["version"])
