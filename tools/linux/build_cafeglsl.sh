#!/usr/bin/env bash
# Build CafeGLSL v0.2.0 for Linux into third_party/cafeglsl/glslcompiler: the shader compiler every build's shaders come from, the same
# version and patches as tools/win/build_cafeglsl.ps1 (the Windows patch only guards Windows code, the deterministic one keeps the
# compiled programs the same from build to build). Needs git, python3 with venv, ninja, flex, bison, a C/C++ compiler and zlib headers:
#   Debian/Ubuntu: sudo apt install git python3-venv ninja-build flex bison build-essential zlib1g-dev
#   Fedora:        sudo dnf install git python3 ninja-build flex bison gcc-c++ zlib-devel
#   Arch:          sudo pacman -S git python ninja flex bison base-devel zlib
# Usage: bash tools/linux/build_cafeglsl.sh [--jobs N] [--source DIR] [--venv DIR]
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
JOBS=$(nproc 2>/dev/null || echo 4)
SOURCE=${XDG_CACHE_HOME:-$HOME/.cache}/3dii-u/CafeGLSL
VENV=${XDG_CACHE_HOME:-$HOME/.cache}/3dii-u/cafeglsl-venv
while (( $# )); do
    case $1 in
        --jobs) JOBS=$2; shift 2 ;;
        --source) SOURCE=$2; shift 2 ;;
        --venv) VENV=$2; shift 2 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
REVISION=e3e385c700e6e70dd2d9d6cd015162991084df6b  # upstream v0.2.0
OUTPUT=$ROOT/third_party/cafeglsl

for tool in git python3 ninja flex bison cc c++; do
    command -v "$tool" >/dev/null || { echo "missing: $tool (see the top of this script for the packages)" >&2; exit 1; }
done

if [ ! -d "$SOURCE/.git" ]; then
    mkdir -p "$(dirname "$SOURCE")"
    git -c core.autocrlf=false clone --quiet --depth 1 --branch v0.2.0 https://github.com/Exzap/CafeGLSL.git "$SOURCE"
fi
actual=$(git -C "$SOURCE" rev-parse HEAD)
[ "$actual" = "$REVISION" ] || { echo "CafeGLSL must be v0.2.0 ($REVISION), not $actual" >&2; exit 1; }

for patch in cafeglsl_windows.patch cafeglsl_deterministic.patch; do
    file=$ROOT/tools/win/$patch
    if git -C "$SOURCE" -c core.autocrlf=false apply --reverse --check "$file" 2>/dev/null; then
        continue  # applied already
    fi
    git -C "$SOURCE" -c core.autocrlf=false apply --check "$file"
    git -C "$SOURCE" -c core.autocrlf=false apply "$file"
done

if [ ! -x "$VENV/bin/meson" ]; then
    python3 -m venv "$VENV"
    "$VENV/bin/python" -m pip install --quiet meson mako setuptools packaging
fi
export PATH="$VENV/bin:$PATH"  # meson looks for python3 first, and it needs mako

cd "$SOURCE"
if [ ! -f build-linux/build.ninja ]; then
    meson setup build-linux -Db_sanitize=none -Dtools=glsl -Dvulkan-drivers= -Dgallium-drivers=r600 -Db_lundef=false \
        -Dglx=disabled -Degl=disabled -Dplatforms= -Dllvm=disabled -Dzstd=disabled --buildtype=release
fi
nice -n 10 ninja -C build-linux -j "$JOBS" cafecompiler/glslcompiler.elf
compiler=$SOURCE/build-linux/cafecompiler/glslcompiler.elf
[ -x "$compiler" ] || { echo "ninja did not produce the compiler" >&2; exit 1; }

# replaced last and in one step, so a failed build keeps the compiler that was there
mkdir -p "$OUTPUT"
cp "$compiler" "$OUTPUT/glslcompiler.part"
chmod 755 "$OUTPUT/glslcompiler.part"
mv -f "$OUTPUT/glslcompiler.part" "$OUTPUT/glslcompiler"
echo "built $OUTPUT/glslcompiler"
