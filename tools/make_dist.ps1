# Builds the playable release: the game folder from the original DVD, plus our d3d9.dll, launcher, settings and readme.
# Usage: powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Iso "path\to\Singles2.iso"]
#        [-Exe "path\to\Singles2.exe 1.4"] [-NoZip]
# Writes dist\Singles 2 - Triple Trouble\ and dist\Singles2-TripleTrouble-Revived.zip. Needs Python 3 (pefile, Pillow),
# 7-Zip and Visual Studio 2022 (C++).
param([string]$Iso = "", [string]$Exe = "", [switch]$NoZip)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Singles 2 - Triple Trouble"
$zip = Join-Path $dist "Singles2-TripleTrouble-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$srcArgs = @()
if ($Iso) { $srcArgs += "--iso", $Iso }
if ($Exe) { $srcArgs += "--exe", $Exe }
python -I (Join-Path $root "tools\build.py") @srcArgs --out $game --port
if ($LASTEXITCODE) { throw "tools\build.py failed" }
# everything the game needs, Microsoft's d3dx9_28.dll too
foreach ($f in "Singles2TripleTrouble.exe", "Singles2Revived.ini", "README-Revived.txt", "Singles2.exe", "d3d9.dll",
               "d3dx9_28.dll", "Config\game.cfg", "Config\user.cfg", "Config\langItalian.cfg", "Config\langIntEnglish.cfg",
               "Config\gameLang.cfg", "Video\IntroF.mpg", "Texture\guiLogoSingles.png", "Texture\guiLogoSingles.dds",
               "Lang\English\Video\IntroF.mpg", "Lang\English\Texture\guiLogoSingles.dds",
               "Lang\French\Config\gameLang.cfg") {
    if (-not (Test-Path (Join-Path $game $f))) { throw "$f missing from $game" }
}
# Nothing of anyone's play: the folder is made from the original files only, but check (saves, photos, log). The game's
# own starting points are savegameStart*.
$personal = Get-ChildItem $game -Recurse -File | Where-Object { $_.Extension -eq '.log' -or
    $_.DirectoryName -like '*\Screenshots' -or ($_.Name -like 'savegame*' -and $_.Name -notlike 'savegameStart*') }
if ($personal) { throw "not for the release: $($personal.FullName -join ', ')" }

if ($NoZip) { Write-Output "$game ready"; exit 0 }
& $sevenZip a -tzip -mx=7 -mmt=8 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
$size = (Get-Item $zip).Length
if ($size -ge 2GB) { throw "$zip is $([math]::Round($size / 1GB, 2)) GB: GitHub's release assets stop at 2 GB" }
Write-Output "$zip ($([math]::Round($size / 1MB, 1)) MB)"
