# Changelog

All notable changes to Universal Linux App Installer (`uapp`) are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Multi-distro packaging recipes in `packaging/` (Debian source, Alpine `APKBUILD`, Arch AUR `PKGBUILD`/`.SRCINFO`, Fedora/openSUSE source `.spec`, Flatpak manifest, FreeBSD port, Homebrew formula, Termux recipe), `snap/snapcraft.yaml`, and `flake.nix`.
- Automated GitHub Actions workflow (`.github/workflows/publish-repos.yml`) to build and publish a GPG-signed APT repository on GitHub Pages.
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

[Unreleased]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.2.0...HEAD
[1.2.0]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.1.0...v1.2.0
[1.1.0]: https://github.com/cyberhavik/universal-linux-app-installer/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/cyberhavik/universal-linux-app-installer/releases/tag/v1.0.0
