# Contributing to Universal Linux App Installer (`uapp`)

Thanks for your interest in contributing to `uapp`!

## Project Layout

- `src/main.c` — Native C (GTK4 + Libadwaita) desktop application and CLI
- `scripts/uapp-system` — POSIX shell helper for system-wide host package manager installs
- `tests/smoke.sh` — Smoke test suite (runs against a temporary home directory)
- `Makefile` — Build, install, and test targets
- `packaging/` — Multi-distro packaging recipes (APT/Debian, Alpine, Arch AUR, Fedora/openSUSE RPM, Flatpak, FreeBSD, Homebrew, Termux, AppImage)
- `snap/snapcraft.yaml` & `flake.nix` — Snap and Nix Flake definitions

## Development Setup

Install build dependencies for your distribution:

```bash
# Debian / Ubuntu
sudo apt install gcc make pkg-config libgtk-4-dev libadwaita-1-dev libarchive-tools

# Fedora
sudo dnf install gcc make pkgconf-pkg-config gtk4-devel libadwaita-devel bsdtar

# Arch Linux
sudo pacman -S base-devel gtk4 libadwaita libarchive

# openSUSE
sudo zypper install gcc make pkgconf-pkg-config gtk4-devel libadwaita-devel bsdtar

# Alpine Linux
apk add build-base pkgconf gtk4.0-dev libadwaita-dev libarchive-tools
```

Build and run tests:

```bash
make
make test
```

## Pull Request Checklist

1. Fork the repository and create a focused branch from `main`.
2. Keep changes surgical and match the existing C / POSIX shell style (avoid Bashisms in `scripts/uapp-system`).
3. Verify the desktop entry if modified:
   ```bash
   desktop-file-validate packaging/com.astro.UniversalAppInstaller.desktop
   ```
4. Run `make && make test` and confirm it passes with zero warnings.
5. Do not commit compiled binaries, built packages, or signing keys (see `.gitignore`).
6. Open a Pull Request describing what changed, why, and which distribution(s) you tested on.

## Reporting Bugs & Security Issues

- For normal bugs and feature requests, open a [GitHub Issue](https://github.com/cyberhavik/universal-linux-app-installer/issues) with your distro, `uapp --version`, and reproduction steps.
- For security vulnerabilities, **do not** open a public issue — follow [SECURITY.md](SECURITY.md).
