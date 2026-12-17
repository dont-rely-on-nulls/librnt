{
  description = "librnt library";

  inputs.nixpkgs.url = "https://channels.nixos.org/nixpkgs-unstable/nixexprs.tar.zst";

  outputs = { self, nixpkgs }:
    let
      forAllSystems = f: nixpkgs.lib.genAttrs [ "aarch64-darwin" "aarch64-linux" "x86_64-linux" ]
        (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAllSystems (pkgs: {
        default = pkgs.clangStdenv.mkDerivation {
          pname = "librnt";
          version = "0.0.1";
          src = self;
          makeFlags = [ "PREFIX=$(out)" ];
          meta = {
            description = "librnt library";
            license = pkgs.lib.licenses.lgpl3Plus;
            mainProgram = "main";
          };
        };
      });

      devShells = forAllSystems (pkgs: {
        default = (pkgs.mkShell.override { stdenv = pkgs.clangStdenv; }) {
          packages = [ pkgs.clang-tools ];
        };
      });
    };
}
