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

## Window State

### `togglefloating`

Toggle focused window between tiled and floating state.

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
release.

## Layout

### `togglegaps`

Enable or disable configured gaps on selected monitor.

```lua
monograph.action("togglegaps")
```

### `setlayout`

Select layout by zero-based compiled layout index:

- `0`: floating (`"><>"`)
- `1`: dwindle (`"[T]"`)

```lua
monograph.action("setlayout", "0")
monograph.action("setlayout", "1")
```

Omitting index toggles between selected monitor's two layout slots.

### `focusdir`

Focus tiled window nearest given direction.

```lua
monograph.action("focusdir", "left")
monograph.action("focusdir", "right")
monograph.action("focusdir", "up")
monograph.action("focusdir", "down")
```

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
