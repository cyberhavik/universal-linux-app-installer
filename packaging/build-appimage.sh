#!/usr/bin/env bash
# The AppImage uses the host GTK 4 and Libadwaita libraries.
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:?Pass an absolute directory containing the glibc tarball}
[[ $out == /* ]] || exit 2
version=$(cat VERSION)
temp_dir=$(mktemp -d)
trap 'find "$temp_dir" -depth -delete' EXIT
appdir=$temp_dir/AppDir
mkdir -p "$appdir/usr"
tar -xf "$out/uapp-$version-x86_64-glibc.tar.gz" -C "$appdir/usr"
cp packaging/com.astro.UniversalAppInstaller.desktop assets/com.astro.UniversalAppInstaller.svg "$appdir/"
ln -s com.astro.UniversalAppInstaller.svg "$appdir/.DirIcon"
cat > "$appdir/AppRun" <<'APP'
#!/bin/sh
set -eu
exec "$(dirname "$0")/usr/bin/uapp" "$@"
APP
chmod 755 "$appdir/AppRun"
runtime=$temp_dir/runtime
curl -fsSL --retry 2 https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64 -o "$runtime"
printf '%s  %s\n' '617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46' "$runtime" | sha256sum -c -
mksquashfs "$appdir" "$temp_dir/payload" -noappend -all-root -comp gzip -processors 2 -quiet
target=$out/Universal_Linux_App_Installer-$version-x86_64.AppImage
cat "$runtime" "$temp_dir/payload" > "$target"
chmod 755 "$target"
