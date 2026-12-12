#ifndef MONO_ACTION_LIST_H
#define MONO_ACTION_LIST_H

/*
 * Single source of truth for the action names accepted by
 * monograph.action(). The X macro is expanded by the compositor (with the
 * ActionType enum) and by the config parser (for load-time validation).
 */
#define MONO_ACTION_LIST(X) \
	X(spawn, Spawn) \
	X(killclient, KillClient) \
	X(togglefloating, ToggleFloating) \
	X(togglefullscreen, ToggleFullscreen) \
	X(togglegaps, ToggleGaps) \
	X(quit, Quit) \
	X(viewshift, ViewShift) \
	X(togglecanvas, CanvasToggle) \
	X(canvaspan, CanvasPan) \
	X(tagshift, TagShift) \
	X(movecenter, MoveCenter) \
	X(view, View) \
	X(toggleview, ToggleView) \
	X(tag, Tag) \
	X(toggletag, ToggleTag) \
	X(focusdir, FocusDir) \
	X(swapdir, SwapDir) \
	X(focusmon, FocusMonitor) \
	X(setlayout, SetLayout) \
	X(tagmon, TagMonitor) \
	X(moveresize, MoveResize) \
	X(chvt, Chvt) \
	X(resize, Resize) \
	X(mode, Mode) \
	X(move, Move) \
	X(split, Split) \
	X(tabbed, Tabbed)

#endif /* MONO_ACTION_LIST_H */
