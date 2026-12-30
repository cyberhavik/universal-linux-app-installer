#!/usr/bin/env bash
# Build on x86-64 Debian 12 (glibc) or Alpine (musl). Run the tests before packaging.
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:?Pass an absolute output directory}
flavor=${2:?Pass glibc or musl}
[[ $out == /* && $(uname -m) == x86_64 ]] || exit 2
[[ $flavor == glibc || $flavor == musl ]] || exit 2
version=$(cat VERSION)
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'find "$tmp" -depth -delete' EXIT
root=$tmp/root
make
test "$(./uapp --version)" = "uapp $version"
desktop-file-validate packaging/com.astro.UniversalAppInstaller.desktop
make DESTDIR="$root" install
install -Dm644 LICENSE "$root/usr/share/doc/universal-app-installer/copyright"
bsdtar --uid 0 --gid 0 -czf "$out/uapp-$version-x86_64-$flavor.tar.gz" -C "$root/usr" .
if [[ $flavor == musl ]]; then exit 0; fi

install -m755 scripts/uapp-system "$out/uapp-system"
tar --owner=0 --group=0 -czf "$out/rpm-inputs.tar.gz" uapp scripts/uapp-system     packaging/com.astro.UniversalAppInstaller.desktop assets/com.astro.UniversalAppInstaller.svg LICENSE
mkdir "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<META
Package: universal-app-installer
Version: $version
Architecture: amd64
Maintainer: Universal Linux App Installer contributors <172996345+cyberhavik@users.noreply.github.com>
Homepage: https://github.com/cyberhavik/universal-linux-app-installer
Section: utils
Priority: optional
Depends: libc6 (>= 2.34), libgtk-4-1 (>= 4.8), libadwaita-1-0 (>= 1.2), libarchive-tools
Suggests: flatpak, desktop-file-utils, sudo, squashfs-tools
Description: Graphical and native Linux package installer
 Review compatible Linux packages and install them for your account, or use
 the host package manager for a system installation.
META
dpkg-deb --root-owner-group --build "$root" "$out/universal-app-installer_${version}_amd64.deb"
unlink "$root/DEBIAN/control"
rmdir "$root/DEBIAN"
cat >"$root/.PKGINFO" <<META
pkgname = universal-app-installer
pkgbase = universal-app-installer
pkgver = $version-1
pkgdesc = Graphical and native Linux package installer
url = https://github.com/cyberhavik/universal-linux-app-installer
builddate = $(date +%s)
packager = Universal Linux App Installer contributors
size = $(du -sb "$root/usr" | cut -f1)
arch = x86_64
license = MIT
depend = gtk4
depend = libadwaita
depend = libarchive
optdepend = flatpak: install Flatpak bundles
optdepend = squashfs-tools: extract AppImage desktop entries and icons
optdepend = sudo: authorize system package installs
META
install -Dm644 LICENSE "$root/usr/share/licenses/universal-app-installer/LICENSE"
(cd "$root"; bsdtar --uid 0 --gid 0 -cf - .PKGINFO usr | zstd -q -f -o "$out/universal-app-installer-$version-1-x86_64.pkg.tar.zst")
