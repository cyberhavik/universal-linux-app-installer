Name:           universal-app-installer
Version:        %{?uapp_version}%{!?uapp_version:1.2.0}
Release:        1
Summary:        Universal Linux Drag & Drop App Installer & Uninstaller (.deb, .rpm, .AppImage, .pkg.tar.zst, .flatpak)
License:        MIT
URL:            https://github.com/cyberhavik/universal-linux-app-installer
BuildArch:      x86_64
%global debug_package %{nil}
Provides:       uapp
Requires:       bsdtar
Suggests:       flatpak, squashfs-tools

%description
Universal Linux App Installer is a GTK desktop utility for reviewing and
installing compatible Linux applications for your account. It can also
delegate native packages to the host package manager using sudo or doas.

%install
mkdir -p %{buildroot}/usr/bin
mkdir -p %{buildroot}/usr/share/applications
mkdir -p %{buildroot}/usr/share/icons/hicolor/scalable/apps
mkdir -p %{buildroot}/usr/share/licenses/%{name}

install -m 0755 %{_sourcedir}/uapp %{buildroot}/usr/bin/uapp
install -m 0755 %{_sourcedir}/uapp-system %{buildroot}/usr/bin/uapp-system
ln -sf uapp %{buildroot}/usr/bin/universal-app-installer
install -m 0644 %{_sourcedir}/LICENSE %{buildroot}/usr/share/licenses/%{name}/LICENSE
install -m 0644 %{_sourcedir}/com.astro.UniversalAppInstaller.desktop %{buildroot}/usr/share/applications/com.astro.UniversalAppInstaller.desktop
install -m 0644 %{_sourcedir}/com.astro.UniversalAppInstaller.svg %{buildroot}/usr/share/icons/hicolor/scalable/apps/com.astro.UniversalAppInstaller.svg

%files
/usr/bin/uapp
/usr/bin/uapp-system
/usr/bin/universal-app-installer
/usr/share/applications/com.astro.UniversalAppInstaller.desktop
/usr/share/icons/hicolor/scalable/apps/com.astro.UniversalAppInstaller.svg
%license /usr/share/licenses/%{name}/LICENSE

%post
update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
gtk-update-icon-cache -f -t /usr/share/icons/hicolor >/dev/null 2>&1 || true

%postun
update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
gtk-update-icon-cache -f -t /usr/share/icons/hicolor >/dev/null 2>&1 || true

%changelog
* Thu Dec 31 2026 Saurav Kumar <0501saurav@gmail.com> - 1.2.0-1
- Extract Type 2 AppImage desktop entries and icons, honor .desktop Icon= entries, and display exported Flatpak icons.

* Wed Dec 23 2026 Universal Linux App Installer contributors <172996345+cyberhavik@users.noreply.github.com> - 1.1.0-1
- Add native system installs, safer user installs, rollback, and wider Linux support.

* Tue Nov 24 2026 Saurav Kumar <0501saurav@gmail.com> - 1.0.0-1
- Initial release of Universal Linux App Installer (uapp) in Native C (GTK4/Libadwaita)
