{
  description = "Development environment for Verilator virtual RISC-V board";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f (import nixpkgs { inherit system; }));
    in
    {
      devShells = forAllSystems (pkgs: {
        default = pkgs.mkShell {
          packages = with pkgs; [
            verilator
            gcc
            gnumake
            pkg-config
            SDL2
            SDL2_ttf
          ];
          shellHook = ''
            export VBOARD_RESOURCE_DIR="$PWD/framework/resources"
            echo "simpleBoard devShell"
            echo "  make"
            echo "  make run"
            echo "  ./build/Vboard --gui --coe user/examples/demo.coe"
          '';
        };
      });
    };
}
