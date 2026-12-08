# Builds the game in Release and gathers everything a player needs into one folder (and a zip):
#
#   HearthAndHarvest\
#     game\          HEARTH-AND-HARVEST.exe, Assimp, the MSVC runtime   (start the game here)
#     assets\        models, animations, world, personas, fonts
#     src\res\shaders
#     models\        the villagers' language model and the small memory model
#     tools\llama\   llama-server (CUDA build) and its DLLs
#     saves\         empty; the game writes the player's save here
#
# The game finds everything through paths like ..\assets, so the layout above must stay as it is.
#
# Run from the repository root:
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1            folder + zip in dist\
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1 -NoZip     folder only
#   ... -SkipBuild                                                         use the Release build already there
param(
    [string]$Out = "dist\HearthAndHarvest",
    [switch]$NoZip,
    [switch]$SkipBuild
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
[Environment]::CurrentDirectory = $root # native tools (robocopy, tar) resolve relative paths from here

function Step($text) { Write-Host "== $text" -ForegroundColor Cyan }
function Copy-Tree($from, $to, [string[]]$exclude = @()) {
    # robocopy: fast for big files; exit codes below 8 mean success
    $rcArgs = @($from, $to, "/E", "/NFL", "/NDL", "/NJH", "/NJS", "/NP")
    if ($exclude.Count) { $rcArgs += "/XF"; $rcArgs += $exclude }
    & robocopy @rcArgs | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "copying $from failed (robocopy $LASTEXITCODE)" }
}

if (-not $SkipBuild) {
    Step "Release build"
    if (-not (Test-Path build)) { New-Item -ItemType Directory build | Out-Null }
    if (-not (Test-Path build\CMakeCache.txt)) { cmake -S . -B build; if ($LASTEXITCODE) { throw "cmake configure failed" } }
    cmake --build build --config Release --target HEARTH-AND-HARVEST --parallel
    if ($LASTEXITCODE) { throw "Release build failed" }
}
$bin = "build\bin\Release"
if (-not (Test-Path "$bin\HEARTH-AND-HARVEST.exe")) { throw "no $bin\HEARTH-AND-HARVEST.exe; run without -SkipBuild" }

$model = "models\villagers-q4_k_m.gguf"
if (-not (Test-Path $model)) { throw "$model is missing: put the trained villager model there first" }
$embed = Get-ChildItem models\embed\*.gguf | Select-Object -First 1
if (-not $embed) { throw "no models\embed\*.gguf (the memory model)" }
$llama = Get-ChildItem tools\llama -Directory | Where-Object { Test-Path "$($_.FullName)\llama-server.exe" } | Select-Object -First 1
if (-not $llama) { throw "no llama-server.exe under tools\llama" }

Step "Fresh folder $Out"
if (Test-Path $Out) { Remove-Item -Recurse -Force $Out }
$game = "$Out\game"
New-Item -ItemType Directory -Force $game, "$Out\saves", "$Out\models\embed", "$Out\src\res", "$Out\tools\llama" | Out-Null

Step "Game"
Copy-Item "$bin\HEARTH-AND-HARVEST.exe" $game
Copy-Item "$bin\*.dll" $game

# The MSVC runtime next to the programs, so players don't need to install anything:
# x86 for the game (32-bit), x64 for llama-server.
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = if (Test-Path $vswhere) { & $vswhere -latest -property installationPath } else { $null }
$crt = if ($vs) { Get-ChildItem "$vs\VC\Redist\MSVC\*\x86\Microsoft.VC*.CRT" -Directory -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1 } else { $null }
if ($crt) {
    Copy-Item "$($crt.FullName)\*.dll" $game
    $crt64 = $crt.FullName -replace '\\x86\\', '\x64\'
} else { Write-Warning "MSVC runtime not found; players may need the Visual C++ Redistributable" }

Step "Assets and shaders"
Copy-Tree assets "$Out\assets" @("*.exe", "*.zip")
Copy-Tree src\res\shaders "$Out\src\res\shaders"

Step "Language models"
Copy-Item $model "$Out\models"
Copy-Item $embed.FullName "$Out\models\embed"

Step "Model server ($($llama.Name))"
$server = "$Out\tools\llama\$($llama.Name)"
New-Item -ItemType Directory -Force $server | Out-Null
# Only what llama-server needs: its exe, the shared DLLs and the licence, not the other llama tools.
Get-ChildItem $llama.FullName -File | Where-Object {
    $_.Name -eq "llama-server.exe" -or $_.Name -eq "llama-server-impl.dll" -or $_.Name -like "LICENSE*" -or
    ($_.Extension -eq ".dll" -and $_.Name -notlike "*-impl.dll")
} | Copy-Item -Destination $server
Get-ChildItem tools\llama -Directory | Where-Object { $_.Name -like "cudart*" } | ForEach-Object { Copy-Tree $_.FullName "$Out\tools\llama\$($_.Name)" }
if ($crt -and (Test-Path $crt64)) { Copy-Item "$crt64\*.dll" $server }

@"
Hearth and Harvest
==================

Start the game: open the "game" folder and run HEARTH-AND-HARVEST.exe.
Keep the folders together: the game looks for assets, models and tools next to the game folder.

The villagers talk through a small language model that runs on your machine. An NVIDIA graphics
card (4 GB or more) makes them answer in about a second; without one it runs on the processor and
is slower. The first start takes a few seconds while the model loads.

Your save is written to the "saves" folder. Delete it to start the village over.
Credits and licences for the art are in assets\CREDITS.md and assets\License.txt.
"@ | Set-Content -Encoding UTF8 "$Out\README.txt"

$size = (Get-ChildItem -Recurse -File $Out | Measure-Object Length -Sum).Sum / 1GB
Step ("Folder ready: {0} ({1:N2} GB)" -f (Resolve-Path $Out), $size)

if (-not $NoZip) {
    $zip = "$Out.zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Step "Zipping (this takes a minute)"
    # Windows' own tar writes zip64, which the over-2 GB package needs (Compress-Archive can't).
    $parent = Split-Path -Parent (Resolve-Path $Out)
    & tar.exe -a -c -f $zip -C $parent (Split-Path -Leaf $Out)
    if ($LASTEXITCODE) { throw "zipping failed" }
    Step ("Zip ready: {0} ({1:N2} GB)" -f (Resolve-Path $zip), ((Get-Item $zip).Length / 1GB))
}
