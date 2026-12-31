#!/bin/sh
# SPDX-License-Identifier: MIT
# Universal 1-line installer for Universal Linux App Installer (uapp).
# Usage: curl -fsSL https://cyberhavik.github.io/universal-linux-app-installer/install.sh | sh
set -eu

PAGES_BASE="https://cyberhavik.github.io/universal-linux-app-installer"
OBS_BASE="https://download.opensuse.org/repositories/home:/cyberhavik"
GPG_FPR="F6A667BA9DB94E5EB8A9374726956FCFB127EA0D"

DRY_RUN=0
if [ "${1:-}" = "--dry-run" ] || [ "${1:-}" = "--plan" ]; then
    DRY_RUN=1
fi

run_root() {
    if [ "$DRY_RUN" -eq 1 ]; then
        printf '[dry-run] %s\n' "$*"
        return 0
    fi
    if [ "$(id -u)" -eq 0 ]; then
        sh -c "$1"
    elif command -v sudo >/dev/null 2>&1; then
        sudo sh -c "$1"
    elif command -v doas >/dev/null 2>&1; then
        doas sh -c "$1"
    else
        printf '%s\n' "Error: root privileges (sudo or doas) are required." >&2
        exit 1
    fi
}

fetch_cmd() {
    if command -v curl >/dev/null 2>&1; then
        printf 'curl -fsSL "%s"' "$1"
    elif command -v wget >/dev/null 2>&1; then
        printf 'wget -qO- "%s"' "$1"
    else
        printf '%s\n' "Error: curl or wget is required." >&2
        exit 1
    fi
}

OS_ID=""
OS_LIKE=""
VERSION_ID=""
if [ -r /etc/os-release ]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    OS_ID="${ID:-}"
    OS_LIKE="${ID_LIKE:-}"
    VERSION_ID="${VERSION_ID:-}"
fi

# Allow override for testing or custom detection
OS_ID="${UAPP_TEST_OS_ID:-$OS_ID}"
VERSION_ID="${UAPP_TEST_VERSION_ID:-$VERSION_ID}"

has_pm() {
    if [ -n "${UAPP_TEST_PM:-}" ]; then
        [ "$UAPP_TEST_PM" = "$1" ]
        return $?
    fi
    command -v "$1" >/dev/null 2>&1
}

if [ -n "${TERMUX_VERSION:-}" ]; then
    echo "Installing uapp via Termux APT repository..."
    FETCH=$(fetch_cmd "$PAGES_BASE/gpg.key")
    CMD="
        mkdir -p \"\$PREFIX/etc/apt/trusted.gpg.d\" \"\$PREFIX/etc/apt/sources.list.d\"
        $FETCH | gpg --dearmor --yes -o \"\$PREFIX/etc/apt/trusted.gpg.d/uapp.gpg\"
        printf '%s\n' 'deb [arch=aarch64] $PAGES_BASE/termux termux main' > \"\$PREFIX/etc/apt/sources.list.d/uapp.list\"
        pkg update
        pkg install -y universal-app-installer
    "
    if [ "$DRY_RUN" -eq 1 ]; then
        printf '[dry-run] %s\n' "$CMD"
    else
        sh -c "$CMD"
    fi
elif has_pm apt-get && { [ "$OS_ID" = "debian" ] || [ "$OS_ID" = "ubuntu" ] || [ "$OS_ID" = "linuxmint" ] || [ "$OS_ID" = "pop" ] || printf '%s' "$OS_LIKE" | grep -Eq '(debian|ubuntu)'; }; then
    echo "Installing uapp via signed APT repository..."
    FETCH=$(fetch_cmd "$PAGES_BASE/gpg.key")
    run_root "
        mkdir -p /usr/share/keyrings /etc/apt/sources.list.d
        $FETCH | gpg --dearmor --yes -o /usr/share/keyrings/uapp.gpg
        printf '%s\n' 'deb [arch=amd64 signed-by=/usr/share/keyrings/uapp.gpg] $PAGES_BASE stable main' > /etc/apt/sources.list.d/uapp.list
        apt-get update
        apt-get install -y universal-app-installer
    "
elif has_pm dnf && [ "$OS_ID" = "fedora" ]; then
    FEDORA_VER="${VERSION_ID:-43}"
    echo "Installing uapp via OBS Fedora_${FEDORA_VER} DNF repository..."
    FETCH=$(fetch_cmd "$OBS_BASE/Fedora_${FEDORA_VER}/home:cyberhavik.repo")
    run_root "
        $FETCH > /etc/yum.repos.d/home:cyberhavik.repo
        dnf install -y universal-app-installer
    "
elif has_pm zypper && { [ "$OS_ID" = "opensuse-tumbleweed" ] || [ "$OS_ID" = "opensuse-leap" ] || printf '%s' "$OS_LIKE" | grep -q 'suse'; }; then
    if [ "$OS_ID" = "opensuse-leap" ] && [ -n "$VERSION_ID" ]; then
        SUSE_REPO="$VERSION_ID"
    else
        SUSE_REPO="openSUSE_Tumbleweed"
    fi
    echo "Installing uapp via OBS $SUSE_REPO Zypper repository..."
    run_root "
        zypper --non-interactive --gpg-auto-import-keys addrepo -f '$OBS_BASE/$SUSE_REPO/home:cyberhavik.repo' || true
        zypper --non-interactive --gpg-auto-import-keys refresh
        zypper --non-interactive install universal-app-installer
    "
elif has_pm pacman && { [ "$OS_ID" = "arch" ] || [ "$OS_ID" = "cachyos" ] || [ "$OS_ID" = "manjaro" ] || [ "$OS_ID" = "endeavouros" ] || printf '%s' "$OS_LIKE" | grep -q 'arch'; }; then
    echo "Installing uapp via signed Pacman repository..."
    FETCH=$(fetch_cmd "$PAGES_BASE/gpg.key")
    run_root "
        $FETCH | pacman-key --add -
        pacman-key --lsign-key $GPG_FPR
        if ! grep -q '^\[uapp\]' /etc/pacman.conf; then
            printf '\n[uapp]\nServer = %s/arch/\$arch\n' '$PAGES_BASE' >> /etc/pacman.conf
        fi
        pacman -Sy --noconfirm universal-app-installer
    "
elif has_pm apk && [ "$OS_ID" = "alpine" ]; then
    echo "Installing uapp via signed Alpine APK repository..."
    FETCH=$(fetch_cmd "$PAGES_BASE/alpine/uapp@idevsec.com.rsa.pub")
    REPO_LINE="$PAGES_BASE/alpine/edge/main"
    run_root "
        mkdir -p /etc/apk/keys
        $FETCH > /etc/apk/keys/uapp@idevsec.com.rsa.pub
        if ! grep -qF '$REPO_LINE' /etc/apk/repositories; then
            printf '%s\n' '$REPO_LINE' >> /etc/apk/repositories
        fi
        apk update
        apk add universal-app-installer
    "
elif has_pm nix; then
    echo "Installing uapp via Nix Flake..."
    if [ "$DRY_RUN" -eq 1 ]; then
        printf '[dry-run] nix profile install github:cyberhavik/universal-linux-app-installer\n'
    else
        nix profile install github:cyberhavik/universal-linux-app-installer
    fi
elif has_pm brew; then
    echo "Installing uapp via Homebrew Tap..."
    if [ "$DRY_RUN" -eq 1 ]; then
        printf '[dry-run] brew install cyberhavik/tap/universal-app-installer\n'
    else
        brew install cyberhavik/tap/universal-app-installer
    fi
elif has_pm flatpak; then
    echo "Installing uapp via Flatpak repository..."
    if [ "$DRY_RUN" -eq 1 ]; then
        printf '[dry-run] flatpak remote-add --if-not-exists --user uapp %s/flatpak/uapp.flatpakrepo && flatpak install --user -y uapp com.astro.UniversalAppInstaller\n' "$PAGES_BASE"
    else
        flatpak remote-add --if-not-exists --user uapp "$PAGES_BASE/flatpak/uapp.flatpakrepo"
        flatpak install --user -y uapp com.astro.UniversalAppInstaller
    fi
else
    printf '%s\n' \
        "Unsupported or unrecognized Linux distribution (ID=${OS_ID:-unknown})." \
        "Install from source (make && make install-user) or download a release at:" \
        "https://github.com/cyberhavik/universal-linux-app-installer/releases" >&2
    exit 1
fi

echo "Done! Launch with: uapp"
