PORTNAME=	universal-app-installer
DISTVERSIONPREFIX=	v
DISTVERSION=	1.2.1
CATEGORIES=	sysutils

MAINTAINER=	saurav@idevsec.com
COMMENT=	Graphical and native Linux package installer (uapp)
WWW=		https://github.com/cyberhavik/universal-linux-app-installer

LICENSE=	MIT
LICENSE_FILE=	${WRKSRC}/LICENSE

USES=		desktop-file-utils gmake gnome pkgconfig
USE_GITHUB=	yes
GH_ACCOUNT=	cyberhavik
GH_PROJECT=	universal-linux-app-installer
USE_GNOME=	gtk40 libadwaita

MAKE_ARGS=	PREFIX=${PREFIX}

.include <bsd.port.mk>
