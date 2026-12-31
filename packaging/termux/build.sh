TERMUX_PKG_HOMEPAGE=https://github.com/cyberhavik/universal-linux-app-installer
TERMUX_PKG_DESCRIPTION="Graphical and native Linux package installer (GTK4 + Libadwaita, requires Termux-X11)"
TERMUX_PKG_LICENSE="MIT"
TERMUX_PKG_MAINTAINER="Saurav Kumar <saurav@idevsec.com>"
TERMUX_PKG_VERSION="1.2.0"
TERMUX_PKG_SRCURL="https://github.com/cyberhavik/universal-linux-app-installer/archive/refs/tags/v${TERMUX_PKG_VERSION}.tar.gz"
TERMUX_PKG_SHA256=aa0a7b492b10b5d6f83201d658b874b3ce6a4b06515eaca2dc7635a5e440726b
TERMUX_PKG_DEPENDS="gtk4, libadwaita, libarchive"
TERMUX_PKG_BUILD_IN_SRC=true

termux_step_make() {
	make CC="$CC" CFLAGS="$CFLAGS" LDFLAGS="$LDFLAGS" PREFIX="$TERMUX_PREFIX"
}

termux_step_make_install() {
	make PREFIX="$TERMUX_PREFIX" install
}
