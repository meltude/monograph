# Actions

`monograph.action()` invokes compositor behavior from a Lua callback:

```lua
monograph.bind("logo+f", function()
	monograph.action("togglefullscreen")
end)
```

All arguments after action name are strings. Actions that expect numbers parse
them as decimal integers.

## Programs and Session

### `spawn`

Start a program. Each argument becomes one `argv` item; no shell expansion
occurs unless you explicitly start a shell.

```lua
monograph.action("spawn", "foot")
monograph.action("spawn", "wofi", "--show", "drun")
monograph.action("spawn", "sh", "-c", "grim - | wl-copy")
```

### `killclient`

Ask focused client to close.

```lua
monograph.action("killclient")
```

### `quit`

Terminate compositor cleanly.

```lua
monograph.action("quit")
```

### `chvt`

Switch Linux virtual terminal. Requires direct DRM session.

```lua
monograph.action("chvt", "2")
```

## Modes

### `mode`

Switch the active modal binding mode. Bindings belong to `"default"` unless a
third argument is passed to `monograph.bind`, or `mode` is set on a legacy
keybind entry. Use `"*"` for a binding that works in every mode.

```lua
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
```

The third argument to `monograph.bind` also takes a mode directly:
`monograph.bind("logo+ctrl+h", ..., "resize")`.

## Window State

### `togglefloating`

Toggle focused window between tiled and floating state. A window keeps its
current size and position, so a tiled window floats at the size of its tile.

```lua
monograph.action("togglefloating")
```

### `togglefullscreen`

Toggle focused window fullscreen.

```lua
monograph.action("togglefullscreen")
```

### `movecenter`

Center focused floating window on selected monitor. Tiled windows are ignored.

```lua
monograph.action("movecenter")
```

### `moveresize`

Begin interactive mouse move or resize for window under pointer.

```lua
monograph.action("moveresize", "move")
monograph.action("moveresize", "resize")
```

Normally used from `buttons`, because operation follows pointer until button
release. Hold `Shift` while resizing a floating window to preserve its aspect
ratio.

### `move`

Move the focused window. Floating windows move by pixels; tiled windows move
inside the dwindle tree and fall through to the adjacent output at an edge.

```lua
monograph.action("move", "left", "20", "px")
monograph.action("move", "right")
monograph.action("move", "center")
monograph.action("move", "workspace", "4")
monograph.action("move", "output", "left")
```

Accepted forms:

- `move left|right|up|down [amount] [px]` — default amount is `10`.
- `move center`
- `move workspace <tag-mask>`
- `move output <left|right|up|down>`
- Optional `window`, `container`, and `to` words are ignored, so
  `move window to output left` works.

Tiled movement uses the same directional nearest-neighbor logic as `swapdir`.
If no neighbor exists in that direction, the window moves to the adjacent
output.

## Default Bindings

The starter `config.lua` installs these bindings by default:

| Binding | Action |
|---|---|
| `logo+Return` | Open terminal |
| `logo+Space` | Open launcher |
| `logo+Q` | Close focused window |
| `logo+Shift+E` | Quit monograph |
| `logo+1`–`9` | View tag |
| `logo+Shift+1`–`9` | Tag focused window |
| `logo+H/J/K/L` | Focus tiled window by direction |
| `logo+Shift+H/J/K/L` | Swap tiled window by direction |
| `logo+Shift+Left/Down/Up/Right` | Move focused window |
| `logo+C` | Center focused floating window |
| `logo+V` | Toggle floating |
| `logo+F` | Toggle fullscreen |
| `logo+G` | Toggle gaps |
| `logo+R` | Enter resize modal mode |
| `logo+Ctrl+V/S/T` | Split vertical/horizontal/toggle |

In resize mode (`logo+R`), press `h`/`Left` to shrink width, `l`/`Right` to
grow width, `k`/`Up` to shrink height, `j`/`Down` to grow height, and
`Return`/`Escape` to return to normal mode.

### `resize`

Sway-style keyboard resize for the focused client. Tiled clients adjust the
nearest matching dwindle split; floating clients change size in pixels.

```lua
monograph.action("resize", "grow", "width", "10", "ppt")
monograph.action("resize", "shrink", "height", "10", "ppt")
monograph.action("resize", "grow", "left", "40", "px")
monograph.action("resize", "set", "width", "800", "px")
```

- Commands: `grow`, `shrink`, `set`.
- Axes: `width`/`horizontal`, `height`/`vertical`, or `left`, `right`, `up`, `down`.
- Units: `px` or `ppt` (percent of the monitor/split). Omitting the unit uses
  `ppt` for tiled clients and `px` for floating clients.
- Omitting the amount uses `10`.
- `set` applies to one axis at a time.

```lua
-- Sway-like manual resize bindings
monograph.bind("logo+ctrl+h", monograph.resize("shrink", "width", 10, "ppt"))
monograph.bind("logo+ctrl+l", monograph.resize("grow", "width", 10, "ppt"))
monograph.bind("logo+ctrl+k", monograph.resize("shrink", "height", 10, "ppt"))
monograph.bind("logo+ctrl+j", monograph.resize("grow", "height", 10, "ppt"))
```

## Layout

### `split`

Set the sticky splith/splitv direction for the focused tile, like Sway. This
edits the dwindle tree; it does not switch the monitor into tabbed layout. Use
`setlayout` for that.

```lua
monograph.action("split", "horizontal")
monograph.action("split", "vertical")
monograph.action("split", "toggle")
```

- `horizontal` / `h`: put the focused tile and its siblings side by side.
- `vertical` / `v`: stack them.
- `toggle` / `t`: flip the current orientation.
- `none` / `n`: rejected with an error; dwindle has no flattened split.

The direction is sticky: a new window joins the focused tile's splith/splitv
block as its last child, so `split vertical` followed by opening windows keeps
stacking them below. Dwindle then halves the focused tile, so later windows in
a long stack get progressively smaller until you split or tab them.

The split ratio (set by resize mode or pointer resize) is preserved when the
axis flips, so switching a tuned pair between horizontal and vertical does not
throw the ratio away. On a lone tiled window `split` only records the direction
for the next window. `split` does nothing when the focused client is floating
or fullscreen, or the argument is unknown. Split axes are never re-derived from
the current geometry, so resizing, closing, or moving windows between monitors
does not silently swap rows and columns.

### `tabbed`

Toggle the focused container into or out of a tabbed group:

```lua
monograph.action("tabbed")
```

A tabbed group stacks its children in one client area and draws its own tab
bar. Groups can be nested inside dwindle splits, and a tab can itself contain
a split subtree. New windows opened next to a tab join that group as another
tab; use `split horizontal` or `split vertical` on a tabbed group to turn it
back into real splits. `setlayout` still switches the whole monitor between
the dwindle and tabbed layouts; this action works inside dwindle. The example
config binds it to `logo+ctrl+w`.

### `togglegaps`

Enable or disable configured gaps on selected monitor.

```lua
monograph.action("togglegaps")
```

### `setlayout`

Select layout by zero-based compiled layout index. Monograph has dwindle
(`"[D]"`, index `0`) and tabbed (`"[T]"`, index `1`).

```lua
monograph.action("setlayout", "0") -- dwindle
monograph.action("setlayout", "1") -- tabbed
```

Omitting the index toggles between the selected monitor's two remembered layout
slots. In tabbed mode all tiled windows share one frame; the tab bar shows their
titles, clicking a tab focuses it, and horizontal/vertical focus moves through
the tab order. Switching back to dwindle restores the tree.

### `focusdir`

Focus tiled window nearest given direction.

```lua
monograph.action("focusdir", "left")
monograph.action("focusdir", "right")
monograph.action("focusdir", "up")
monograph.action("focusdir", "down")
```

In tabbed layout, left/up move to the previous tab and right/down to the next
tab. `swap` reorders tabs when the monitor is tabbed.

### `swapdir`

Move focused tiled window toward given direction by swapping/repositioning it
inside dwindle tree.

```lua
monograph.action("swapdir", "left")
```

Accepted directions match `focusdir`.

## Tags

Tags use bitmasks. For tag number `n`, mask is `1 << (n - 1)`.

```lua
local tag_1 = tostring(1 << 0) -- "1"
local tag_2 = tostring(1 << 1) -- "2"
local tag_9 = tostring(1 << 8) -- "256"
```

### `view`

Show exact tag mask. String `"all"` shows all tags. Calling without argument
returns to previous tag set.

```lua
monograph.action("view", "1")
monograph.action("view", "all")
monograph.action("view")
```

### `toggleview`

Add/remove tags in current view. Operation is ignored if it would leave no
visible tags.

```lua
monograph.action("toggleview", "4")
```

### `tag`

Move focused window to exact tag mask.

```lua
monograph.action("tag", "8")
```

### `toggletag`

Add/remove tags on focused window. Operation is ignored if it would leave
window with no tags.

```lua
monograph.action("toggletag", "2")
```

### `viewshift`

View next or previous tag relative to lowest active tag.

```lua
monograph.action("viewshift", "1")
monograph.action("viewshift", "-1")
```

### `tagshift`

Move focused window to next or previous tag.

Sending a window to a hidden tag slides it toward the destination while staying
on the current workspace. This also applies to `tag` and `toggletag`.

```lua
monograph.action("tagshift", "1")
monograph.action("tagshift", "-1")
```

## Monitors

### `focusmon`

Focus monitor in horizontal direction.

```lua
monograph.action("focusmon", "left")
monograph.action("focusmon", "right")
```

### `tagmon`

Send focused window to monitor in horizontal direction.

```lua
monograph.action("tagmon", "left")
monograph.action("tagmon", "right")
```

## Binding Loop Example

```lua
local function bind_action(keys, action, ...)
	local args = { ... }
	monograph.bind(keys, function()
		monograph.action(action, table.unpack(args))
	end)
end

for tag = 1, 9 do
	local key = tostring(tag)
	local mask = tostring(1 << (tag - 1))
	bind_action("logo+" .. key, "view", mask)
	bind_action("logo+shift+" .. key, "tag", mask)
end
```
