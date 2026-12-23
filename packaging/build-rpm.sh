#!/usr/bin/env bash
# Use the tested glibc binary from build-release.sh to produce the RPM.
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:?Pass an absolute output directory containing rpm-inputs.tar.gz}
[[ $out == /* ]] || exit 2
version=$(cat VERSION)
tmp=$(mktemp -d)
trap 'find "$tmp" -depth -delete' EXIT
mkdir -p "$tmp"/{input,SOURCES}
tar -xf "$out/rpm-inputs.tar.gz" -C "$tmp/input"
install -m755 "$tmp/input/uapp" "$tmp/input/scripts/uapp-system" "$tmp/SOURCES/"
install -m644 "$tmp/input/LICENSE" "$tmp/input/packaging/"*.desktop "$tmp/input/assets/"*.svg "$tmp/SOURCES/"
rpmbuild -bb --define "_topdir $tmp" --define "uapp_version $version" packaging/universal-app-installer.spec
cp "$tmp"/RPMS/x86_64/*.rpm "$out/"
