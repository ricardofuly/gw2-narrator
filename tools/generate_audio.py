"""Grava todas as falas dos roteiros em MP3, com a voz configurada para cada papel.

Uso:
  out/tts-venv/Scripts/python.exe -I -u tools/generate_audio.py data out/audio out/tts-models

Saída: out/audio/<mapId>/<segmentId>_<linha>.mp3 (mono, 24 kHz, volume normalizado).
Só regrava falas cujo texto falado (já com o dicionário de pronúncia) ou voz mudou:
out/audio/manifest.json guarda um hash de cada uma.
Precisa de ffmpeg no PATH. A voz "edge" precisa de internet.
"""
import glob
import hashlib
import json
import os
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tts_engines import ENGINES, Pronunciation, encode  # noqa: E402


def main(data_dir, out_dir, models_dir):
    voices = json.load(open(os.path.join(data_dir, "voices.json"), encoding="utf-8"))["roles"]
    pron = Pronunciation(os.path.join(data_dir, "pronuncia.json"))
    manifest_path = os.path.join(out_dir, "manifest.json")
    manifest = json.load(open(manifest_path, encoding="utf-8")) if os.path.exists(manifest_path) else {}

    todo, wanted = [], set()
    for f in sorted(glob.glob(os.path.join(data_dir, "scripts", "pt-BR", "*.json"))):
        d = json.load(open(f, encoding="utf-8"))
        for seg in d["segments"]:
            for i, line in enumerate(seg["lines"]):
                cfg = voices.get(line["role"], voices["narrador"])
                spoken = pron.apply(line["text"], cfg["engine"])
                key = f"{d['mapId']}/{seg['id']}_{i}"
                wanted.add(key)
                audio_cfg = {k: v for k, v in cfg.items() if k != "label"}  # o nome exibido não muda o áudio
                h = hashlib.sha1(json.dumps([spoken, audio_cfg], sort_keys=True).encode("utf-8")).hexdigest()
                dst = os.path.join(out_dir, str(d["mapId"]), f"{seg['id']}_{i}.mp3")
                if manifest.get(key) == h and os.path.exists(dst):
                    continue
                todo.append((key, h, spoken, cfg, dst))

    # remove áudios de falas que não existem mais nos roteiros
    for key in [k for k in manifest if k not in wanted]:
        path = os.path.join(out_dir, key + ".mp3")
        if os.path.exists(path):
            os.remove(path)
        del manifest[key]

    print(f"{len(todo)} falas para gravar", flush=True)
    tmp = tempfile.mkdtemp(prefix="narr_")
    lock = threading.Lock()
    done = [0]

    def job(item):
        key, h, text, cfg, dst = item
        synth, ext = ENGINES[cfg["engine"]]
        raw = os.path.join(tmp, key.replace("/", "_") + ext)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        try:
            synth(text, cfg, raw, models_dir)
            encode(raw, dst)
            ok = True
        except Exception as e:  # segue com as outras; a fala fica sem áudio e o addon usa a voz do Windows
            print(f"FALHOU {key}: {e}", flush=True)
            ok = False
        with lock:
            done[0] += 1
            if ok:
                manifest[key] = h
            if done[0] % 10 == 0 or done[0] == len(todo):
                print(f"[{done[0]}/{len(todo)}]", flush=True)
                json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=0)

    # Edge é rede (paraleliza bem, mas o serviço corta com muitas conexões); Piper e Kokoro são CPU, em sequência.
    edge_items = [t for t in todo if t[3]["engine"] == "edge"]
    local_items = [t for t in todo if t[3]["engine"] != "edge"]
    os.makedirs(out_dir, exist_ok=True)
    with ThreadPoolExecutor(max_workers=3) as pool:
        futures = [pool.submit(job, t) for t in edge_items]
        for t in local_items:
            job(t)
        for f in futures:
            f.result()
    json.dump(manifest, open(manifest_path, "w", encoding="utf-8"), indent=0)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
