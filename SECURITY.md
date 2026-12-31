# Security Policy

## Supported Versions

| Version | Supported |
| ------- | --------- |
| 1.2.x   | Yes       |
| < 1.2.0 | No        |

## Reporting a Vulnerability

Please **do not** report security vulnerabilities through public GitHub issues.

Instead, report them privately using one of the following channels:

- **GitHub Security Advisories (preferred):** https://github.com/cyberhavik/universal-linux-app-installer/security/advisories/new
- **Email:** `saurav@idevsec.com`

Include as much detail as possible:
- Affected version (`uapp --version`) and Linux distribution
- Steps to reproduce or a minimal proof-of-concept package/command
- Potential impact (e.g., command injection, path traversal, privilege escalation)

## Security Scope

High-priority areas for `universal-app-installer` (`uapp` and `uapp-system`):
- Argument or command injection when delegating to `sudo`, `doas`, or host package managers (`apt`, `dnf`, `pacman`, `zypper`, `apk`, `flatpak`).
- Archive extraction safety (path traversal, symlink escape, or overwrite outside `~/.local/opt/uapps` during user-local installs).
- Untrusted metadata parsing (`.desktop` entries, SquashFS/AppImage extraction, icon paths).

Note: Installing and running third-party desktop applications grants those applications your user account's permissions (or root permissions during system-wide package installs). Only install packages from publishers you trust.

## Package Signing Verification

Official APT repository metadata published via GitHub Pages is signed with the following GPG key:

- **UID:** `Saurav Kumar <saurav@idevsec.com>`
- **Fingerprint:** `F6A667BA9DB94E5EB8A9374726956FCFB127EA0D`
