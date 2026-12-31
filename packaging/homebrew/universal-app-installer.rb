class UniversalAppInstaller < Formula
  desc "Graphical and native Linux package installer (uapp)"
  homepage "https://github.com/cyberhavik/universal-linux-app-installer"
  url "https://github.com/cyberhavik/universal-linux-app-installer/archive/refs/tags/v1.2.0.tar.gz"
  sha256 "aa0a7b492b10b5d6f83201d658b874b3ce6a4b06515eaca2dc7635a5e440726b"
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
