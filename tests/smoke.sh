#!/usr/bin/env bash
# Exercise the installer with harmless, locally built application fixtures.
set -euo pipefail
uapp=${1:?Pass the built uapp executable}
system_script=$(dirname "$0")/../scripts/uapp-system
command -v bsdtar >/dev/null
sandbox=$(mktemp -d)
trap 'find "$sandbox" -depth -delete' EXIT
export HOME="$sandbox/User With Spaces"
export XDG_CONFIG_HOME="$HOME/.config"
export XDG_DATA_HOME="$HOME/.local/share"
mkdir -p "$HOME/.local/bin" "$XDG_CONFIG_HOME/demo" "$sandbox/payload/usr/bin"
fixture="$sandbox/demo.tar.gz"
launcher="$HOME/.local/opt/uapps/demo/launcher.sh"
desktop="$XDG_DATA_HOME/applications/astro-uapp-demo.desktop"

build_fixture() {
    printf '#!/bin/sh\nprintf "%%s\\n" "%s"\n' "$1" > "$sandbox/payload/usr/bin/demo"
    chmod 755 "$sandbox/payload/usr/bin/demo"
    tar -czf "$fixture" -C "$sandbox/payload" .
}

printf 'unrelated command\n' > "$HOME/.local/bin/demo"
printf 'preserved\n' > "$XDG_CONFIG_HOME/demo/settings"
build_fixture first
"$uapp" --cli "$fixture"
"$uapp" --list | grep -q demo
[[ $("$launcher") == first ]]
[[ $(cat "$HOME/.local/bin/demo") == 'unrelated command' ]]
if command -v desktop-file-validate >/dev/null; then desktop-file-validate "$desktop"; fi

build_fixture second
"$uapp" --cli "$fixture"
[[ $("$launcher") == second ]]
printf 'invalid archive\n' > "$fixture"
if "$uapp" --cli "$fixture"; then exit 1; fi
[[ $("$launcher") == second ]]
[[ $(cat "$XDG_CONFIG_HOME/demo/settings") == preserved ]]

build_fixture third
chmod 555 "$(dirname "$desktop")"
if "$uapp" --cli "$fixture"; then
    chmod 755 "$(dirname "$desktop")"
    exit 1
fi
chmod 755 "$(dirname "$desktop")"
[[ $("$launcher") == second ]]


if "$uapp" --purge demo; then exit 1; fi
"$uapp" --uninstall demo
[[ ! -e "$launcher" && ! -e "$desktop" ]]
[[ $(cat "$HOME/.local/bin/demo") == 'unrelated command' ]]
[[ $(cat "$XDG_CONFIG_HOME/demo/settings") == preserved ]]
"$uapp" --list | grep -q 'No applications installed yet'

if command -v dpkg-deb >/dev/null; then
    build_fixture second
    mkdir -p "$sandbox/payload/DEBIAN"
    cat > "$sandbox/payload/DEBIAN/control" <<'META'
Package: demo
Version: 1.0
Architecture: all
Maintainer: Test <test@example.invalid>
Description: Test fixture for uapp
META
    dpkg-deb --build "$sandbox/payload" "$sandbox/demo.deb"
    "$uapp" --cli "$sandbox/demo.deb"
    [[ $("$launcher") == second ]]
    "$uapp" --uninstall demo
    desktop_plan=$("$uapp" --system-plan "$sandbox/demo.deb")
    shell_plan=$("$system_script" --plan "$sandbox/demo.deb")
    [[ $desktop_plan == "$shell_plan" && $shell_plan == *apt-get*install* ]]
fi

# Verify .desktop Icon= selection for archive packages
icon_payload="$sandbox/icon-payload"
mkdir -p "$icon_payload/usr/bin" "$icon_payload/usr/share/applications" \
         "$icon_payload/usr/share/icons/hicolor/256x256/apps" "$icon_payload/usr/share/pixmaps"
printf '#!/bin/sh\necho icon-ok\n' > "$icon_payload/usr/bin/demoicon"
chmod 755 "$icon_payload/usr/bin/demoicon"
cat > "$icon_payload/usr/share/applications/demoicon.desktop" <<'DT'
[Desktop Entry]
Type=Application
Name=DemoIcon
Exec=/usr/bin/demoicon %U
Icon=demoicon-real
Categories=Utility;
DT
printf 'wrong-pixmap' > "$icon_payload/usr/share/pixmaps/zzz-wrong.png"
printf '\211PNG\r\n\032\nreal-icon' > "$icon_payload/usr/share/icons/hicolor/256x256/apps/demoicon-real.png"
tar -czf "$sandbox/demoicon.tar.gz" -C "$icon_payload" .
"$uapp" --cli "$sandbox/demoicon.tar.gz"
[[ -f "$HOME/.local/opt/uapps/demoicon/icon.png" ]]
cmp -s "$icon_payload/usr/share/icons/hicolor/256x256/apps/demoicon-real.png" "$HOME/.local/opt/uapps/demoicon/icon.png"
grep -q "^Icon=$HOME/.local/opt/uapps/demoicon/icon.png$" "$XDG_DATA_HOME/applications/astro-uapp-demoicon.desktop"
"$uapp" --uninstall demoicon

# Verify Type 2 AppImage SquashFS .desktop and symlinked .DirIcon extraction
if command -v mksquashfs >/dev/null && command -v unsquashfs >/dev/null && command -v python3 >/dev/null; then
    ai_root="$sandbox/ai-root"
    mkdir -p "$ai_root/usr/share/icons/hicolor/512x512/apps"
    cat > "$ai_root/ai.demo.app.desktop" <<'DT'
[Desktop Entry]
Type=Application
Name=DemoAI
Exec=AppRun %U
Icon=demoai
X-AppImage-Version=2.3.4
Comment=AppImage Icon Test
Categories=Utility;
DT
    printf '\211PNG\r\n\032\nappimage-icon' > "$ai_root/usr/share/icons/hicolor/512x512/apps/demoai.png"
    ln -s usr/share/icons/hicolor/512x512/apps/demoai.png "$ai_root/.DirIcon"
    mksquashfs "$ai_root" "$sandbox/demoai.sqfs" -noappend -quiet >/dev/null
    python3 - "$sandbox/demoai.sqfs" "$sandbox/DemoAI.AppImage" <<'PY'
import struct, sys
sqfs = open(sys.argv[1], "rb").read()
ehdr = bytearray(64)
ehdr[0:4] = b"\x7fELF"
ehdr[4] = 2      # ELFCLASS64
ehdr[5] = 1      # ELFDATA2LSB
ehdr[6] = 1      # EV_CURRENT
ehdr[8:11] = b"AI\x02"
struct.pack_into("<H", ehdr, 18, 62)   # EM_X86_64
struct.pack_into("<Q", ehdr, 40, 64)   # e_shoff = 64
struct.pack_into("<H", ehdr, 58, 64)   # e_shentsize = 64
struct.pack_into("<H", ehdr, 60, 1)    # e_shnum = 1 -> offset 128
with open(sys.argv[2], "wb") as out:
    out.write(ehdr)
    out.write(b"\x00" * 64)
    out.write(sqfs)
PY
    "$uapp" --cli "$sandbox/DemoAI.AppImage"
    [[ -f "$HOME/.local/opt/uapps/demoai/icon.png" ]]
    cmp -s "$ai_root/usr/share/icons/hicolor/512x512/apps/demoai.png" "$HOME/.local/opt/uapps/demoai/icon.png"
    grep -q "^Icon=$HOME/.local/opt/uapps/demoai/icon.png$" "$XDG_DATA_HOME/applications/astro-uapp-demoai.desktop"
    grep -q "^Version=2.3.4$" "$HOME/.local/opt/uapps/demoai/metadata.ini"
    "$uapp" --uninstall demoai
fi

echo 'Installer checks passed'
