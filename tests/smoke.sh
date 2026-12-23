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

echo 'Installer checks passed'
