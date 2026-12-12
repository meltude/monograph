{ lib, pkgs }:

{
  package = lib.mkOption {
    type = lib.types.package;
    default = pkgs.monograph;
    description = "Monograph package used by the configuration and session.";
  };

  extraConfig = lib.mkOption {
    type = lib.types.lines;
    default = "";
    description = "Additional Lua configuration appended after the generated Monograph configuration.";
  };

  terminal = lib.mkOption {
    type = lib.types.str;
    default = "foot";
    description = "Terminal command used by the default Super+T binding.";
  };

  launcher = lib.mkOption {
    type = lib.types.listOf lib.types.str;
    default = [ "wofi" "--show" "drun" ];
    description = "Launcher command used by the default Super+Space binding.";
  };

  defaultBindings = lib.mkOption {
    type = lib.types.bool;
    default = true;
    description = "Generate the standard Monograph key and mouse bindings.";
  };

  resizeMode = lib.mkOption {
    type = lib.types.submodule {
      options = {
        enable = lib.mkOption {
          type = lib.types.bool;
          default = true;
          description = "Generate the logo+r modal resize mode.";
        };
        amount = lib.mkOption {
          type = lib.types.ints.positive;
          default = 10;
          description = "Resize step.";
        };
        unit = lib.mkOption {
          type = lib.types.enum [ "px" "ppt" ];
          default = "px";
          description = "Resize step unit.";
        };
      };
    };
    default = { };
  };

  autostart = lib.mkOption {
    type = lib.types.listOf lib.types.str;
    default = [ ];
    example = [ "waybar" "swaybg -i /path/to/wallpaper" ];
    description = "Commands launched through monograph-autostart after the Wayland socket starts.";
  };

  sloppyFocus = lib.mkOption {
    type = lib.types.bool;
    default = true;
    description = "Focus a window when the pointer enters it.";
  };

  bypassSurfaceVisibility = lib.mkOption {
    type = lib.types.bool;
    default = false;
  };

  logLevel = lib.mkOption {
    type = lib.types.enum [ "silent" "error" "info" "debug" ];
    default = "error";
  };

  statusFormat = lib.mkOption {
    type = lib.types.enum [ "auto" "dwl" "human" ];
    default = "auto";
    description = ''
      Status output format. "auto" uses human-readable lines on a terminal
      or redirected log file, and the dwl line protocol when stdout is a pipe.
    '';
  };

  gaps = lib.mkOption {
    type = lib.types.ints.unsigned;
    default = 10;
  };

  smartGaps = lib.mkOption {
    type = lib.types.bool;
    default = false;
  };

  innerBorderPx = lib.mkOption {
    type = lib.types.ints.unsigned;
    default = 2;
  };

  outerBorderPx = lib.mkOption {
    type = lib.types.ints.unsigned;
    default = 2;
  };

  titlebar = lib.mkOption {
    type = lib.types.bool;
    default = false;
    description = "Draw server-side titlebars for tiled and floating windows.";
  };

  titlebarHeight = lib.mkOption {
    type = lib.types.ints.unsigned;
    default = 24;
    description = "Titlebar and tab-bar height in pixels.";
  };

  font = lib.mkOption {
    type = lib.types.str;
    default = "monospace 10";
    description = "Pango font description used for titlebars and tab labels.";
  };

  colors = lib.mkOption {
    type = lib.types.submodule {
      options = {
        root = lib.mkOption { type = lib.types.str; default = "#222222ff"; };
        innerBorder = lib.mkOption { type = lib.types.str; default = "#555555ff"; };
        outerBorder = lib.mkOption { type = lib.types.str; default = "#111111ff"; };
        innerFocus = lib.mkOption { type = lib.types.str; default = "#eeeeeeff"; };
        outerFocus = lib.mkOption { type = lib.types.str; default = "#555555ff"; };
        innerUrgent = lib.mkOption { type = lib.types.str; default = "#ff5555ff"; };
        outerUrgent = lib.mkOption { type = lib.types.str; default = "#991111ff"; };
        fullscreenBackground = lib.mkOption { type = lib.types.str; default = "#000000ff"; };
        titlebarBackground = lib.mkOption { type = lib.types.str; default = "#1e1e2eff"; };
        titlebarForeground = lib.mkOption { type = lib.types.str; default = "#d8d8d8ff"; };
        titlebarFocusBackground = lib.mkOption { type = lib.types.str; default = "#3b4a63ff"; };
        titlebarFocusForeground = lib.mkOption { type = lib.types.str; default = "#ffffffff"; };
      };
    };
    default = { };
  };

  animations = lib.mkOption {
    type = lib.types.submodule {
      options = {
        enabled = lib.mkOption { type = lib.types.bool; default = true; };
        speed = lib.mkOption { type = lib.types.float; default = 1.0; };
      };
    };
    default = { };
  };

  input = lib.mkOption {
    type = lib.types.submodule {
      options = {
        repeatRate = lib.mkOption { type = lib.types.ints.positive; default = 40; };
        repeatDelay = lib.mkOption { type = lib.types.ints.unsigned; default = 250; };
        tapToClick = lib.mkOption { type = lib.types.bool; default = true; };
        tapAndDrag = lib.mkOption { type = lib.types.bool; default = true; };
        dragLock = lib.mkOption { type = lib.types.bool; default = false; };
        naturalScrolling = lib.mkOption { type = lib.types.bool; default = false; };
        disableWhileTyping = lib.mkOption { type = lib.types.bool; default = true; };
        leftHanded = lib.mkOption { type = lib.types.bool; default = false; };
        middleButtonEmulation = lib.mkOption { type = lib.types.bool; default = false; };
        scrollMethod = lib.mkOption { type = lib.types.enum [ "2fg" "edge" "button" ]; default = "2fg"; };
        clickMethod = lib.mkOption { type = lib.types.enum [ "button_areas" "clickfinger" ]; default = "button_areas"; };
        accelProfile = lib.mkOption { type = lib.types.enum [ "adaptive" "flat" ]; default = "adaptive"; };
        accelSpeed = lib.mkOption { type = lib.types.float; default = 0.0; };
        xkbRules = lib.mkOption { type = lib.types.str; default = ""; };
        xkbModel = lib.mkOption { type = lib.types.str; default = ""; };
        xkbLayout = lib.mkOption { type = lib.types.str; default = "us"; };
        xkbVariant = lib.mkOption { type = lib.types.str; default = ""; };
        xkbOptions = lib.mkOption { type = lib.types.str; default = ""; };
      };
    };
    default = { };
  };

  monitors = lib.mkOption {
    type = lib.types.listOf (lib.types.submodule {
      options = {
        name = lib.mkOption { type = lib.types.nullOr lib.types.str; default = null; };
        mfact = lib.mkOption { type = lib.types.float; default = 0.55; };
        nmaster = lib.mkOption { type = lib.types.int; default = 1; };
        scale = lib.mkOption { type = lib.types.float; default = 1.0; };
        transform = lib.mkOption { type = lib.types.ints.unsigned; default = 0; };
        x = lib.mkOption { type = lib.types.int; default = -1; };
        y = lib.mkOption { type = lib.types.int; default = -1; };
      };
    });
    default = [ { } ];
  };

  rules = lib.mkOption {
    type = lib.types.listOf (lib.types.submodule {
      options = {
        appId = lib.mkOption { type = lib.types.nullOr lib.types.str; default = null; };
        title = lib.mkOption { type = lib.types.nullOr lib.types.str; default = null; };
        tags = lib.mkOption { type = lib.types.listOf lib.types.ints.positive; default = [ ]; };
        floating = lib.mkOption { type = lib.types.bool; default = false; };
        monitor = lib.mkOption { type = lib.types.int; default = -1; };
      };
    });
    default = [ ];
  };
}
