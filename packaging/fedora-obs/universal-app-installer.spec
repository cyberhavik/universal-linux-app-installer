Name:           universal-app-installer
Version:        1.2.1
Release:        1%{?dist}
Summary:        Graphical and native Linux package installer
License:        MIT
URL:            https://github.com/cyberhavik/universal-linux-app-installer
Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  make
BuildRequires:  pkgconfig(gtk4) >= 4.8
BuildRequires:  pkgconfig(libadwaita-1) >= 1.2
BuildRequires:  desktop-file-utils
BuildRequires:  appstream
Provides:       uapp = %{version}-%{release}

%if 0%{?suse_version}
Requires:       bsdtar
Recommends:     flatpak
Recommends:     squashfs
%else
Requires:       bsdtar
Suggests:       flatpak
Suggests:       squashfs-tools
%endif

%description
Universal Linux App Installer (uapp) is a native GTK4/Libadwaita desktop utility
for reviewing and installing compatible Linux application packages for your
account, or delegating native packages to the host package manager.

%prep
%autosetup -n universal-linux-app-installer-%{version}

%build
%make_build PREFIX=%{_prefix}

%install
%make_install PREFIX=%{_prefix}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/com.astro.UniversalAppInstaller.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/com.astro.UniversalAppInstaller.metainfo.xml

%files
%license LICENSE
%doc README.md
%{_bindir}/uapp
%{_bindir}/uapp-system
%{_bindir}/universal-app-installer
%{_datadir}/applications/com.astro.UniversalAppInstaller.desktop
%{_datadir}/icons/hicolor/scalable/apps/com.astro.UniversalAppInstaller.svg
%{_datadir}/metainfo/com.astro.UniversalAppInstaller.metainfo.xml

%changelog
* Thu Dec 31 2026 Saurav Kumar <saurav@idevsec.com> - 1.2.1-1
- Include AppStream metainfo, Termux support, and Provides: uapp.

* Thu Dec 31 2026 Saurav Kumar <saurav@idevsec.com> - 1.2.0-1
- Source-build spec for Fedora Copr, official Fedora, and openSUSE Build Service (OBS).
