"""Gera uma frase cheia de nomes com cada voz, sem e com o dicionário de pronúncia, para comparar.

Uso: out/tts-venv/Scripts/python.exe -I tools/pronuncia_teste.py data out/pronuncia out/tts-models
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tts_engines import ENGINES, Pronunciation, encode  # noqa: E402

FRASES = [
    "De Queensdale a Divinity's Reach, de Lion's Arch a Hoelbrak, os charr, os norn, os asura e os sylvari "
    "lutam contra Zhaitan, Jormag e Kralkatorrik.",
    "Em Ebonhawke, a Seraph e a Shining Blade servem à rainha Jennah, enquanto a Flame Legion e os Sons of Svanir "
    "esperam nas sombras de Ascalon e de Tyria.",
]
VOZES = {
    "thalita": {"engine": "edge", "voice": "pt-BR-ThalitaMultilingualNeural", "rate": -8},
    "faber": {"engine": "piper", "voice": "pt_BR-faber-medium", "rate": 0},
    "santa": {"engine": "kokoro", "voice": "pm_santa", "rate": 0},
}

data_dir, out_dir, models_dir = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out_dir, exist_ok=True)
pron = Pronunciation(os.path.join(data_dir, "pronuncia.json"))
texto = " ".join(FRASES)
for nome, cfg in VOZES.items():
    synth, ext = ENGINES[cfg["engine"]]
    # "todos": força o dicionário mesmo onde ele está desligado para o motor, para comparar
    for modo, t in (("original", texto), ("corrigido", pron.apply(texto, "todos"))):
        raw = os.path.join(out_dir, f"{nome}_{modo}{ext}.tmp{ext}")
        synth(t, cfg, raw, models_dir)
        encode(raw, os.path.join(out_dir, f"{nome}_{modo}.mp3"))
        os.remove(raw)
        print("ok", nome, modo, flush=True)
print(pron.apply(texto, "todos"))
