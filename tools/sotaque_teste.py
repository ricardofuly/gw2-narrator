"""Compara o sotaque da narradora em falas cheias de nomes: Thalita atual, Thalita forçada em pt-BR e Francisca.

Uso: out/tts-venv/Scripts/python.exe -I tools/sotaque_teste.py data out/sotaque out/tts-models
"""
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tts_engines  # noqa: E402
from tts_engines import Pronunciation, encode  # noqa: E402

FALAS = [("28", "svanir", 0), ("23", "intro", 1), ("31", "jalis", 0), ("51", "intro", 1)]
VARIANTES = {
    "thalita_atual": {"engine": "edge", "voice": "pt-BR-ThalitaMultilingualNeural", "rate": -8},
    "thalita_ptbr": {"engine": "edge", "voice": "pt-BR-ThalitaMultilingualNeural", "rate": -8, "lang": "pt-BR"},
    "francisca": {"engine": "edge", "voice": "pt-BR-FranciscaNeural", "rate": -8, "lang": "pt-BR"},
}

data_dir, out_dir, models_dir = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out_dir, exist_ok=True)
pron = Pronunciation(os.path.join(data_dir, "pronuncia.json"))
textos = []
for mapa, seg, i in FALAS:
    d = json.load(open(os.path.join(data_dir, "scripts", "pt-BR", mapa + ".json"), encoding="utf-8"))
    textos.append(next(s for s in d["segments"] if s["id"] == seg)["lines"][i]["text"])
texto = " ".join(pron.apply(t, "edge") for t in textos)

# a primeira variante usa o SSML original (en-US); as outras, o forçado
for nome, cfg in VARIANTES.items():
    raw = os.path.join(out_dir, nome + ".raw.mp3")
    if "lang" not in cfg:
        import importlib
        import edge_tts.communicate as comm
        import edge_tts.protocol as proto
        comm.mkssml = proto.mkssml
        comm._narr_lang = None
    tts_engines.synth_edge(texto, cfg, raw, models_dir)
    encode(raw, os.path.join(out_dir, nome + ".mp3"))
    os.remove(raw)
    dur = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0",
                          os.path.join(out_dir, nome + ".mp3")], capture_output=True, text=True).stdout.strip()
    print("ok", nome, dur, "s", flush=True)
print("\n\n".join(textos))
