<div align="center">

<img src="assets/com.astro.UniversalAppInstaller.svg" width="110" height="110" alt="Universal Linux App Installer Logo" />

# Universal Linux App Installer (`uapp`)

**Review, install, and manage Linux apps from a native GTK desktop.**

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Language: C](https://img.shields.io/badge/Language-Native%20C-00599C.svg?logo=c&logoColor=white)](src/main.c)
[![UI: GTK4 + Libadwaita](https://img.shields.io/badge/UI-GTK4%20%2B%20Libadwaita-4a86cf.svg?logo=gnome&logoColor=white)](src/main.c)
[![Formats: DEB | RPM | AppImage | Arch | Flatpak](https://img.shields.io/badge/Formats-.deb%20%7C%20.rpm%20%7C%20.AppImage%20%7C%20.pkg.tar.zst%20%7C%20.flatpak-8b5cf6.svg)](https://github.com/cyberhavik/universal-linux-app-installer/releases)
[![Release](https://img.shields.io/github/v/release/cyberhavik/universal-linux-app-installer?color=brightgreen)](https://github.com/cyberhavik/universal-linux-app-installer/releases/latest)

<br />

<img src="assets/uapp-screenshot.png" width="720" alt="Universal Linux App Installer GUI Screenshot" />

</div>
---

## Choose how to install a package

### Install for your account

Open uapp, drop a package into the window, review the details, and choose **Install for Me**. For the command line, run `uapp --cli ./application.tar.gz`.

uapp keeps unpacked apps in `~/.local/opt/uapps`, registers desktop shortcuts, and creates a terminal command when that name is free. Updates stage the replacement and preserve the previous files until registration succeeds. User-local directory isolation still gives launched apps your user account’s permissions. Use packages from publishers you trust.

### Install system-wide with sudo or doas

Use a package built for your Linux distribution and CPU. The preview prints the command without running it.

```bash
uapp --system-plan ./application.rpm
uapp --system ./application.rpm
```

uapp invokes the host package manager through `sudo`, or `doas` if sudo is unavailable. The package manager handles its own prompts, dependencies, signature policy, and uninstall records. In the GUI, eligible packages offer **Copy System Command** so you can run the equivalent command in a terminal. System packages are managed through your distro’s package manager.

| Package | System installer |
| --- | --- |
| DEB | APT on Debian and compatible distributions |
| RPM | DNF, Zypper, or Yum where installed |
| Arch package | Pacman |
| APK | Alpine’s APK tool |
| AppImage, portable tar or ZIP, Flatpak | Use **Install for Me** |

### On headless machines and minimal Linux

The standalone [`uapp-system` script](scripts/uapp-system) uses POSIX shell and your system’s package manager. It runs without building the desktop app or installing GTK, including on musl-based systems such as Alpine.

From a source checkout, run:

```bash
sh scripts/uapp-system --plan ./application.apk
sh scripts/uapp-system ./application.apk
```

A source installation also puts `uapp-system` on your PATH. Both entry points share the same package-manager selection and keep its normal prompts and trust policy. Use your distro’s usual installation method if it has no matching manager. NixOS, Guix, and immutable systems may require their own deployment workflow.

Native package installation was tested on Debian (APT), Fedora (DNF with sudo), Arch (Pacman), openSUSE Tumbleweed (Zypper), and Alpine (APK). The GTK build and review dialog were also tested on Alpine x86-64 with musl.

### Format and compatibility notes

- **DEB, RPM, Arch packages, APK, tarballs, ZIP** — User-local extraction requires `bsdtar` from libarchive. It requires an application compatible with your host’s CPU, runtime libraries, and ABI. Dependency installation and package scripts are handled only in system mode. Some archives and packages require the native package manager.
- **Type 2 AppImage** — uapp stages the file, extracts its `.desktop` metadata and app icon from the embedded SquashFS when `unsquashfs` is available (falling back to a generic app icon otherwise), and leaves the original AppImage unchanged when launching. AppImages have their own runtime and FUSE requirements.
- **Flatpak bundles** — Install into the user Flatpak installation. uapp lists user-installed Flatpak apps and offers to keep or remove their Flatpak-managed data. Install Flatpak first.

A recognized package format is only one part of compatibility. For example, extracting a package built for musl does not make its executable compatible with a glibc system.

## Install uapp itself

### Universal 1-Line Installer (Recommended)

Works across **Debian, Ubuntu, Mint, Pop!_OS, Fedora, openSUSE, Arch, CachyOS, Manjaro, Alpine, Nix, and Homebrew**:

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/install.sh | sh
```

### APT repository (Debian, Ubuntu, Linux Mint, Pop!_OS)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | sudo gpg --dearmor -o /usr/share/keyrings/uapp.gpg
echo "deb [arch=amd64 signed-by=/usr/share/keyrings/uapp.gpg] https://cyberhavik.github.io/universal-linux-app-installer stable main" | sudo tee /etc/apt/sources.list.d/uapp.list
sudo apt update
sudo apt install universal-app-installer
```

### Fedora (OBS DNF repository — Fedora 38–45, `x86_64` & `aarch64`)

```bash
sudo curl -fsSL "https://download.opensuse.org/repositories/home:/cyberhavik/Fedora_$(rpm -E %fedora)/home:cyberhavik.repo" -o /etc/yum.repos.d/home:cyberhavik.repo
sudo dnf install universal-app-installer
```

### openSUSE (OBS Zypper repository)

```bash
# openSUSE Tumbleweed (x86_64 / i586)
sudo zypper addrepo https://download.opensuse.org/repositories/home:/cyberhavik/openSUSE_Tumbleweed/home:cyberhavik.repo
sudo zypper refresh
sudo zypper install universal-app-installer

# openSUSE Leap 15.6 (x86_64)
sudo zypper addrepo https://download.opensuse.org/repositories/home:/cyberhavik/15.6/home:cyberhavik.repo
sudo zypper refresh
sudo zypper install universal-app-installer
```

### Nix / NixOS (Flake)

```bash
nix profile install github:cyberhavik/universal-linux-app-installer
```

### Homebrew (Linuxbrew / macOS)

```bash
brew install cyberhavik/tap/universal-app-installer
```

### Flatpak (Any Linux Desktop)

```bash
flatpak remote-add --if-not-exists --user uapp https://cyberhavik.github.io/universal-linux-app-installer/flatpak/uapp.flatpakrepo
flatpak install --user uapp com.astro.UniversalAppInstaller
```

### Snap (Ubuntu / Snap Store)

```bash
sudo snap install universal-app-installer
```

### Arch Linux / CachyOS / Manjaro / EndeavourOS (Pacman repository)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | sudo pacman-key --add -
sudo pacman-key --lsign-key F6A667BA9DB94E5EB8A9374726956FCFB127EA0D
printf '\n[uapp]\nServer = https://cyberhavik.github.io/universal-linux-app-installer/arch/$arch\n' | sudo tee -a /etc/pacman.conf
sudo pacman -Sy universal-app-installer
```

Or install the release package directly:

```bash
sudo pacman -U https://github.com/cyberhavik/universal-linux-app-installer/releases/download/v1.2.0/universal-app-installer-1.2.0-1-x86_64.pkg.tar.zst
```

### Alpine Linux (APK repository)

```bash
sudo wget -qP /etc/apk/keys https://cyberhavik.github.io/universal-linux-app-installer/alpine/uapp@idevsec.com.rsa.pub
echo "https://cyberhavik.github.io/universal-linux-app-installer/alpine/edge/main" | sudo tee -a /etc/apk/repositories
sudo apk update && sudo apk add universal-app-installer
```

### Termux (Android `aarch64`, Termux-X11)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | gpg --dearmor -o "$PREFIX/etc/apt/trusted.gpg.d/uapp.gpg"
echo "deb [arch=aarch64] https://cyberhavik.github.io/universal-linux-app-installer/termux termux main" > "$PREFIX/etc/apt/sources.list.d/uapp.list"
pkg update && pkg install universal-app-installer
```

### Direct release packages

Download the matching **x86-64** package from [v1.2.0 Releases](https://github.com/cyberhavik/universal-linux-app-installer/releases/tag/v1.2.0). Run the corresponding command in the download folder, then open **Universal Linux App Installer** or type `uapp`.

| Distribution | Installation command |
| --- | --- |
| Debian 12+ and compatible Ubuntu releases | `sudo apt install ./universal-app-installer_1.2.0_amd64.deb` |
| Fedora | `sudo dnf install ./universal-app-installer-1.2.0-1.x86_64.rpm` |
| openSUSE Tumbleweed | `sudo zypper install ./universal-app-installer-1.2.0-1.x86_64.rpm` |
| Arch Linux | `sudo pacman -U ./universal-app-installer-1.2.0-1-x86_64.pkg.tar.zst` |

For a portable launch on compatible glibc desktops, make the AppImage executable and run it. It uses host GTK 4.8+, Libadwaita 1.2+, and libarchive tools for archive installs. Add `--appimage-extract-and-run` if FUSE is unavailable.

The glibc and Alpine musl tarballs contain `bin/uapp` and `bin/uapp-system`. Extract the matching archive to a folder and launch `./bin/uapp` from that folder. Desktop libraries are still needed by the GUI. For terminal-only use, download the single `uapp-system` asset and run `sh ./uapp-system --plan ./application.rpm` to preview the native command.

Verify the downloaded file with the release’s `SHA256SUMS`. The binary packages are unsigned and locally installed packages follow your package manager’s trust policy.

To build the current source on Linux you need a C compiler, Make, pkg-config, GTK **4.8+**, and Libadwaita **1.2+**. Here are build and archive dependencies for several distributions.

```bash
# Fedora
sudo dnf install gcc make pkgconf-pkg-config gtk4-devel libadwaita-devel bsdtar

# Debian and Ubuntu
sudo apt install gcc make pkg-config libgtk-4-dev libadwaita-1-dev libarchive-tools

# Arch Linux
sudo pacman -S base-devel gtk4 libadwaita libarchive

# openSUSE
sudo zypper install gcc make pkgconf-pkg-config gtk4-devel libadwaita-devel bsdtar

# Alpine Linux, run as root or with doas
apk add build-base pkgconf gtk4.0-dev libadwaita-dev libarchive-tools
```

```bash
git clone https://github.com/cyberhavik/universal-linux-app-installer.git
cd universal-linux-app-installer
make
make install-user
```

For a shared installation, build as your regular user and then run `sudo make install PREFIX=/usr/local`. Keep the GTK and Libadwaita runtime libraries installed. Install `bsdtar` for archive support and optionally `flatpak` for Flatpak support.

Packaging recipes for additional distributions and stores are included in [`packaging/`](packaging/) (Arch AUR, Alpine `APKBUILD`, Debian source, Fedora/openSUSE `.spec`, Flatpak, FreeBSD port, Homebrew formula, Termux) and [`snap/snapcraft.yaml`](snap/snapcraft.yaml).

## Manage apps and test

```bash
uapp --list
uapp --uninstall app-id
make test
```

Uninstalling a managed archive or AppImage removes its files and owned shortcuts. Personal settings stay in place. Use `uapp --purge` only for an exact Flatpak ID shown by `uapp --list`. The smoke tests require Bash, `bsdtar`, and a regular user account. They use a temporary home.

## Documentation

- [Quickstart](QUICKSTART.md) | [Changelog](CHANGELOG.md) | [Contributing](CONTRIBUTING.md) | [Security](SECURITY.md) | [Code of Conduct](CODE_OF_CONDUCT.md) | [Authors](AUTHORS.md)

## License

Released under the [MIT License](LICENSE).
