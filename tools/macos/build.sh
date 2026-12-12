#!/usr/bin/env bash
# Builds the 3Dii U Builder for a Mac with an Apple chip, on that Mac, and checks it:  bash tools/macos/build.sh
# Needs Homebrew, Xcode's command line tools, and our built Aroma update loader with its matching source (builder/README.md).
# Ends with builder/dist/*.dmg (the app) and mac-report.zip (the log, pictures of the window and the checks' results, to send back).
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[ "$(uname)" = Darwin ] || { echo 'This script is for a Mac.' >&2; exit 1; }
[ "$(uname -m)" = arm64 ] || { echo 'This test is for Macs with an Apple chip (M1 or newer).' >&2; exit 1; }
export THREEDII_AROMA_MODULE=${THREEDII_AROMA_MODULE:-"$ROOT/aroma/RPXLoadingModule.wms"}
export THREEDII_AROMA_SOURCE=${THREEDII_AROMA_SOURCE:-"$ROOT/aroma/RPXLoadingModule"}
if [[ ! -r "$THREEDII_AROMA_MODULE" || $(head -c 4 "$THREEDII_AROMA_MODULE") != $'\x7fELF' ||
      ! -f "$THREEDII_AROMA_SOURCE/src/DevBundlePaths.h" || ! -f "$THREEDII_AROMA_SOURCE/LICENSE" ]]; then
    echo 'Set THREEDII_AROMA_MODULE to the built RPXLoadingModule.wms and THREEDII_AROMA_SOURCE to its matching source checkout. See builder/README.md.' >&2
    exit 1
fi
xcode-select -p >/dev/null 2>&1 || { echo "Run this first: xcode-select --install" >&2; exit 1; }
command -v brew >/dev/null || { echo 'Install Homebrew first: https://brew.sh' >&2; exit 1; }
cat <<EOF
This will:
  - install with Homebrew, if missing: bison flex ninja pkgconf python@3.12
  - install devkitPro's pacman, if missing (asks for your Mac's password), and with it the Wii U compiler, into /opt/devkitpro
  - put Python packages in mac-work/venv, and the CafeGLSL source in mac-work, in this folder
  - build the app, then open its window for a few seconds to take pictures of it
It needs about 10 GB and may take an hour the first time. Run it again after an error: what is done is kept.
EOF
read -r -p 'Go ahead? [y/N] ' answer
[[ $answer = [yY]* ]] || exit 0

REPORT=$ROOT/mac-work/report
rm -rf "$REPORT"
mkdir -p "$REPORT"
finish() {
    status=$?
    trap - EXIT
    echo "ended with $status"
    sleep 1  # tee's last lines
    (cd "$ROOT/mac-work" && rm -f ../mac-report.zip && zip -qr ../mac-report.zip report)
    echo "Please send back: $ROOT/mac-report.zip (its log names this Mac's folders)"
    exit $status
}
trap finish EXIT
exec > >(tee "$REPORT/build.log") 2>&1
sw_vers; sysctl -n machdep.cpu.brand_string; xcrun clang --version | head -1
export MACOSX_DEPLOYMENT_TARGET=13.0 DEVKITPRO=/opt/devkitpro XDG_CACHE_HOME=$ROOT/mac-work/cache

step() { echo; echo "==== $*"; }
step 'Homebrew packages'
for p in bison flex ninja pkgconf python@3.12; do brew list "$p" >/dev/null 2>&1 || brew install "$p"; done

step 'CafeGLSL v0.2.0, the shader compiler (the part that has never been built on a Mac)'
if [ ! -x third_party/cafeglsl/glslcompiler ]; then
    PATH="$(brew --prefix bison)/bin:$(brew --prefix flex)/bin:$(brew --prefix python@3.12)/libexec/bin:$PATH" bash tools/linux/build_cafeglsl.sh
fi
file third_party/cafeglsl/glslcompiler
otool -L third_party/cafeglsl/glslcompiler
if otool -L third_party/cafeglsl/glslcompiler | tail -n +2 | grep -vE '^[[:space:]]*(/usr/lib/|/System/)'; then
    echo 'WARNING: the shader compiler needs the libraries above, which other Macs may not have'
fi

step 'The Wii U compiler (devkitPro)'
pacman_path() { command -v dkp-pacman || ls /opt/devkitpro/pacman/bin/dkp-pacman /usr/local/bin/dkp-pacman 2>/dev/null | head -1 || true; }
if [ ! -x /opt/devkitpro/devkitPPC/bin/powerpc-eabi-g++ ] || [ ! -x /opt/devkitpro/tools/bin/elf2rpl ] || [ ! -d /opt/devkitpro/wut ]; then
    if [ -z "$(pacman_path)" ]; then
        pkg=$ROOT/mac-work/devkitpro-pacman-installer.pkg
        curl -fSL -o "$pkg" https://github.com/devkitPro/pacman/releases/download/v6.0.2/devkitpro-pacman-installer.pkg
        echo "da74156211cd3d8664ba7fb95544fbc0a2fbef1dd87b1a6bfafb30d2d446cd30  $pkg" | shasum -a 256 -c
        sudo installer -pkg "$pkg" -target /
    fi
    PACMAN=$(pacman_path)
    [ -n "$PACMAN" ] || { echo 'dkp-pacman was not found after its installer ran. Restart the Mac and run this again.'; exit 1; }
    sudo "$PACMAN" -Sy --noconfirm
    sudo "$PACMAN" -S --needed --noconfirm devkitppc-gcc devkitppc-binutils devkitppc-newlib devkitppc-crtls wut wut-tools general-tools
fi
file /opt/devkitpro/devkitPPC/bin/powerpc-eabi-g++ /opt/devkitpro/tools/bin/elf2rpl
/opt/devkitpro/devkitPPC/bin/powerpc-eabi-g++ --version | head -1

step 'Python packages, makerom and the second shader compiler'
[ -x mac-work/venv/bin/python ] || "$(brew --prefix python@3.12)/bin/python3.12" -m venv mac-work/venv
PY=$ROOT/mac-work/venv/bin/python
"$PY" -m pip install --quiet PySide6-Essentials==6.12.0 pyinstaller pyctr pycryptodome cryptography pillow certifi
export SSL_CERT_FILE=${SSL_CERT_FILE:-/etc/ssl/cert.pem}
"$PY" tools/setup.py

step 'Checks that need no game (a failure here does not stop the build)'
for t in test_app test_window test_window_features test_updater test_covers test_saves test_user_files; do
    if "$PY" "builder/$t.py" > "$REPORT/$t.log" 2>&1; then echo "ok      $t"; else echo "FAILED  $t"; tail -5 "$REPORT/$t.log"; fi
done

step 'The app'
"$PY" builder/make_app.py ${RELEASE:+--release "$RELEASE"}  # RELEASE=builder-<version>-macos-<date>.1 for a release

step 'The finished app, checked by itself'
APP="$ROOT/builder/dist/3Dii U Builder/3Dii U Builder.app/Contents/MacOS/3Dii U Builder"
unset DEVKITPRO SSL_CERT_FILE
failed=0
"$APP" "$ROOT/tools/macos/check_app.py" "$ROOT/mac-work/check" || failed=1
cp mac-work/check/result.json "$REPORT/" || true
"$APP" "$ROOT/tools/macos/check_window.py" "$REPORT/window" || failed=1
ls -lh builder/dist/*.dmg
[ $failed = 0 ] && echo 'ALL GOOD: open the .dmg in builder/dist and try the app.' || echo 'The app was made, but a check failed: see above.'
exit $failed
