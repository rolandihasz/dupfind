# Builds DupFind in release mode and packages a Windows x64 zip.
#
# Run this from a *Qt Command Prompt* (qmake, nmake and windeployqt on PATH),
# or set $env:QT_BIN to your Qt bin directory first, e.g.:
#   $env:QT_BIN = "C:\Qt\6.7.3\msvc2019_64\bin"
#
# Result: dist\dupfind-<version>-windows-x64.zip  (portable; Qt runtime included)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# --- locate the toolchain -----------------------------------------------------
$qmake = if ($env:QT_BIN) { Join-Path $env:QT_BIN 'qmake.exe' } else { 'qmake' }
if (-not (Get-Command $qmake -ErrorAction SilentlyContinue)) {
    throw "qmake not found. Open a Qt Command Prompt, or set `$env:QT_BIN to your Qt bin dir."
}
$windeployqt = if ($env:QT_BIN) { Join-Path $env:QT_BIN 'windeployqt.exe' } else { 'windeployqt' }

$make = if (Get-Command nmake -ErrorAction SilentlyContinue)           { 'nmake' }
        elseif (Get-Command mingw32-make -ErrorAction SilentlyContinue) { 'mingw32-make' }
        else { throw "No make found — install MSVC (nmake) or MinGW-w64 (mingw32-make)." }

# --- shadow build -------------------------------------------------------------
$build = Join-Path $root 'build-win'
if (Test-Path $build) { Remove-Item $build -Recurse -Force }
New-Item -ItemType Directory -Force -Path $build | Out-Null
Set-Location $build

& $qmake "$root\dupfind.pro" "CONFIG+=release"
if ($LASTEXITCODE -ne 0) { throw "qmake failed ($LASTEXITCODE)" }

& $make
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }

Set-Location $root

# --- find the binary ----------------------------------------------------------
$exe = Get-ChildItem -Recurse -Filter dupfind.exe -File |
       Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) { throw "dupfind.exe not found after build" }

# --- version (latest git tag, or 'dev') ---------------------------------------
$version = 'dev'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $tag = & git describe --tags --abbrev=0 2>$null
    if ($LASTEXITCODE -eq 0 -and $tag) { $version = $tag }
}

# --- stage + deploy Qt runtime ------------------------------------------------
$stage = Join-Path $root "dist\dupfind-$version-windows-x64"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Copy-Item $exe.FullName (Join-Path $stage 'dupfind.exe')
Copy-Item (Join-Path $root 'README.md') $stage

& $windeployqt --release --no-translations --compiler-runtime (Join-Path $stage 'dupfind.exe')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }

# --- zip ----------------------------------------------------------------------
$zip = Join-Path $root "dist\dupfind-$version-windows-x64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip
Write-Host "Packaged: $zip" -ForegroundColor Green