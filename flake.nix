{
  description = "Monograph: dwindle tiling Wayland compositor";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    let
      monographOverlay = final: prev: {
        monograph = final.callPackage ./nix/packages/monograph.nix {
          src = self;
        };
        monoctl = final.runCommand "monoctl" { } ''
          mkdir -p $out/bin
          ln -s ${final.monograph}/bin/monoctl $out/bin/monoctl
        '';
      };

      monographModule = { ... }: {
        nixpkgs.overlays = [ monographOverlay ];
        imports = [ ./nix/modules/monograph.nix ];
      };
    in
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = import nixpkgs {
          inherit system;
          overlays = [ monographOverlay ];
        };
      in {
        packages = {
          default = pkgs.monograph;
          monograph = pkgs.monograph;
          monoctl = pkgs.monoctl;
        };

        devShells.default = pkgs.mkShell {
          nativeBuildInputs = with pkgs; [ pkg-config wayland-scanner wayland-protocols gdb ];
          buildInputs = with pkgs; [
            wayland
            wlroots_0_20
            scenefx
            libglvnd
            mesa
            pixman
            libxkbcommon
            libinput
            lua5_4
            libxcb
            libxcb-wm
          ];
        };

        apps.default = flake-utils.lib.mkApp {
          drv = pkgs.monograph;
        };
      }) // {
        overlays.default = monographOverlay;
        overlays.monograph = monographOverlay;
        nixosModules.default = monographModule;
        nixosModules.monograph = monographModule;
      };
}
