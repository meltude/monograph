#ifndef MONO_ACTIONS_H
#define MONO_ACTIONS_H

#include <stdint.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/util/edges.h>

/*
 * String -> value tables shared by the Lua action factories and
 * dispatch_action(). Keeping them here makes the accepted spellings a single
 * list instead of a chain of strcmp() calls in src/actions.c.
 */

typedef struct {
	const char *name;
	ActionType  type;
} ActionName;

static const ActionName action_names[] = {
	{"spawn", ActionSpawn},
	{"killclient", ActionKillClient},
	{"togglefloating", ActionToggleFloating},
	{"togglefullscreen", ActionToggleFullscreen},
	{"togglegaps", ActionToggleGaps},
	{"quit", ActionQuit},
	{"viewshift", ActionViewShift},
	{"togglecanvas", ActionCanvasToggle},
	{"canvaspan", ActionCanvasPan},
	{"tagshift", ActionTagShift},
	{"movecenter", ActionMoveCenter},
	{"view", ActionView},
	{"toggleview", ActionToggleView},
	{"tag", ActionTag},
	{"toggletag", ActionToggleTag},
	{"focusdir", ActionFocusDir},
	{"swapdir", ActionSwapDir},
	{"focusmon", ActionFocusMonitor},
	{"setlayout", ActionSetLayout},
	{"tagmon", ActionTagMonitor},
	{"moveresize", ActionMoveResize},
	{"chvt", ActionChvt},
	{"resize", ActionResize},
	{"mode", ActionMode},
	{"move", ActionMove},
	{"split", ActionSplit},
};

typedef struct {
	const char *name;
	enum wlr_direction direction;
} DirectionName;

static const DirectionName direction_names[] = {
	{"left", WLR_DIRECTION_LEFT},
	{"right", WLR_DIRECTION_RIGHT},
	{"up", WLR_DIRECTION_UP},
	{"down", WLR_DIRECTION_DOWN},
};

typedef struct {
	const char *name;
	uint32_t    axis;
} ResizeAxisName;

static const ResizeAxisName resize_axis_names[] = {
	{"width", RESIZE_AXIS_HORIZONTAL},
	{"horizontal", RESIZE_AXIS_HORIZONTAL},
	{"height", RESIZE_AXIS_VERTICAL},
	{"vertical", RESIZE_AXIS_VERTICAL},
	{"left", WLR_EDGE_LEFT},
	{"right", WLR_EDGE_RIGHT},
	{"up", WLR_EDGE_TOP},
	{"down", WLR_EDGE_BOTTOM},
};

typedef struct {
	const char *name;
	int         unit;
} ResizeUnitName;

static const ResizeUnitName resize_unit_names[] = {
	{"px", ResizeUnitPx},
	{"ppt", ResizeUnitPpt},
};

typedef struct {
	const char *name;
	int         kind;
} SplitKindName;

static const SplitKindName split_kind_names[] = {
	{"h", SplitHorizontal},
	{"horizontal", SplitHorizontal},
	{"v", SplitVertical},
	{"vertical", SplitVertical},
	{"t", SplitToggle},
	{"toggle", SplitToggle},
};

#endif /* MONO_ACTIONS_H */
