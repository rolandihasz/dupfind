#!/usr/bin/env bash
# Builds DupFind in release mode and packages a Linux x64 tar.gz.
#
# Works on any distro with a C++ toolchain and Qt 6 dev packages installed:
#   Debian / Ubuntu     : sudo apt install build-essential qt6-base-dev
#   Fedora / RHEL fam.  : sudo dnf install gcc gcc-c++ make qt6-qtbase-devel
#
# Result: dist/dupfind-<version>-linux-x64.tar.gz
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

# --- locate qmake (prefer the Qt 6 one) ---------------------------------------
qmake_bin="$(command -v qmake6 || command -v qmake-qt6 || command -v qmake || true)"
if [ -z "$qmake_bin" ]; then
    echo "error: no qmake found on PATH." >&2
    echo "  Debian/Ubuntu    : sudo apt install build-essential qt6-base-dev" >&2
    echo "  Fedora/RHEL fam. : sudo dnf install gcc gcc-c++ make qt6-qtbase-devel" >&2
    exit 1
fi

# --- version (latest git tag, or 'dev') ---------------------------------------
version="dev"
if command -v git >/dev/null 2>&1; then
    tag="$(git describe --tags --abbrev=0 2>/dev/null || true)"
    if [ -n "$tag" ]; then version="$tag"; fi
fi

# --- shadow build -------------------------------------------------------------
build="$root/build-linux"
rm -rf "$build"
mkdir -p "$build"
cd "$build"

"$qmake_bin" "$root/dupfind.pro" "CONFIG+=release"
make -j"$(nproc)"

cd "$root"

# --- find the binary ----------------------------------------------------------
exe=""
for cand in ./dupfind ./release/dupfind "$build/dupfind" "$build/release/dupfind"; do
    if [ -x "$cand" ]; then exe="$cand"; break; fi
done
if [ -z "$exe" ]; then
    exe="$(find "$build" -type f -name dupfind -perm -u+x | head -n1)"
fi
[ -n "$exe" ] || { echo "error: binary not found after build" >&2; exit 1; }

# --- stage + package ----------------------------------------------------------
stage="$root/dist/dupfind-$version-linux-x64"
rm -rf "$stage"
mkdir -p "$stage"
cp "$exe" "$stage/dupfind"
cp "$root/README.md" "$stage/"
tar -czf "$root/dist/dupfind-$version-linux-x64.tar.gz" -C "$root/dist" "dupfind-$version-linux-x64"
echo "Packaged: $root/dist/dupfind-$version-linux-x64.tar.gz"