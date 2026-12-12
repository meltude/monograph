# Configuration

monograph uses Lua 5.4. Default path:

```text
~/.config/monograph/config.lua
```

Use `monograph -c path/to/config.lua` for another file. Start from
[`config.lua`](../config.lua). If no user configuration is
readable, monograph falls back to `/etc/monograph/config.lua`.

## Configuration Style

Use Lua as Lua: variables, functions, loops, modules, conditionals. `monograph.config`
sets base options; builders append ordered rules, monitor rules, buttons, and
startup commands. Existing global-table configuration remains supported.

```lua
local terminal = os.getenv("TERMINAL") or "foot"
local tag = function(n) return 1 << (n - 1) end

monograph.config {
	sloppy_focus = true,
	bypass_surface_visibility = false,
	log_level = "error",
	appearance = {
		gaps = 10,
		inner_border_px = 2,
		outer_border_px = 2,
		titlebar = false,
		titlebar_height = 24,
		font = "monospace 10",
		root_color = 0x222222ff,
	},
	input = {
		repeat_rate = 40,
		repeat_delay = 250,
		tap_to_click = true,
		scroll_method = "2fg",
		click_method = "button_areas",
		accel_profile = "adaptive",
	},
}

monograph.monitor { name = "eDP-1", scale = 2, x = 0, y = 0 }
monograph.monitor { name = nil, scale = 1, x = -1, y = -1 }
monograph.rule { app_id = "org.gimp.GIMP", floating = true, monitor = -1 }
monograph.autostart("waybar")
monograph.bind("logo+1", monograph.view(tag(1)))
monograph.bind("logo+return", monograph.spawn(terminal))
```

`monograph.config` accepts `sloppy_focus`, `bypass_surface_visibility`, `log_level`,
`appearance`, `animations`, `input`, `rules`, `monitors`, `keybinds`, `buttons`, and
`autostart`. Omitted fields keep their existing Lua global value/default.

## Base Options

- `sloppy_focus`: focus window on pointer entry.
- `bypass_surface_visibility`: count hidden-surface idle inhibitors.
- `log_level`: `"silent"`, `"error"`, `"info"`, `"debug"`.
- `status_format`: `"auto"` (human lines on a terminal or redirected log file,
  dwl lines in a pipe), `"human"` for compact readable monitor lines, or
  `"dwl"` for the legacy field-per-line protocol.
- Colors: `0xRRGGBBAA`, or a `"#RRGGBB"` / `"#RRGGBBAA"` string.
- `appearance.titlebar = true`: draw server-side titlebars for managed tiled and
  floating windows (default `false`). The tabbed layout and nested tab groups
  always draw a tab bar.
- `appearance.titlebar_height`: titlebar and tab-bar height in pixels (default
  `24`).
- `appearance.font`: Pango font description for titlebars and tabs (default
  `"monospace 10"`).
- `appearance.titlebar_bg`, `titlebar_fg`, `titlebar_focus_bg`,
  `titlebar_focus_fg`: titlebar/tab colors.
- `appearance.smart_gaps = true`: removes gaps with one tiled window.
- Input strings: `scroll_method` is `"2fg"`, `"edge"`, `"button"`; `click_method`
  is `"button_areas"` or `"clickfinger"`; `accel_profile` is `"adaptive"` or `"flat"`.
- Keyboard layout fields: `xkb_layout`, `xkb_variant`, `xkb_options`, `xkb_model`,
  and `xkb_rules`. For example, use `xkb_layout = "us,ru"` and
  `xkb_options = "grp:alt_shift_toggle"`. Layout and variant lists are comma-separated.
  An invalid layout falls back to the system default keymap.

Input values apply when a device appears and again on every config reload.

## Workspaces and Drag/Drop

Tags are still addressed as bitmasks (`1 << (n - 1)`), but workspaces are exposed
dynamically to `ext-workspace` clients: a workspace appears while it is selected or
contains clients, and disappears when it is empty and no longer selected.

Moving a tiled client with the move binding starts a tile drag. The dragged
window keeps its tiled size and follows the cursor. Dropping over another
tile swaps or inserts at the selected edge; dropping over another monitor
moves the client there and tiles it. Resizing a tiled client adjusts the
dwindle split instead of floating it.

## Animations

```lua
animations = {
	enabled = true, -- false snaps everything into place
	speed = 1.0,    -- 2 = twice as fast, 0.5 = half speed
}
```

Timing uses cubic bezier curves from the end-4 Hyprland setup. Opening and closing
use the same duration and easing:

| Animation | Duration | Curve |
|---|---|---|
| Window open: pop in from 80% and fade in | 300 ms | emphasized decel (0.05, 0.7, 0.1, 1) |
| Window close: shrink to 80% and fade out | 300 ms | emphasized decel |
| Window move/resize: layout changes, fullscreen, drops, pointer resizing | 300 ms | emphasized decel |
| Workspace switch: slide sideways | 700 ms | menu decel (0.1, 1, 0, 1) |
| Window sent to another workspace: slide toward destination | 700 ms | menu decel |
Interactive moves follow the pointer directly; resizes ease toward it, with
content stretched to fit the moving frame. Workspace slides stay within their
monitor. Both settings reload live.

## Ordered Builders

```lua
monograph.monitor { name = "HDMI-A-1", scale = 1, x = -1, y = -1 }
monograph.rule { app_id = "firefox", tags = 1 << 1, floating = false, monitor = 0 }
monograph.button { mods = { "logo" }, button = "left", action = "moveresize", args = { "move" } }
monograph.autostart("mako")
```

- Monitor rules: first matching output-name substring wins; `name=nil` matches all.
  `x=-1,y=-1` enables automatic placement.
- Window rules: all matching `app_id`/`title` substring rules apply; tag masks combine.
  `1 << 0` is tag 1. `monitor` is zero-based; `-1` keeps selected monitor.
- Button modifiers: `shift`, `ctrl`, `alt`, `logo`, `mod2`, `mod3`, `mod5`.
  Button values: `left`, `middle`, `right`, numeric Linux input code string.
- `logo` is the Super/Windows key. It is not named `mod` or `super`.
- Autostart runs through `/bin/sh -c`, in order, after socket/backend startup. Reload
  runs only commands added since the previous config; existing ones never rerun.
  When monograph exits, it stops the programs it autostarted, so daemons such as
  `pipewire` do not linger into the next login. Programs that detach into
  their own session are left alone.

Builders create their target array if absent. C parser limits still apply: 64 rules,
16 monitor rules, 256 keybinds/buttons, 32 autostart commands.

## Bindings / Actions

`monograph.bind(combo, callback[, mode])` accepts ordinary callbacks and action
factories. The optional mode defaults to `"default"`; `"*"` matches every mode.

```lua
monograph.bind("logo+f", monograph.toggle_fullscreen())
monograph.bind("logo+h", monograph.focus("left"))
monograph.bind("logo+shift+l", monograph.swap("right"))
monograph.bind("logo+space", monograph.spawn("wofi", "--show", "drun"))

monograph.bind("logo+shift+return", function()
	monograph.action("spawn", os.getenv("TERMINAL") or "foot")
end)
```

Factories: `spawn`, `kill_client`, `toggle_floating`, `toggle_fullscreen`,
`toggle_gaps`, `quit`, `view`, `toggle_view`, `tag`, `toggle_tag`, `view_shift`,
`tag_shift`, `focus`, `swap`, `focus_monitor`, `move_to_monitor`, `layout`,
`move_resize`, `move_center`, `move`, `resize`, `split`, `mode`, `vt`.

Factory arguments become action strings; numbers are converted to strings. Use
`monograph.action(name, ...)` inside callbacks for dynamic behavior. Binding combos are
`modifier+...+XKB-keysym`, case-insensitive, and match the same physical key across all
configured keyboard layouts. For an explicit physical key use `logo+keycode:38`
(XKB keycode, Linux evdev code + 8). Legacy `keybinds` entries accept the same choice
via `key = "a"` or `keycode = 38`. See [Actions](actions.md) for action arguments.

## Legacy Compatibility

Global tables remain valid and can coexist with the builder API:

```lua
appearance = { gaps = 10 }
rules = { { app_id = "foot", floating = true } }
monograph.bind("logo+return", function() monograph.action("spawn", "foot") end)
```

Do not define a builder-managed list globally *after* appending builders: replacing
`rules`, `monitors`, `buttons`, or `autostart` discards earlier builder entries.

## Modules

```lua
local base = os.getenv("XDG_CONFIG_HOME") or (os.getenv("HOME") .. "/.config")
package.path = base .. "/monograph/?.lua;" .. package.path
require("settings.appearance")
require("bindings.keys")
```

Modules share globals and the `monograph` API. Define base tables before modules that
append builders.

## Hot Reload

monograph watches the active config with inotify. Valid reload replaces runtime config
and callbacks; errors retain the prior config. A config that exceeds the instruction
budget (possible infinite loop) is treated as an error, so the compositor thread is not
blocked. Unknown action names and malformed binding combinations fail at load time with
the Lua file/line in the log. Wrong field types fall back to defaults with a warning
that names the config path and field. Everything applies without a restart:

- bindings, mouse bindings, rules for new windows, and later action reads
- input settings (key repeat, libinput options) on connected devices
- gaps; switching between zero and non-zero gaps turns them on or off everywhere,
  otherwise each monitor keeps its `togglegaps` state
- border sizes and colors on existing windows, root and fullscreen backgrounds
- monitor rules: a monitor whose matching rule changed gets its scale, transform,
  and position re-applied; unchanged rules leave runtime state alone
- autostart: newly added commands run; existing ones do not rerun, and removed
  ones keep running until stopped by hand
