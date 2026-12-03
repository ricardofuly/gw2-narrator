# Copia a DLL e os dados do addon para a pasta de addons do GW2.
# Uso: powershell -File tools/install.ps1 [-GameDir "F:\SteamLibrary\steamapps\common\Guild Wars 2"]
param(
  [string]$GameDir = "F:\SteamLibrary\steamapps\common\Guild Wars 2"
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$dll = Join-Path $root "out\build\Release\GW2Narrador.dll"
$addons = Join-Path $GameDir "addons"
$dataDir = Join-Path $addons "GW2Narrador"

if (-not (Test-Path $dll)) { throw "DLL não encontrada. Rode: cmake --build --preset x64-release" }
if (-not (Test-Path $addons)) { throw "Pasta de addons não encontrada: $addons (a Nexus está instalada?)" }

New-Item -ItemType Directory -Force (Join-Path $dataDir "scripts") | Out-Null
Copy-Item $dll $addons -Force
Copy-Item (Join-Path $root "data\sectors.json") $dataDir -Force
Copy-Item (Join-Path $root "data\voices.json") $dataDir -Force
Copy-Item (Join-Path $root "data\scripts\*") (Join-Path $dataDir "scripts") -Recurse -Force
$audio = Join-Path $root "out\audio"
if (Test-Path $audio) {
  New-Item -ItemType Directory -Force (Join-Path $dataDir "audio") | Out-Null
  Copy-Item (Join-Path $audio "*") (Join-Path $dataDir "audio") -Recurse -Force -Exclude "manifest.json"
} else {
  Write-Output "Sem áudios gravados (rode tools/generate_audio.py): o addon vai usar a voz do Windows."
}
Write-Output "Instalado em $addons"
