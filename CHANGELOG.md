# Changelog

All notable changes to Universal Linux App Installer (`uapp`) are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [1.2.1] - 2026-12-31

### Added
- Multi-distro packaging recipes in `packaging/`, `snap/snapcraft.yaml`, `flake.nix`, and `packaging/com.astro.UniversalAppInstaller.metainfo.xml`.
- Automated GitHub Actions workflows for CI (`.github/workflows/ci.yml`), GitHub Pages APT/Arch/Alpine repositories (`.github/workflows/publish-repos.yml`), and Snapcraft (`.github/workflows/publish-snap.yml`).
- Universal 1-line installer script (`scripts/install.sh`).
- Termux support in `scripts/uapp-system` (`TERMUX_VERSION` / unprivileged `pkg install`) and `src/main.c` (`$PREFIX/bin/sh` fallback).
- Community and project documentation (`QUICKSTART.md`, `SECURITY.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `AUTHORS.md`, `CHANGELOG.md`).

## [1.2.0] - 2026-12-31

### Added
- Type 2 AppImage `.desktop` metadata and icon extraction from embedded SquashFS when `unsquashfs` is available.
- Support for `.desktop` `Icon=` entries and displaying exported Flatpak application icons.

## [1.1.0] - 2026-12-23

### Added
- Native system-wide installation via `uapp --system`, `uapp --system-plan`, and the standalone POSIX shell helper `scripts/uapp-system` (`sudo` / `doas`).
- Safer user-local installs with staging and rollback on failure.
- Expanded Linux compatibility across Debian (APT), Fedora (DNF), Arch (Pacman), openSUSE Tumbleweed (Zypper), and Alpine Linux (APK / musl).
- About dialog (`i` header button) with repository and developer links.

## [1.0.0] - 2026-11-24

### Added
- Initial release of Universal Linux App Installer (`uapp`) written in Native C with GTK4 and Libadwaita.
- Graphical drag-and-drop and CLI installation/uninstallation for `.deb`, `.rpm`, `.AppImage`, `.pkg.tar.zst`, `.flatpak`, and portable archives.

[Unreleased]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.2.1...HEAD
[1.2.1]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.2.0...v1.2.1
[1.2.0]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.1.0...v1.2.0
[1.1.0]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/cyberhavik/universal-linux-app-installer/releases/tag/v1.0.0
