/* Included by src/main.c; do not compile separately. */

/* Config action dispatch and process actions. */


void
chvt(const Arg *arg)
{
	if (!session) {
		fprintf(stderr, "monograph: chvt: no session (not running on DRM)\n");
		return;
	}
	wlr_session_change_vt(session, arg->ui);
}


static int
parse_int_arg(const char *text, int *value)
{
	char *end;
	long parsed;

	if (!text || !*text)
		return 0;
	errno = 0;
	parsed = strtol(text, &end, 10);
	if (errno == ERANGE || *end || parsed < INT_MIN || parsed > INT_MAX)
		return 0;
	*value = (int)parsed;
	return 1;
}


static int
parse_uint_arg(const char *text, uint32_t *value)
{
	char *end;
	unsigned long parsed;

	if (!text || !*text || *text == '-')
		return 0;
	errno = 0;
	parsed = strtoul(text, &end, 10);
	if (errno == ERANGE || *end || parsed > UINT32_MAX)
		return 0;
	*value = (uint32_t)parsed;
	return 1;
}


static ActionType
action_type(const char *action)
{
	if (!strcmp(action, "spawn")) return ActionSpawn;
	if (!strcmp(action, "killclient")) return ActionKillClient;
	if (!strcmp(action, "togglefloating")) return ActionToggleFloating;
	if (!strcmp(action, "togglefullscreen")) return ActionToggleFullscreen;
	if (!strcmp(action, "togglegaps")) return ActionToggleGaps;
	if (!strcmp(action, "quit")) return ActionQuit;
	if (!strcmp(action, "viewshift")) return ActionViewShift;
	if (!strcmp(action, "togglecanvas")) return ActionCanvasToggle;
	if (!strcmp(action, "canvaspan")) return ActionCanvasPan;
	if (!strcmp(action, "tagshift")) return ActionTagShift;
	if (!strcmp(action, "movecenter")) return ActionMoveCenter;
	if (!strcmp(action, "view")) return ActionView;
	if (!strcmp(action, "toggleview")) return ActionToggleView;
	if (!strcmp(action, "tag")) return ActionTag;
	if (!strcmp(action, "toggletag")) return ActionToggleTag;
	if (!strcmp(action, "focusdir")) return ActionFocusDir;
	if (!strcmp(action, "swapdir")) return ActionSwapDir;
	if (!strcmp(action, "focusmon")) return ActionFocusMonitor;
	if (!strcmp(action, "setlayout")) return ActionSetLayout;
	if (!strcmp(action, "tagmon")) return ActionTagMonitor;
	if (!strcmp(action, "moveresize")) return ActionMoveResize;
	if (!strcmp(action, "chvt")) return ActionChvt;
	if (!strcmp(action, "resize")) return ActionResize;
	if (!strcmp(action, "mode")) return ActionMode;
	if (!strcmp(action, "move")) return ActionMove;
	if (!strcmp(action, "split")) return ActionSplit;
	return ActionUnknown;
}


static enum wlr_direction
direction_arg(const char *name)
{
	if (!name)
		return (enum wlr_direction)-1;
	switch (name[0]) {
	case 'l': return !strcmp(name, "left") ? WLR_DIRECTION_LEFT : -1;
	case 'r': return !strcmp(name, "right") ? WLR_DIRECTION_RIGHT : -1;
	case 'u': return !strcmp(name, "up") ? WLR_DIRECTION_UP : -1;
	case 'd': return !strcmp(name, "down") ? WLR_DIRECTION_DOWN : -1;
	default: return (enum wlr_direction)-1;
	}
}


static uint32_t
resize_axis_arg(const char *name)
{
	if (!name)
		return WLR_EDGE_NONE;
	if (!strcmp(name, "width") || !strcmp(name, "horizontal"))
		return RESIZE_AXIS_HORIZONTAL;
	if (!strcmp(name, "height") || !strcmp(name, "vertical"))
		return RESIZE_AXIS_VERTICAL;
	if (!strcmp(name, "left")) return WLR_EDGE_LEFT;
	if (!strcmp(name, "right")) return WLR_EDGE_RIGHT;
	if (!strcmp(name, "up")) return WLR_EDGE_TOP;
	if (!strcmp(name, "down")) return WLR_EDGE_BOTTOM;
	return WLR_EDGE_NONE;
}


static int
resize_unit_arg(const char *name)
{
	if (!name || !*name)
		return ResizeUnitDefault;
	if (!strcmp(name, "px"))
		return ResizeUnitPx;
	if (!strcmp(name, "ppt"))
		return ResizeUnitPpt;
	return -1;
}


/* Returns a SplitKind or -1 when name is missing or unknown. */
static int
split_kind_arg(const char *name)
{
	if (!name)
		return -1;
	if (!strcmp(name, "h") || !strcmp(name, "horizontal"))
		return SplitHorizontal;
	if (!strcmp(name, "v") || !strcmp(name, "vertical"))
		return SplitVertical;
	if (!strcmp(name, "t") || !strcmp(name, "toggle"))
		return SplitToggle;
	return -1;
}


/* dispatch_action maps a CfgKeybind/CfgButton action string to the
 * corresponding compositor function and calls it. args[0] is used where
 * needed (spawn argv, tag mask, direction, etc). */
void
dispatch_action(const char *action, const char (*args)[CFG_MAX_STRLEN], int nargs)
{
	Arg arg = {0};
	const char *a0 = nargs > 0 ? args[0] : NULL;
	int parsed;

	switch (action_type(action)) {
	case ActionSpawn: {
		const char *argv[CFG_MAX_ARGS + 1];
		int i;
		for (i = 0; i < nargs && i < CFG_MAX_ARGS; i++)
			argv[i] = args[i];
		argv[i] = NULL;
		arg.v = argv;
		spawn(&arg);
		break;
	}
	case ActionKillClient: killclient(NULL); break;
	case ActionToggleFloating: togglefloating(NULL); break;
	case ActionToggleFullscreen: togglefullscreen(NULL); break;
	case ActionToggleGaps: togglegaps(NULL); break;
	case ActionQuit: quit(NULL); break;
	case ActionViewShift:
		if (a0 && parse_int_arg(a0, &parsed)) arg.i = parsed;
		viewshift(&arg);
		break;
	case ActionCanvasToggle:
	case ActionCanvasPan:
		fprintf(stderr, "monograph: canvas mode is disabled; Monograph only uses dwindle tiling\n");
		break;
	case ActionTagShift:
		if (a0 && parse_int_arg(a0, &parsed)) arg.i = parsed;
		tagshift(&arg);
		break;
	case ActionMoveCenter:
		if (a0 && parse_int_arg(a0, &parsed)) arg.i = parsed;
		movecenter(&arg);
		break;
	case ActionView:
		if (a0 && strcmp(a0, "all") == 0) arg.ui = ~0u;
		else if (a0 && !parse_uint_arg(a0, &arg.ui)) {
			fprintf(stderr, "monograph: invalid view tag mask '%s'\n", a0);
			break;
		}
		view(&arg);
		break;
	case ActionToggleView:
		if (!a0 || !parse_uint_arg(a0, &arg.ui)) {
			fprintf(stderr, "monograph: invalid toggleview tag mask\n");
			break;
		}
		toggleview(&arg);
		break;
	case ActionTag:
		if (!a0 || !parse_uint_arg(a0, &arg.ui)) {
			fprintf(stderr, "monograph: invalid tag mask\n");
			break;
		}
		tag(&arg);
		break;
	case ActionToggleTag:
		if (!a0 || !parse_uint_arg(a0, &arg.ui)) {
			fprintf(stderr, "monograph: invalid toggletag tag mask\n");
			break;
		}
		toggletag(&arg);
		break;
	case ActionFocusDir:
		arg.i = direction_arg(a0);
		focusdir(&arg);
		break;
	case ActionSwapDir:
		arg.i = direction_arg(a0);
		swapdir(&arg);
		break;
	case ActionFocusMonitor:
		arg.i = direction_arg(a0);
		focusmon(&arg);
		break;
	case ActionSetLayout:
		if (a0) {
			if (!parse_uint_arg(a0, &arg.ui)) {
				fprintf(stderr, "monograph: invalid layout index '%s'\n", a0);
				break;
			}
		}
		setlayout(a0 ? &arg : NULL);
		break;
	case ActionTagMonitor:
		arg.i = direction_arg(a0);
		tagmon(&arg);
		break;
	case ActionMoveResize:
		if (a0 && !strcmp(a0, "move")) arg.ui = CurMove;
		else if (a0 && !strcmp(a0, "resize")) arg.ui = CurResize;
		moveresize(&arg);
		break;
	case ActionResize: {
		if (a0 && !strcmp(a0, "set")) {
			const char *which = nargs > 1 ? args[1] : NULL;
			const char *value = nargs > 2 ? args[2] : NULL;
			uint32_t axis = resize_axis_arg(which);
			int amount, unit;

			if ((axis != RESIZE_AXIS_HORIZONTAL
						&& axis != RESIZE_AXIS_VERTICAL)
					|| !value || !parse_int_arg(value, &amount)) {
				fprintf(stderr, "monograph: expected "
				        "'resize set width|height <amount> [px|ppt]'\n");
				break;
			}
			unit = resize_unit_arg(nargs > 3 ? args[3] : NULL);
			if (unit < 0) {
				fprintf(stderr, "monograph: invalid resize unit\n");
				break;
			}
			resizeclientset(axis, amount, unit);
		} else if (a0 && (!strcmp(a0, "grow") || !strcmp(a0, "shrink"))) {
			uint32_t axis = resize_axis_arg(nargs > 1 ? args[1] : NULL);
			int amount = 10, unit;

			if (axis == WLR_EDGE_NONE) {
				fprintf(stderr, "monograph: expected "
				        "'resize grow|shrink <direction> [amount] [px|ppt]'\n");
				break;
			}
			if (nargs > 2 && !parse_int_arg(args[2], &amount)) {
				fprintf(stderr, "monograph: invalid resize amount\n");
				break;
			}
			unit = resize_unit_arg(nargs > 3 ? args[3] : NULL);
			if (unit < 0) {
				fprintf(stderr, "monograph: invalid resize unit\n");
				break;
			}
			resizeclient(!strcmp(a0, "grow"), axis, amount, unit);
		} else {
			fprintf(stderr, "monograph: expected "
			        "'resize grow|shrink|set ...'\n");
		}
		break;
	}
	case ActionMode:
		if (!a0 || !a0[0]) {
			fprintf(stderr, "monograph: mode requires a name\n");
			break;
		}
		snprintf(cfg.key_mode, sizeof(cfg.key_mode), "%s", a0);
		key_mode_changed = 1;
		printstatus();
		break;
	case ActionMove: {
		int i = 0;
		const char *cmd;

		if (nargs > 0 && (!strcmp(args[0], "window")
				|| !strcmp(args[0], "container")))
			i++;
		if (i < nargs && !strcmp(args[i], "to"))
			i++;
		cmd = i < nargs ? args[i] : NULL;
		if (!cmd) {
			fprintf(stderr, "monograph: expected "
			        "'move left|right|up|down [amount] [px]', "
			        "'move center', 'move workspace <tags>', or "
			        "'move output <direction>'\n");
			break;
		}

		if (!strcmp(cmd, "left") || !strcmp(cmd, "right")
				|| !strcmp(cmd, "up") || !strcmp(cmd, "down")) {
			int amount = 10;
			int direction = direction_arg(cmd);

			if (i + 1 < nargs && !parse_int_arg(args[i + 1], &amount)) {
				fprintf(stderr, "monograph: invalid move amount\n");
				break;
			}
			if (i + 2 < nargs && strcmp(args[i + 2], "px")) {
				fprintf(stderr, "monograph: move only supports px\n");
				break;
			}
			moveclient(direction, amount);
		} else if (!strcmp(cmd, "center")) {
			movecenter(&arg);
		} else if (!strcmp(cmd, "workspace")) {
			if (i + 1 >= nargs
					|| !parse_uint_arg(args[i + 1], &arg.ui)) {
				fprintf(stderr, "monograph: invalid workspace tag mask\n");
				break;
			}
			tag(&arg);
		} else if (!strcmp(cmd, "output")) {
			int direction = direction_arg(i + 1 < nargs
					? args[i + 1] : NULL);

			if (direction < 0) {
				fprintf(stderr, "monograph: invalid output direction\n");
				break;
			}
			arg.i = direction;
			tagmon(&arg);
		} else {
			fprintf(stderr, "monograph: unknown move target '%s'\n", cmd);
		}
		break;
	}
	case ActionSplit: {
		int kind;

		if (a0 && (!strcmp(a0, "n") || !strcmp(a0, "none"))) {
			fprintf(stderr, "monograph: split none is not supported "
			        "with the dwindle layout\n");
			break;
		}
		kind = split_kind_arg(a0);
		if (kind < 0) {
			fprintf(stderr, "monograph: expected "
			        "'split horizontal|vertical|toggle'\n");
			break;
		}
		splitclient(kind);
		break;
	}
	case ActionChvt:
		if (a0 && !parse_uint_arg(a0, &arg.ui)) {
			fprintf(stderr, "monograph: invalid VT '%s'\n", a0);
			break;
		}
		chvt(&arg);
		break;
	case ActionUnknown:
		fprintf(stderr, "monograph: unknown action '%s'\n", action);
		break;
	}
}


void
quit(const Arg *arg)
{
	wl_display_terminate(dpy);
}


void
spawn(const Arg *arg)
{
	if (fork() == 0) {
		dup2(STDERR_FILENO, STDOUT_FILENO);
		setsid();
		execvp(((char **)arg->v)[0], (char **)arg->v);
		die("dwl: execvp %s failed:", ((char **)arg->v)[0]);
	}
}

