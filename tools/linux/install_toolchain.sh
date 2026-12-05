#!/usr/bin/env bash
# Installs the Wii U toolchain (devkitPPC, wut) on Linux without root, as tools/win/install_toolchain.sh does on Windows: the distribution's
# own pacman (Fedora: sudo dnf install pacman; Arch has it) with its own config, database and keys under ~/devkitpro, so the system's
# package setup stays as it is. The toolchain ends up in ~/devkitpro/opt/devkitpro: point DEVKITPRO there (this script prints the line).
# Downloaded packages stay in ~/devkitpro/pacman/cache, because devkitPro's server only keeps the newest versions.
#   bash tools/linux/install_toolchain.sh                      the packages the build needs
#   bash tools/linux/install_toolchain.sh list                 what the server has
#   DKP_ROOT=/somewhere bash tools/linux/install_toolchain.sh  another folder
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
KEYRING=$HERE/../../toolchain/keyring
R=${DKP_ROOT:-$HOME/devkitpro}
P=$R/pacman
command -v pacman >/dev/null || { echo "needs pacman: sudo dnf install pacman (Fedora), or your distribution's package of it" >&2; exit 1; }
# pacman and pacman-key refuse to run as an ordinary user, even on a root of their own: fakeroot lets them, and the files stay this user's
FR=""
if [ "$(id -u)" != 0 ]; then
    command -v fakeroot >/dev/null || { echo "needs fakeroot: sudo dnf install fakeroot (Fedora)" >&2; exit 1; }
    FR=fakeroot
fi
mkdir -p "$P/db" "$P/cache" "$P/gnupg" "$P/hooks"
cat > "$P/pacman.conf" <<EOF
[options]
RootDir     = $R
DBPath      = $P/db/
CacheDir    = $P/cache/
LogFile     = $P/pacman.log
GPGDir      = $P/gnupg/
HookDir     = $P/hooks/
Architecture = x86_64
SigLevel    = Required DatabaseOptional
LocalFileSigLevel = Optional
ParallelDownloads = 3

[dkp-libs]
Server = https://pkg.devkitpro.org/packages

[dkp-linux]
Server = https://pkg.devkitpro.org/packages/linux/\$arch
EOF
PK="$FR pacman-key --config $P/pacman.conf --gpgdir $P/gnupg"
if [ ! -f "$P/gnupg/trustdb.gpg" ]; then
    $PK --init >/dev/null 2>&1
    $PK --add "$KEYRING/devkitpro.gpg" 2>&1 | tail -1
    cut -d: -f1 "$KEYRING/devkitpro-trusted" | grep -v '^#' | while read -r f; do [ -n "$f" ] && $PK --lsign-key "$f" 2>&1 | tail -1; done
fi
PAC="$FR pacman --config $P/pacman.conf --noconfirm"
pacman -S --help 2>&1 | grep -q -- --disable-sandbox && PAC="$PAC --disable-sandbox"  # pacman 7's download sandbox needs root
$PAC -Sy 2>&1 | tail -3
if [ "${1:-}" = list ]; then
    $PAC -Sl dkp-linux | grep -E 'devkitppc|wut|general-tools' | cut -c1-80
    $PAC -Sl dkp-libs | grep -E 'devkitppc|wut |wut-' | cut -c1-80
    exit 0
fi
PACKAGES=("$@")
(( ${#PACKAGES[@]} )) || PACKAGES=(devkitppc-gcc devkitppc-binutils devkitppc-newlib devkitppc-crtls wut wut-tools general-tools)
# -dd: their dependencies only name the rest of a full devkitPro install. --noscriptlet: those only set up that install's shell.
$PAC -S -dd --noscriptlet --needed "${PACKAGES[@]}" 2>&1 | grep -vE 'checking|loading|resolving' | tail -12 | cut -c1-120
gpgconf --homedir "$P/gnupg" --kill all 2>/dev/null || true
$PAC -Q | cut -c1-60
echo "finished. For the build:  export DEVKITPRO=$R/opt/devkitpro"
