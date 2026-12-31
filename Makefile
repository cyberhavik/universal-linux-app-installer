# ==============================================================================
# Makefile — Universal Linux App Installer (uapp)
# Native C (GTK4 + Libadwaita) Universal Drag & Drop Package Installer
# ==============================================================================

CC       ?= gcc
CFLAGS   ?= -O2 -Wall -Wextra
PKG_CFG  ?= pkg-config

# Optional SDK root for local builds. Ordinary builds use system pkg-config.
SYSROOT ?=
ifneq ($(strip $(SYSROOT)),)
    PKG_CONFIG_ENV := PKG_CONFIG_PATH="$(SYSROOT)/usr/lib64/pkgconfig:$(SYSROOT)/usr/lib/pkgconfig:$(SYSROOT)/usr/share/pkgconfig"
endif
GTK_PACKAGES := 'libadwaita-1 >= 1.2' 'gtk4 >= 4.8'
GTK_FLAGS = $(shell $(PKG_CONFIG_ENV) $(PKG_CFG) --cflags --libs $(GTK_PACKAGES))
VERSION := $(shell cat VERSION)
CPPFLAGS += -DUAPP_VERSION='"$(VERSION)"'
CPPFLAGS += -DGDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_8 -DADW_VERSION_MIN_REQUIRED=ADW_VERSION_1_2

PREFIX      ?= /usr
BINDIR      ?= $(PREFIX)/bin
DATADIR     ?= $(PREFIX)/share
APPDIR      ?= $(DATADIR)/applications
ICONDIR     ?= $(DATADIR)/icons/hicolor/scalable/apps
METAINFODIR ?= $(DATADIR)/metainfo

USER_BINDIR  := $(HOME)/.local/bin
USER_APPDIR  := $(HOME)/.local/share/applications
USER_ICONDIR := $(HOME)/.local/share/icons/hicolor/scalable/apps

TARGET := uapp
SYSTEM_SCRIPT := scripts/uapp-system
SYSTEM_HEADER := build/uapp-system.inc

.PHONY: all clean install install-user uninstall-user test

all: $(TARGET)

$(SYSTEM_HEADER): $(SYSTEM_SCRIPT) Makefile
	mkdir -p build
	{ printf '%s\n' 'static const char uapp_system_script[] = {'; \
	  LC_ALL=C od -An -v -tu1 $(SYSTEM_SCRIPT) | awk '{ for (i=1; i<=NF; i++) printf "%s,", $$i; print ""; }'; \
	  printf '%s\n' '0};'; } > $@.tmp
	mv $@.tmp $@

$(TARGET): src/main.c Makefile VERSION $(SYSTEM_HEADER)
	$(PKG_CONFIG_ENV) $(PKG_CFG) --print-errors --exists $(GTK_PACKAGES)
	$(CC) -Ibuild $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/main.c -o $(TARGET) $(GTK_FLAGS)

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	ln -sf $(TARGET) $(DESTDIR)$(BINDIR)/universal-app-installer
	install -Dm755 $(SYSTEM_SCRIPT) $(DESTDIR)$(BINDIR)/uapp-system
	install -Dm644 packaging/com.astro.UniversalAppInstaller.desktop $(DESTDIR)$(APPDIR)/com.astro.UniversalAppInstaller.desktop
	install -Dm644 assets/com.astro.UniversalAppInstaller.svg $(DESTDIR)$(ICONDIR)/com.astro.UniversalAppInstaller.svg
	install -Dm644 packaging/com.astro.UniversalAppInstaller.metainfo.xml $(DESTDIR)$(METAINFODIR)/com.astro.UniversalAppInstaller.metainfo.xml

install-user: $(TARGET)
	install -Dm755 $(TARGET) $(USER_BINDIR)/$(TARGET)
	ln -sf $(USER_BINDIR)/$(TARGET) $(USER_BINDIR)/universal-app-installer
	install -Dm755 $(SYSTEM_SCRIPT) $(USER_BINDIR)/uapp-system
	install -Dm755 packaging/com.astro.UniversalAppInstaller.desktop $(USER_APPDIR)/com.astro.UniversalAppInstaller.desktop
	install -Dm644 assets/com.astro.UniversalAppInstaller.svg $(USER_ICONDIR)/com.astro.UniversalAppInstaller.svg
	-update-desktop-database $(USER_APPDIR) >/dev/null 2>&1 || true

uninstall-user:
	rm -f $(USER_BINDIR)/$(TARGET) $(USER_BINDIR)/universal-app-installer $(USER_BINDIR)/uapp-system
	rm -f $(USER_APPDIR)/com.astro.UniversalAppInstaller.desktop
	rm -f $(USER_ICONDIR)/com.astro.UniversalAppInstaller.svg
	-update-desktop-database $(USER_APPDIR) >/dev/null 2>&1 || true

test: $(TARGET)
	bash tests/smoke.sh "$(abspath $(TARGET))"

clean:
	rm -f $(TARGET) $(SYSTEM_HEADER)
