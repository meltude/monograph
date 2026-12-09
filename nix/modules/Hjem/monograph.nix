{
  config,
  lib,
  pkgs,
  ...
}:

let
  cfg = config.programs.monograph;
  sharedOptions = import ../../lib/options.nix { inherit lib pkgs; };
  mkConfig = import ../../lib/config.nix { inherit lib pkgs; };
in
{
  options.programs.monograph = sharedOptions // {
    enable = lib.mkEnableOption "Monograph - dwindle tiling Wayland compositor configuration";
  };

  config = lib.mkIf cfg.enable {
    packages = [ cfg.package ];

    xdg.config.files."monograph/config.lua".text = mkConfig cfg;
  };
}
