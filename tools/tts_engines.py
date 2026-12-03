"""Motores de voz e dicionário de pronúncia, compartilhados pelas ferramentas de geração."""
import asyncio
import json
import os
import re
import subprocess
import time
import wave

_piper_cache = {}
_kokoro = None


def _force_edge_language(lang):
    """O edge-tts marca o SSML como en-US; vozes multilíngues usam isso para decidir o sotaque.
    Troca para o idioma pedido. (O serviço recusa a marca <lang>, código 1007, então ela não é usada.)"""
    import edge_tts.communicate as comm
    import edge_tts.protocol as proto

    if getattr(comm, "_narr_lang", None) == lang:
        return
    original = proto.mkssml

    def mkssml(tc, escaped_text):
        return original(tc, escaped_text).replace("xml:lang='en-US'", f"xml:lang='{lang}'", 1)

    comm.mkssml = mkssml
    comm._narr_lang = lang


def synth_edge(text, cfg, dst, models_dir):
    import edge_tts

    if cfg.get("lang"):
        _force_edge_language(cfg["lang"])
    rate = f"{cfg.get('rate', 0):+d}%"
    for attempt in range(5):  # o serviço às vezes corta a conexão; espera e tenta de novo
        try:
            asyncio.run(edge_tts.Communicate(text, cfg["voice"], rate=rate).save(dst))
            return
        except Exception:
            if attempt == 4:
                raise
            time.sleep(3 * (attempt + 1))


def synth_piper(text, cfg, dst, models_dir):
    from piper import PiperVoice, SynthesisConfig

    v = _piper_cache.get(cfg["voice"])
    if v is None:
        v = PiperVoice.load(os.path.join(models_dir, "piper", cfg["voice"] + ".onnx"))
        _piper_cache[cfg["voice"]] = v
    scale = 1.0 / (1.0 + cfg.get("rate", 0) / 100.0)  # rate em %: positivo = mais rápido
    with wave.open(dst, "wb") as w:
        v.synthesize_wav(text, w, syn_config=SynthesisConfig(length_scale=scale))


def synth_kokoro(text, cfg, dst, models_dir):
    global _kokoro
    import soundfile as sf
    from kokoro_onnx import Kokoro

    if _kokoro is None:
        k = os.path.join(models_dir, "kokoro")
        _kokoro = Kokoro(os.path.join(k, "kokoro-v1.0.onnx"), os.path.join(k, "voices-v1.0.bin"))
    speed = 1.0 + cfg.get("rate", 0) / 100.0
    samples, sr = _kokoro.create(text, voice=cfg["voice"], speed=speed, lang="pt-br")
    sf.write(dst, samples, sr)


ENGINES = {"edge": (synth_edge, ".mp3"), "piper": (synth_piper, ".wav"), "kokoro": (synth_kokoro, ".wav")}


def encode(src, dst):
    """MP3 mono 24 kHz, volume normalizado para as vozes soarem parecidas, 0,15 s de silêncio no fim."""
    subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-i", src,
         "-af", "loudnorm=I=-18:TP=-2:LRA=11,apad=pad_dur=0.15",
         "-ac", "1", "-ar", "24000", "-codec:a", "libmp3lame", "-b:a", "64k", dst],
        check=True)


class Pronunciation:
    """Troca nomes pela grafia que cada motor pronuncia certo. A legenda não muda, só o texto falado."""

    def __init__(self, path):
        data = json.load(open(path, encoding="utf-8"))
        self.entries = []
        for term, spec in data["termos"].items():
            if isinstance(spec, str):
                spec = {"todos": spec}
            # termos mais longos primeiro ("Lion's Arch" antes de "Lion")
            self.entries.append((term, spec, re.compile(r"(?<![\w'])" + re.escape(term) + r"(?![\w])")))
        self.entries.sort(key=lambda e: -len(e[0]))
        self.version = data.get("versao", 0)

    def apply(self, text, engine):
        for term, spec, rx in self.entries:
            say = spec.get(engine, spec.get("todos"))
            if say:  # null/"" = este motor já fala certo, não troca
                text = rx.sub(say, text)
        return text
