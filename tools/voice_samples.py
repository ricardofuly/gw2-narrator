"""Gera a mesma fala com vários motores de voz para comparar de ouvido.

Uso: out/tts-venv/Scripts/python.exe -I tools/voice_samples.py <engine> <out_dir> [models_dir]
engine: edge | piper | kokoro
"""
import asyncio
import os
import sys

TEXT = (
    "Por séculos, os humanos perderam tudo. Ascalon caiu para os charr. Orr afundou no mar. "
    "Os deuses partiram em silêncio. Mas aqui, entre colinas suaves e riachos claros, eles ainda plantam. "
    "Ainda colhem. Ainda acreditam que amanhã pode ser melhor do que hoje."
)


def edge(out):
    import edge_tts

    voices = ["pt-BR-AntonioNeural", "pt-BR-FranciscaNeural", "pt-BR-ThalitaMultilingualNeural"]

    async def run():
        for v in voices:
            for rate in ("+0%", "-8%"):
                name = f"edge_{v.split('-')[2].replace('Neural', '').replace('Multilingual', '')}_{'normal' if rate == '+0%' else 'lenta'}.mp3"
                await edge_tts.Communicate(TEXT, v, rate=rate).save(os.path.join(out, name))
                print("ok", name)

    asyncio.run(run())


def piper(out, models):
    import wave

    from piper import PiperVoice

    for name in sorted(os.listdir(models)):
        if not name.endswith(".onnx"):
            continue
        voice = PiperVoice.load(os.path.join(models, name))
        dst = os.path.join(out, "piper_" + name.replace("pt_BR-", "").replace(".onnx", "") + ".wav")
        with wave.open(dst, "wb") as w:
            voice.synthesize_wav(TEXT, w)
        print("ok", dst)


def kokoro(out, models):
    import soundfile as sf
    from kokoro_onnx import Kokoro

    k = Kokoro(os.path.join(models, "kokoro-v1.0.onnx"), os.path.join(models, "voices-v1.0.bin"))
    for v in ("pf_dora", "pm_alex", "pm_santa"):
        samples, rate = k.create(TEXT, voice=v, speed=1.0, lang="pt-br")
        dst = os.path.join(out, f"kokoro_{v}.wav")
        sf.write(dst, samples, rate)
        print("ok", dst)


if __name__ == "__main__":
    engine, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    if engine == "edge":
        edge(out)
    elif engine == "piper":
        piper(out, sys.argv[3])
    elif engine == "kokoro":
        kokoro(out, sys.argv[3])
