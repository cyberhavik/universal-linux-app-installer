{
  description = "Universal Linux App Installer (uapp) - Native GTK4/Libadwaita package installer";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAllSystems (pkgs: rec {
        universal-app-installer = pkgs.stdenv.mkDerivation {
          pname = "universal-app-installer";
          version = pkgs.lib.removeSuffix "\n" (builtins.readFile ./VERSION);
          src = ./.;

          nativeBuildInputs = with pkgs; [
            pkg-config
            wrapGAppsHook4
          ];

          buildInputs = with pkgs; [
            gtk4
            libadwaita
            libarchive
          ];

          makeFlags = [ "PREFIX=$(out)" ];

          meta = with pkgs.lib; {
            description = "Graphical and native Linux package installer (uapp)";
            homepage = "https://github.com/cyberhavik/universal-linux-app-installer";
            license = licenses.mit;
            platforms = platforms.linux;
            mainProgram = "uapp";
          };
        };

        default = universal-app-installer;
      });
    };
}
