-- Monograph configuration. This is normal Lua: compose tables, loops, functions.

local terminal = os.getenv("TERMINAL") or "foot"
local launcher = { "wofi", "--show", "drun" }
local tag = function(n) return 1 << (n - 1) end

monograph.config {
	sloppy_focus = true,
	bypass_surface_visibility = false,
	log_level = "error",
	status_format = "auto",

	appearance = {
		gaps = 0,
		smart_gaps = false,
		inner_border_px = 2,
		outer_border_px = 2,
		titlebar = false,
		titlebar_height = 24,
		font = "monospace 10",
		root_color = 0x222222ff,
		inner_border_color = 0x555555ff,
		outer_border_color = 0x111111ff,
		inner_focus_color = 0xeeeeeeff,
		outer_focus_color = 0x555555ff,
		inner_urgent_color = 0xff5555ff,
		outer_urgent_color = 0x991111ff,
		fullscreen_bg = 0x000000ff,
		titlebar_bg = 0x1e1e2eff,
		titlebar_fg = 0xd8d8d8ff,
		titlebar_focus_bg = 0x3b4a63ff,
		titlebar_focus_fg = 0xffffffff,
	},

	animations = {
		enabled = true,
		speed = 1.0, -- 2 = twice as fast
	},

	input = {
		repeat_rate = 40,
		repeat_delay = 250,
		tap_to_click = true,
		tap_and_drag = true,
		drag_lock = false,
		natural_scrolling = false,
		disable_while_typing = true,
		left_handed = false,
		middle_button_emulation = false,
		scroll_method = "2fg",
		click_method = "button_areas",
		accel_profile = "adaptive",
		accel_speed = 0.0,
		xkb_layout = "us",
		xkb_variant = "",
		xkb_options = "",
	},
}

-- First matching output rule wins. `name = nil` is the catch-all.
monograph.monitor {
	name = nil, mfact = 0.55, nmaster = 1,
	scale = 1.0, transform = 0, x = -1, y = -1,
}

-- Rules append in order. app_id and title are substring matches.
monograph.rule { app_id = "org.gimp.GIMP", floating = true, monitor = -1 }
monograph.rule { title = "Picture-in-Picture", floating = true, monitor = -1 }

-- Commands run after the Wayland socket is live.
for _, command in ipairs {
	"dbus-update-activation-environment --systemd WAYLAND_DISPLAY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP",
	"systemctl --user import-environment WAYLAND_DISPLAY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP",
	"waybar",
} do
	monograph.autostart(command)
end

monograph.button { mods = { "logo" }, button = "left", action = "moveresize", args = { "move" } }
monograph.button { mods = { "logo" }, button = "right", action = "moveresize", args = { "resize" } }
monograph.button { mods = { "logo" }, button = "middle", action = "togglefloating" }

-- Bindings match the physical key across all configured keyboard layouts.
-- Use "logo+keycode:38" when you need an explicit XKB keycode (evdev code + 8).
-- Action factories make common bindings declarative.
monograph.bind("logo+return", monograph.spawn(terminal))
monograph.bind("logo+space", monograph.spawn(table.unpack(launcher)))
monograph.bind("logo+q", monograph.kill_client())
monograph.bind("logo+shift+e", monograph.quit())
monograph.bind("logo+f", monograph.toggle_fullscreen())
monograph.bind("logo+v", monograph.toggle_floating())
monograph.bind("logo+g", monograph.toggle_gaps())
monograph.bind("logo+c", monograph.move_center())

-- Layouts: dwindle (index 0) and tabbed (index 1). In tabbed mode focus and
-- the tab bar switch between tiled windows; the tree is kept for going back.
monograph.bind("logo+d", monograph.layout("0"))
monograph.bind("logo+w", monograph.layout("1"))
-- Turn the focused dwindle container into a nested tab group and back.
monograph.bind("logo+ctrl+w", monograph.tabbed())

-- Modal resize mode, Sway-style. Press logo+r, then h/j/k/l to resize.
monograph.bind("logo+r", monograph.mode("resize"))
monograph.mode_block("resize", function()
	monograph.bind("h", monograph.resize("shrink", "width", 10, "px"))
	monograph.bind("l", monograph.resize("grow", "width", 10, "px"))
	monograph.bind("k", monograph.resize("shrink", "height", 10, "px"))
	monograph.bind("j", monograph.resize("grow", "height", 10, "px"))
	monograph.bind("Left", monograph.resize("shrink", "width", 10, "px"))
	monograph.bind("Right", monograph.resize("grow", "width", 10, "px"))
	monograph.bind("Up", monograph.resize("shrink", "height", 10, "px"))
	monograph.bind("Down", monograph.resize("grow", "height", 10, "px"))
	monograph.bind("Return", monograph.mode("default"))
	monograph.bind("Escape", monograph.mode("default"))
end)

-- Change the focused tile's dwindle split orientation. The next window
-- opened next to the pair follows it.
monograph.bind("logo+ctrl+v", monograph.split("vertical"))
monograph.bind("logo+ctrl+s", monograph.split("horizontal"))
monograph.bind("logo+ctrl+t", monograph.split("toggle"))

for direction, key in pairs { left = "h", down = "j", up = "k", right = "l" } do
	monograph.bind("logo+" .. key, monograph.focus(direction))
	monograph.bind("logo+shift+" .. key, monograph.swap(direction))
end

-- Sway-style movement, including floating clients and output edges.
for direction, key in pairs { left = "Left", down = "Down", up = "Up", right = "Right" } do
	monograph.bind("logo+shift+" .. key, monograph.move(direction))
end

monograph.bind("logo+bracketleft", monograph.view_shift(-1))
monograph.bind("logo+bracketright", monograph.view_shift(1))
monograph.bind("logo+shift+bracketleft", monograph.tag_shift(-1))
monograph.bind("logo+shift+bracketright", monograph.tag_shift(1))
monograph.bind("logo+comma", monograph.focus_monitor("left"))
monograph.bind("logo+period", monograph.focus_monitor("right"))
monograph.bind("logo+shift+comma", monograph.move_to_monitor("left"))
monograph.bind("logo+shift+period", monograph.move_to_monitor("right"))

for n = 1, 9 do
	monograph.bind("logo+" .. n, monograph.view(tag(n)))
	monograph.bind("logo+ctrl+" .. n, monograph.toggle_view(tag(n)))
	monograph.bind("logo+shift+" .. n, monograph.tag(tag(n)))
	monograph.bind("logo+ctrl+shift+" .. n, monograph.toggle_tag(tag(n)))
end

-- Use callbacks when behavior genuinely needs Lua logic.
monograph.bind("logo+shift+return", function()
	monograph.action("spawn", terminal)
end)
