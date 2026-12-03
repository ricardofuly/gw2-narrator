"""Baixa da API oficial do GW2 os polígonos dos setores usados pelos roteiros.

Uso: python -I tools/fetch_sectors.py data/scripts/pt-BR data/sectors.json

Gera um JSON { "<mapId>": { "<sectorId>": [[x, y], ...] } } em coordenadas de continente,
as mesmas do Compass.PlayerPosition do MumbleLink.
"""
import glob
import json
import os
import sys
import urllib.request

API = "https://api.guildwars2.com/v2"


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "gw2-narrador-tools"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def main(scripts_dir, out_path):
    wanted = {}
    for f in glob.glob(os.path.join(scripts_dir, "*.json")):
        d = json.load(open(f, encoding="utf-8"))
        ids = {s["trigger"]["sectorId"] for s in d["segments"] if s["trigger"]["type"] == "sector"}
        if ids:
            wanted[d["mapId"]] = ids
    maps = {m["id"]: m for m in get(f"{API}/maps?ids=" + ",".join(map(str, wanted)))}
    out = {}
    for mid, ids in sorted(wanted.items()):
        m = maps[mid]
        url = (f"{API}/continents/{m['continent_id']}/floors/{m['default_floor']}"
               f"/regions/{m['region_id']}/maps/{mid}/sectors?ids=" + ",".join(map(str, ids)))
        out[str(mid)] = {str(s["id"]): s["bounds"] for s in get(url)}
        missing = ids - {int(k) for k in out[str(mid)]}
        print(mid, m["name"], len(out[str(mid)]), "setores", f"(faltando: {sorted(missing)})" if missing else "")
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(out, f, separators=(",", ":"))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
