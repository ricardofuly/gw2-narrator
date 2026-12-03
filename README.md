# GW2 Narrador

Addon para a [Nexus](https://raidcore.gg/Nexus) que narra a história e a lore do mapa enquanto você explora Guild Wars 2 fora de combate, com legendas no estilo de jogos AAA.

- 32 mapas do jogo base, 223 trechos, cerca de 76 minutos de narração em português do Brasil.
- Gatilhos por chegada ao mapa, por setor (polígonos da API oficial) e por tempo parado.
- Pausa ao entrar em combate, abrir o mapa ou carregar, e retoma do início da frase.
- Vozes gravadas: Thalita (narradora), Faber (humanos, sylvari, asura) e Santa (charr, norn). Falas sem áudio usam uma voz do Windows como reserva.
- Dicionário de pronúncia para os nomes do jogo; a legenda mostra sempre o nome original.

## Estrutura

| Pasta | Conteúdo |
| --- | --- |
| `core/` | Lógica em C++ puro: roteiros, máquina de estados da narração, divisão das legendas |
| `plugin/` | DLL da Nexus: MumbleLink, player (Media Foundation + XAudio2), voz SAPI, janela ImGui, legendas |
| `data/scripts/pt-BR/` | Um roteiro JSON por `mapId` |
| `data/voices.json` | Qual voz grava cada papel |
| `data/pronuncia.json` | Como cada nome deve ser falado |
| `data/ESTILO.md` | Guia de voz dos roteiros |
| `tools/` | Geração de áudio, setores, testes de voz e instalação |
| `tests/` | Testes do núcleo (doctest) |

## Compilar

Requer Visual Studio 2026 e CMake 3.25+.

```
cmake --preset x64-release
cmake --build --preset x64-release
out/build/Release/narr_tests.exe
```

## Gerar os áudios

Os áudios não ficam no repositório. Para gerá-los é preciso Python 3, ffmpeg no PATH e internet (para a voz da narradora):

```
python -m venv out/tts-venv
out/tts-venv/Scripts/python -m pip install edge-tts piper-tts kokoro-onnx soundfile
```

Baixe as vozes Piper `pt_BR-faber-medium` em `out/tts-models/piper/` e o modelo Kokoro (`kokoro-v1.0.onnx`, `voices-v1.0.bin`) em `out/tts-models/kokoro/`. Depois:

```
out/tts-venv/Scripts/python -I -u tools/generate_audio.py data out/audio out/tts-models
```

Só são regravadas as falas cujo texto, pronúncia ou voz mudou.

## Instalar

```
powershell -File tools/install.ps1 -GameDir "C:\caminho\para\Guild Wars 2"
```

Copia a DLL, os roteiros, os setores, as vozes e os áudios para `addons/`. Depois ative o **GW2 Narrador** na Nexus; a janela abre com **Alt+Shift+N**.

## Licença

MIT. Os headers em `third_party/` têm licenças próprias, incluídas ao lado de cada um.
