class UniversalAppInstaller < Formula
  desc "Graphical and native Linux package installer (uapp)"
  homepage "https://github.com/cyberhavik/universal-linux-app-installer"
  url "https://github.com/cyberhavik/universal-linux-app-installer/archive/refs/tags/v1.2.1.tar.gz"
  sha256 "1a55307cb8c1686284128c1499723a733ca818e9f8f75ea6dc1d89218c3ce366"
  license "MIT"

  depends_on "pkgconf" => :build
  depends_on "gtk4"
  depends_on "libadwaita"
  depends_on "libarchive"

  def install
    system "make", "PREFIX=#{prefix}"
    system "make", "PREFIX=#{prefix}", "install"
  end

  test do
    assert_match "uapp #{version}", shell_output("#{bin}/uapp --version")
  end
end
