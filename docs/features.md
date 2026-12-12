# Feature Matrix

This page separates behavior that is implemented and tested from work that is
planned or intentionally unsupported. It describes the current tree; see
[Configuration](configuration.md), [Actions](actions.md), and
[monoctl](monoctl.md) for usage details.

## Implemented

| Area | Behavior |
| --- | --- |
| Tiling | Cursor-aware dwindle layout, directional focus/move, tile drag with edge preview |
| Tabbed | Monitor-wide `[T]` layout plus nested per-container tab groups with clickable tab bars; focus left/right/up/down walks tab order |
| Titlebars | Sway-style server-side titlebars with Pango/Cairo text for tiled and floating windows |
| Splits | `split horizontal`, `vertical`, `toggle`; tuned split ratios survive orientation changes |
| Resize | Sway-style `resize grow|shrink|set` in pixels or percent, plus pointer resize |
| Floating | Toggle floating without losing geometry; drag and resize floating windows |
| Fullscreen | Per-client fullscreen with saved normal geometry; moves across outputs |
| Multi-monitor | Monitor rules, hotplug layout, focus/move across outputs, per-output state |
| Workspaces | Nine internal tag slots, dynamic `ext-workspace-v1` view for selected/occupied tags |
| Modes | Modal binding modes, `mode_block`, per-mode and `*` bindings; active mode in status/IPC |
| Config | Lua 5.4, hot reload, rollback on syntax/runtime errors, instruction budget for runaway top-level code |
| Validation | Wiring-time errors for bad binding combos/action names; type warnings for config fields |
| Status | `auto`, `human`, and `dwl` formats; JSON Lines and text output via `monoctl` |
| IPC | `dwl-ipc-unstable-v2` v4: tags, layouts, title/appid, fullscreen/floating, mode, per-output event masks |
| Desktop | Layer shell, session lock, idle inhibit/notify, screencopy, output management, XWayland |
| Build | Make, Nix flake, NixOS/Home Manager/hjem modules, headless and VM test paths |

## Planned / In Progress

| Area | Gap |
| --- | --- |
| Layouts | No stacked layout yet; tabbed and dwindle are the compiled layouts |
| Split ratios | Ratios are tracked per dwindle node; structural moves still choose a fresh even split for a newly created pair |
| Drag alternatives | Keyboard focus/swap exist, but there is no keyboard-driven tree insertion gesture beyond `split` and directional move |
| IPC discovery | Event masks reduce traffic, but there is no separate capability/version probe beyond binding the manager |
| Testing | Headless integration tests depend on Python and a working scenefx renderer; not every protocol edge case has an automated fixture |
| Protocol edge cases | Session lock, idle inhibition, screencopy, ext-workspace lifecycle, and XWayland focus/modality have manual validation gaps; the historical audit in `bug-audit-2026-11-01.md` tracks specific cases |
| XWayland | Popups, dialogs, override-redirect windows, and focus/modality edge cases are handled but not exhaustively tested |

## Intentionally Unsupported

- Infinite canvas mode and canvas panning were removed. `togglecanvas` and
  `canvaspan` remain accepted no-ops so old configs do not abort.
- Stacked layout and `split none`. Tabbed is available as a layout.
- Runtime Lua code that blocks indefinitely: configs are stopped by an
  instruction budget instead of being allowed to freeze the compositor.

## Validation and Diagnostics

```sh
make check        # animation/tree, Lua parser/hot-reload, monoctl
make sanitize     # ASan + UBSan build of the same suites
make check-headless
make performance
```

Sanitizer builds are development aids, not release builds. The Nix flake also
builds the package, modules, and test VM; see [Nix](nix.md).
