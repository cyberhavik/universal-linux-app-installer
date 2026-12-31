# Quickstart — Universal Linux App Installer (`uapp`)

Get `uapp` installed and running in under a minute.

## 1. Install `uapp`

### Universal 1-Line Installer (Any Supported Distro)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/install.sh | sh
```

### Debian / Ubuntu / Linux Mint / Pop!_OS (APT Repo)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | sudo gpg --dearmor -o /usr/share/keyrings/uapp.gpg
echo "deb [arch=amd64 signed-by=/usr/share/keyrings/uapp.gpg] https://cyberhavik.github.io/universal-linux-app-installer stable main" | sudo tee /etc/apt/sources.list.d/uapp.list
sudo apt update && sudo apt install universal-app-installer
```

### Fedora (OBS DNF Repo — Fedora 41–45)

```bash
sudo curl -fsSL "https://download.opensuse.org/repositories/home:/cyberhavik/Fedora_$(rpm -E %fedora)/home:cyberhavik.repo" -o /etc/yum.repos.d/home:cyberhavik.repo
sudo dnf install universal-app-installer
```

### openSUSE (OBS Zypper Repo)

```bash
# Tumbleweed (use 15.6 instead of openSUSE_Tumbleweed for Leap 15.6)
sudo zypper addrepo https://download.opensuse.org/repositories/home:/cyberhavik/openSUSE_Tumbleweed/home:cyberhavik.repo
sudo zypper refresh && sudo zypper install universal-app-installer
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

### Arch Linux / CachyOS / Manjaro (Pacman Repo)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | sudo pacman-key --add -
sudo pacman-key --lsign-key F6A667BA9DB94E5EB8A9374726956FCFB127EA0D
printf '\n[uapp]\nServer = https://cyberhavik.github.io/universal-linux-app-installer/arch/$arch\n' | sudo tee -a /etc/pacman.conf
sudo pacman -Sy universal-app-installer
```

### Alpine Linux (APK Repo)

```bash
sudo wget -qP /etc/apk/keys https://cyberhavik.github.io/universal-linux-app-installer/alpine/uapp@idevsec.com.rsa.pub
echo "https://cyberhavik.github.io/universal-linux-app-installer/alpine/edge/main" | sudo tee -a /etc/apk/repositories
sudo apk update && sudo apk add universal-app-installer
```

### Termux (`pkg install`, `aarch64` + Termux-X11)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | gpg --dearmor -o "$PREFIX/etc/apt/trusted.gpg.d/uapp.gpg"
echo "deb [arch=aarch64] https://cyberhavik.github.io/universal-linux-app-installer/termux termux main" > "$PREFIX/etc/apt/sources.list.d/uapp.list"
pkg update && pkg install universal-app-installer
```

### Direct Package Download (Fedora, openSUSE, Arch, Debian)

Download the matching `x86-64` file from [Releases](https://github.com/cyberhavik/universal-linux-app-installer/releases/latest) and run:

```bash
# Debian / Ubuntu
sudo apt install ./universal-app-installer_1.2.0_amd64.deb

# Fedora
sudo dnf install ./universal-app-installer-1.2.0-1.x86_64.rpm

# openSUSE
sudo zypper install ./universal-app-installer-1.2.0-1.x86_64.rpm

# Arch Linux
sudo pacman -U ./universal-app-installer-1.2.0-1-x86_64.pkg.tar.zst
```

### Build from Source

Requires `gcc`, `make`, `pkg-config`, GTK `4.8+`, Libadwaita `1.2+`, and `bsdtar` (`libarchive`):

```bash
git clone https://github.com/cyberhavik/universal-linux-app-installer.git
cd universal-linux-app-installer
make && make install-user
```

Verify the install:

```bash
uapp --version
```

---

## 2. Install an Application

### Desktop GUI
1. Launch **Universal Linux App Installer** (or run `uapp`).
2. Drag and drop a `.deb`, `.rpm`, `.AppImage`, `.pkg.tar.zst`, `.flatpak`, `.tar.*`, or `.zip` file.
3. Review package details and click **Install for Me** (user-local in `~/.local/opt/uapps`) or **Copy System Command**.

### Terminal (CLI)

```bash
# User-local install (no root required)
uapp --cli ./application.tar.gz

# Preview system-wide install command without running it
uapp --system-plan ./application.rpm

# Run system-wide install via host package manager (sudo or doas)
uapp --system ./application.rpm
```

### Headless / Minimal Linux (no GTK required)

```bash
sh scripts/uapp-system --plan ./application.apk
sh scripts/uapp-system ./application.apk
```

---

## 3. List and Uninstall Apps

```bash
# List installed apps managed by uapp
uapp --list

# Remove an installed app (keeps personal settings)
uapp --uninstall <app-id>

# Remove a user Flatpak and its managed data
uapp --purge <flatpak-id>
```
