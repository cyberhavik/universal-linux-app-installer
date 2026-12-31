# Quickstart — Universal Linux App Installer (`uapp`)

Get `uapp` installed and running in under a minute.

## 1. Install `uapp`

### Debian / Ubuntu / Linux Mint / Pop!_OS (APT Repo)

```bash
curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/gpg.key | sudo gpg --dearmor -o /usr/share/keyrings/uapp.gpg
echo "deb [arch=amd64 signed-by=/usr/share/keyrings/uapp.gpg] https://cyberhavik.github.io/universal-linux-app-installer stable main" | sudo tee /etc/apt/sources.list.d/uapp.list
sudo apt update && sudo apt install universal-app-installer
```

### Fedora (OBS DNF Repo)

```bash
# Replace Fedora_43 with Fedora_42 if on Fedora 42
sudo curl -fsSL https://download.opensuse.org/repositories/home:/cyberhavik/Fedora_43/home:cyberhavik.repo -o /etc/yum.repos.d/home:cyberhavik.repo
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

### Arch Linux (Direct `pacman -U`)

```bash
sudo pacman -U https://github.com/cyberhavik/universal-linux-app-installer/releases/download/v1.2.0/universal-app-installer-1.2.0-1-x86_64.pkg.tar.zst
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
