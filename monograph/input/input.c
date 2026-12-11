/* Included by monograph/main.c; do not compile separately. */

/* Keyboard, pointer, seat, cursor and drag handling. */


void
axisnotify(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_axis_event *event = data;
	struct wlr_keyboard *keyboard;
	uint32_t mods;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	keyboard = wlr_seat_get_keyboard(seat);
	mods = keyboard ? wlr_keyboard_get_modifiers(keyboard) : 0;

	if (CLEANMASK(mods) == WLR_MODIFIER_LOGO && selmon
			&& (selmon->canvas_tags & selmon->tagset[selmon->seltags])) {
		/* Step from the zoom being animated to, so fast scrolling adds up */
		double from = selmon->zoom_start ? selmon->zoom_to : selmon->zoom;
		anim_zoom(selmon, MIN(1.0, MAX(0.2,
				from + (event->delta < 0 ? 0.1 : -0.1))));
		return;
	}

	wlr_seat_pointer_notify_axis(seat,
			event->time_msec, event->orientation, event->delta,
			event->delta_discrete, event->source, event->relative_direction);
}


void dispatch_action(const char *action, const char (*args)[CFG_MAX_STRLEN], int nargs);

void
buttonpress(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_button_event *event = data;
	struct wlr_keyboard *keyboard;
	uint32_t mods;
	Client *c;
	struct wlr_surface *surface = NULL;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	switch (event->state) {
	case WL_POINTER_BUTTON_STATE_PRESSED:
		/* Another button during a move/resize/drag/pan must not reset the
		 * grab; releasing a button is what finishes it */
		if (cursor_mode != CurNormal && cursor_mode != CurPressed)
			return;
		cursor_mode = CurPressed;
		selmon = xytomon(cursor->x, cursor->y);
		if (locked)
			break;

		/* Change focus if the button was _pressed_ over a client */
		decoration_press = 0;
		xytonode(cursor->x, cursor->y, &surface, &c, NULL, NULL, NULL);
		if (c && (!client_is_unmanaged(c) || client_wants_focus(c)))
			focusclient(c, 1);
		/* A titlebar or tab has no surface of its own. Consume the click so
		 * it does not get forwarded to the newly focused client. */
		decoration_press = c && !surface && !client_is_unmanaged(c);

		keyboard = wlr_seat_get_keyboard(seat);
		mods = keyboard ? wlr_keyboard_get_modifiers(keyboard) : 0;
		for (int i = 0; i < cfg.nbuttons; i++) {
			const CfgButton *b = &cfg.buttons[i];
			if (CLEANMASK(mods) == CLEANMASK(b->mods) &&
					event->button == b->button) {
				dispatch_action(b->command->action, b->command->args, b->command->nargs);
				return;
			}
		}
		/* Dragging a titlebar or tab moves the window, like Sway. A plain
		 * click still only focuses because no motion follows. */
		if (decoration_press && event->button == BTN_LEFT) {
			moveresize(&(Arg){.ui = CurMove});
			return;
		}
		break;
	case WL_POINTER_BUTTON_STATE_RELEASED:
		/* If you released any buttons, we exit interactive move/resize mode. */
		if (!locked && cursor_mode != CurNormal && cursor_mode != CurPressed) {
			wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
			switch (cursor_mode) {
			case CurCanvasPan:
				cursor_mode = CurNormal;
				pan_release(panmon);
				panmon = NULL;
				return;
			case CurTileDrag: {
				Monitor *drop = xytomon(cursor->x, cursor->y);
				int moved = 0;

				if (preselect_target && preselect_edge != EDGE_NONE) {
					if (preselect_target->mon != grabc->mon) {
						selmon = preselect_target->mon;
						setmon(grabc, preselect_target->mon, 0);
					}
					moved = dwindle_move_to_edge(grabc, preselect_target,
							preselect_edge);
				}
				if (!moved) {
					Client *target = tiled_client_at(cursor->x, cursor->y,
							grabc);
					if (target) {
						if (target->mon != grabc->mon) {
							selmon = target->mon;
							setmon(grabc, target->mon, 0);
						} else {
							swaptiled(grabc, target);
						}
					} else if (drop && drop != grabc->mon) {
						selmon = drop;
						setmon(grabc, drop, 0);
					} else {
						resize(grabc, tiledrag_orig_geom, 0);
					}
				}
				wlr_scene_node_reparent(&grabc->scene->node, layers[LyrTile]);
				clear_preselect();
				cursor_mode = CurNormal;
				grabc = NULL;
				return;
			}
			case CurTileResize:
				cursor_mode = CurNormal;
				grabc = NULL;
				tile_resize_edges = 0;
				return;
			case CurMove:
				cursor_mode = CurNormal;
				/* Moving drops the window off on the monitor under
				 * the cursor. */
				selmon = xytomon(cursor->x, cursor->y);
				setmon(grabc, selmon, 0);
				grabc = NULL;
				return;
			case CurResize:
				/* A floating resize stays on its monitor. */
				cursor_mode = CurNormal;
				grabc = NULL;
				return;
			default:
				cursor_mode = CurNormal;
				break;
			}
		}
		cursor_mode = CurNormal;
		break;
	}
	/* If the event wasn't handled by the compositor, notify the client with
	 * pointer focus that a button press has occurred */
	if (decoration_press) {
		if (event->state == WL_POINTER_BUTTON_STATE_RELEASED)
			decoration_press = 0;
		return;
	}
	wlr_seat_pointer_notify_button(seat,
			event->time_msec, event->button, event->state);
}


void
createkeyboard(struct wlr_keyboard *keyboard)
{
	/* Set the keymap to match the group keymap */
	wlr_keyboard_set_keymap(keyboard, kb_group->wlr_group->keyboard.keymap);

	/* Add the new keyboard to the group */
	wlr_keyboard_group_add_keyboard(kb_group->wlr_group, keyboard);
}


KeyboardGroup *
createkeyboardgroup(void)
{
	KeyboardGroup *group = ecalloc(1, sizeof(*group));
	struct xkb_keymap *keymap;

	group->wlr_group = wlr_keyboard_group_create();
	group->wlr_group->data = group;
	wl_list_insert(&keyboard_groups, &group->link);

	/* Prepare an XKB keymap and assign it to the keyboard group. */
	if (!(keymap = config_compile_keyboard_keymap(&cfg.input)))
		die("failed to compile keymap");

	wlr_keyboard_set_keymap(&group->wlr_group->keyboard, keymap);
	xkb_keymap_unref(keymap);

	wlr_keyboard_set_repeat_info(&group->wlr_group->keyboard, cfg.input.repeat_rate, cfg.input.repeat_delay);

	/* Set up listeners for keyboard events */
	LISTEN(&group->wlr_group->keyboard.events.key, &group->key, keypress);
	LISTEN(&group->wlr_group->keyboard.events.modifiers, &group->modifiers, keypressmod);

	group->key_repeat_source = wl_event_loop_add_timer(event_loop, keyrepeat, group);

	/* A seat can only have one keyboard, but this is a limitation of the
	 * Wayland protocol - not wlroots. We assign all connected keyboards to the
	 * same wlr_keyboard_group, which provides a single wlr_keyboard interface for
	 * all of them. Set this combined wlr_keyboard as the seat keyboard.
	 */
	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	return group;
}


void
configurepointer(struct libinput_device *device)
{
	if (libinput_device_config_tap_get_finger_count(device)) {
		libinput_device_config_tap_set_enabled(device, cfg.input.tap_to_click);
		libinput_device_config_tap_set_drag_enabled(device, cfg.input.tap_and_drag);
		libinput_device_config_tap_set_drag_lock_enabled(device, cfg.input.drag_lock);
		libinput_device_config_tap_set_button_map(device, cfg.input.tap_button_map);
	}

	if (libinput_device_config_scroll_has_natural_scroll(device))
		libinput_device_config_scroll_set_natural_scroll_enabled(device, cfg.input.natural_scrolling);

	if (libinput_device_config_dwt_is_available(device))
		libinput_device_config_dwt_set_enabled(device, cfg.input.disable_while_typing);

	if (libinput_device_config_left_handed_is_available(device))
		libinput_device_config_left_handed_set(device, cfg.input.left_handed);

	if (libinput_device_config_middle_emulation_is_available(device))
		libinput_device_config_middle_emulation_set_enabled(device, cfg.input.middle_button_emulation);

	if (libinput_device_config_scroll_get_methods(device) != LIBINPUT_CONFIG_SCROLL_NO_SCROLL)
		libinput_device_config_scroll_set_method(device, cfg.input.scroll_method);

	if (libinput_device_config_click_get_methods(device) != LIBINPUT_CONFIG_CLICK_METHOD_NONE)
		libinput_device_config_click_set_method(device, cfg.input.click_method);

	if (libinput_device_config_send_events_get_modes(device))
		libinput_device_config_send_events_set_mode(device, cfg.input.send_events_mode);

	if (libinput_device_config_accel_is_available(device)) {
		libinput_device_config_accel_set_profile(device, cfg.input.accel_profile);
		libinput_device_config_accel_set_speed(device, cfg.input.accel_speed);
	}
}


void
createpointer(struct wlr_pointer *pointer)
{
	struct libinput_device *device;
	if (wlr_input_device_is_libinput(&pointer->base)
			&& (device = wlr_libinput_get_device_handle(&pointer->base))) {
		Pointer *p = ecalloc(1, sizeof(*p));
		p->device = device;
		LISTEN(&pointer->base.events.destroy, &p->destroy, destroypointer);
		wl_list_insert(&pointers, &p->link);
		configurepointer(device);
	}

	wlr_cursor_attach_input_device(cursor, &pointer->base);
}


void
createpointerconstraint(struct wl_listener *listener, void *data)
{
	PointerConstraint *pointer_constraint = ecalloc(1, sizeof(*pointer_constraint));
	pointer_constraint->constraint = data;
	LISTEN(&pointer_constraint->constraint->events.destroy,
			&pointer_constraint->destroy, destroypointerconstraint);
	if (pointer_constraint->constraint->seat == seat
			&& pointer_constraint->constraint->surface == seat->pointer_state.focused_surface)
		cursorconstrain(pointer_constraint->constraint);
}


void
cursorconstrain(struct wlr_pointer_constraint_v1 *constraint)
{
	struct wlr_pointer_constraint_v1 *old = active_constraint;
	if (active_constraint == constraint)
		return;

	/* Deactivation may destroy a one-shot constraint synchronously. */
	if (old)
		cursorwarptohint();
	active_constraint = NULL;
	if (old)
		wlr_pointer_constraint_v1_send_deactivated(old);

	active_constraint = constraint;
	if (constraint)
		wlr_pointer_constraint_v1_send_activated(constraint);
}


void
cursorframe(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits a frame
	 * event. Frame events are sent after regular pointer events to group
	 * multiple events together. For instance, two axis events may happen at the
	 * same time, in which case a frame event won't be sent in between. */
	/* Notify the client with pointer focus of the frame event. */
	wlr_seat_pointer_notify_frame(seat);
}


void
cursorwarptohint(void)
{
	Client *c = NULL;
	double sx = active_constraint->current.cursor_hint.x;
	double sy = active_constraint->current.cursor_hint.y;

	toplevel_from_wlr_surface(active_constraint->surface, &c, NULL);
	if (c && active_constraint->current.cursor_hint.enabled) {
		wlr_cursor_warp(cursor, NULL, sx + c->geom.x + c->bw, sy + c->geom.y + c->bw);
		wlr_seat_pointer_warp(active_constraint->seat, sx, sy);
	}
}


void
destroydragicon(struct wl_listener *listener, void *data)
{
	/* Focus enter isn't sent during drag, so refocus the focused node. */
	focusclient(focustop(selmon), 1);
	motionnotify(0, NULL, 0, 0, 0, 0);
	wl_list_remove(&listener->link);
	free(listener);
}



void
inputdevice(struct wl_listener *listener, void *data)
{
	/* This event is raised by the backend when a new input device becomes
	 * available. */
	struct wlr_input_device *device = data;
	uint32_t caps;

	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		createkeyboard(wlr_keyboard_from_input_device(device));
		break;
	case WLR_INPUT_DEVICE_POINTER:
		createpointer(wlr_pointer_from_input_device(device));
		break;
	default:
		/* TODO handle other input device types */
		break;
	}

	/* We need to let the wlr_seat know what our capabilities are, which is
	 * communiciated to the client. In dwl we always have a cursor, even if
	 * there are no pointer devices, so we always include that capability. */
	/* TODO do we actually require a cursor? */
	caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&kb_group->wlr_group->devices))
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	wlr_seat_set_capabilities(seat, caps);
}


int
keybinding(uint32_t mods, xkb_keysym_t sym, uint32_t keycode)
{
	const char *active_mode = cfg.key_mode[0] ? cfg.key_mode : "default";

	/* Later bindings replace earlier bindings for the same combo. A keycode
	 * binding matches the physical key; a keysym binding matches the symbol
	 * produced by the active layout. */
	for (int i = cfg.nkeybinds - 1; i >= 0; i--) {
		const CfgKeybind *k = &cfg.keybinds[i];
		const char *bind_mode = k->mode[0] ? k->mode : "default";

		if (strcmp(bind_mode, active_mode) != 0
				&& strcmp(bind_mode, "*") != 0)
			continue;
		if (CLEANMASK(mods) != CLEANMASK(k->mods))
			continue;
		if (k->keycode) {
			if (keycode != k->keycode)
				continue;
		} else if (k->key == XKB_KEY_NoSymbol
				|| xkb_keysym_to_lower(sym) != xkb_keysym_to_lower(k->key)) {
			continue;
		}
		if (k->lua_ref != LUA_NOREF) {
			lua_rawgeti(g_L, LUA_REGISTRYINDEX, k->lua_ref);
			if (lua_pcall(g_L, 0, 0, 0) != LUA_OK) {
				fprintf(stderr, "monograph: lua keybind error: %s\n",
				        lua_tostring(g_L, -1));
				lua_pop(g_L, 1);
			}
		} else {
			dispatch_action(k->command->action, k->command->args, k->command->nargs);
		}
		return 1;
	}
	return 0;
}


/* Match the binding by physical key, checking the same key across every
 * layout and the first two levels (base and shifted). This keeps bindings
 * such as logo+a working when the active layout is not English. */
static int
keybinding_layout_independent(uint32_t mods, struct wlr_keyboard *keyboard,
		xkb_keycode_t keycode)
{
	struct xkb_keymap *keymap = xkb_state_get_keymap(keyboard->xkb_state);
	xkb_layout_index_t nlayouts =
			xkb_keymap_num_layouts_for_key(keymap, keycode);

	/* Keycode bindings work even when the key produces no keysym. */
	if (keybinding(mods, XKB_KEY_NoSymbol, keycode))
		return 1;
	for (xkb_layout_index_t layout = 0; layout < nlayouts; layout++) {
		xkb_level_index_t nlevels =
				xkb_keymap_num_levels_for_key(keymap, keycode, layout);

		if (nlevels > 2)
			nlevels = 2;
		for (xkb_level_index_t level = 0; level < nlevels; level++) {
			const xkb_keysym_t *syms;
			int nsyms = xkb_keymap_key_get_syms_by_level(keymap,
					keycode, layout, level, &syms);

			for (int i = 0; i < nsyms; i++)
				if (keybinding(mods, syms[i], keycode))
					return 1;
		}
	}
	return 0;
}


void
keypress(struct wl_listener *listener, void *data)
{
	int i;
	/* This event is raised when a key is pressed or released. */
	KeyboardGroup *group = wl_container_of(listener, group, key);
	struct wlr_keyboard_key_event *event = data;

	/* Translate libinput keycode -> xkbcommon */
	uint32_t keycode = event->keycode + 8;
	/* Get a list of keysyms based on the keymap for this keyboard */
	const xkb_keysym_t *syms;
	int nsyms = xkb_state_key_get_syms(
			group->wlr_group->keyboard.xkb_state, keycode, &syms);

	/*
	 * Also get the base-level (unshifted) keysyms for this key
	 * This is necessary for binds like { mods={"logo","shift"}, key="1" }:
	 * when Shift is held, xkb_state_key_get_syms returns "exclam" (0x21),
	 * not "1" (0x31), so the config match would silently fail
	 * Querying level 0 of the active layout gives it the unshifted sym
	 * regardless of modifier state, which matches what the user wrote in
	 * the config
	 */
	const xkb_keysym_t *base_syms;
	int base_nsyms = xkb_keymap_key_get_syms_by_level(
			xkb_state_get_keymap(group->wlr_group->keyboard.xkb_state),
			keycode,
			xkb_state_key_get_layout(
				group->wlr_group->keyboard.xkb_state, keycode),
			0, /* level 0 = unshifted */
			&base_syms);

	int handled = 0;
	uint32_t mods = wlr_keyboard_get_modifiers(&group->wlr_group->keyboard);

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	if (session && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		for (i = 0; i < nsyms; i++) {
			if (syms[i] >= XKB_KEY_XF86Switch_VT_1 &&
					syms[i] <= XKB_KEY_XF86Switch_VT_12) {
				wlr_session_change_vt(session,
						syms[i] - XKB_KEY_XF86Switch_VT_1 + 1);
				return;
			}
		}
		for (i = 0; i < base_nsyms; i++) {
			if (base_syms[i] >= XKB_KEY_XF86Switch_VT_1 &&
					base_syms[i] <= XKB_KEY_XF86Switch_VT_12) {
				wlr_session_change_vt(session,
						base_syms[i] - XKB_KEY_XF86Switch_VT_1 + 1);
				return;
			}
		}
	}

	 /* Try state-aware syms first, then base syms (catches shifted digit
	  * binds), then the physical key in every layout so bindings keep
	  * working while a non-English layout is active. */
	if (!locked && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		for (i = 0; i < nsyms && !handled; i++)
			handled = keybinding(mods, syms[i], keycode);
		if (!handled) {
			for (i = 0; i < base_nsyms && !handled; i++)
				handled = keybinding(mods, base_syms[i], keycode);
		}
		if (!handled)
			handled = keybinding_layout_independent(mods,
					&group->wlr_group->keyboard, keycode);
	}

	if (key_mode_changed) {
		/* The bind that switched modes must not repeat into the new mode. */
		group->nsyms = 0;
		wl_event_source_timer_update(group->key_repeat_source, 0);
		key_mode_changed = 0;
	} else if (handled && group->wlr_group->keyboard.repeat_info.delay > 0) {
		int repeat_nsyms = MIN(base_nsyms, KEYBOARD_MAX_KEYSYMS);

		group->mods = mods;
		if (repeat_nsyms > 0)
			memcpy(group->keysyms, base_syms,
					sizeof(group->keysyms[0]) * repeat_nsyms);
		group->keycode = keycode;
		group->nsyms = repeat_nsyms;
		wl_event_source_timer_update(group->key_repeat_source,
				group->wlr_group->keyboard.repeat_info.delay);
	} else {
		group->nsyms = 0;
		wl_event_source_timer_update(group->key_repeat_source, 0);
	}

	if (handled)
		return;

	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	/* Pass unhandled keycodes along to the client. */
	wlr_seat_keyboard_notify_key(seat, event->time_msec,
			event->keycode, event->state);
}


void
keypressmod(struct wl_listener *listener, void *data)
{
	/* This event is raised when a modifier key, such as shift or alt, is
	 * pressed. We simply communicate this to the client. */
	KeyboardGroup *group = wl_container_of(listener, group, modifiers);

	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	/* Send modifiers to the client. */
	wlr_seat_keyboard_notify_modifiers(seat,
			&group->wlr_group->keyboard.modifiers);
}


int
keyrepeat(void *data)
{
	KeyboardGroup *group = data;
	int handled = 0;
	if (locked) {
		group->nsyms = 0;
		return 0;
	}
	if (!group->nsyms || group->wlr_group->keyboard.repeat_info.rate <= 0)
		return 0;

	wl_event_source_timer_update(group->key_repeat_source,
			1000 / group->wlr_group->keyboard.repeat_info.rate);

	for (int i = 0; i < group->nsyms && !handled; i++)
		handled = keybinding(group->mods, group->keysyms[i], group->keycode);
	if (!handled)
		keybinding_layout_independent(group->mods,
				&group->wlr_group->keyboard, group->keycode);

	return 0;
}



/* Pick the edges/corner being dragged: near a border, resize that edge;
 * anywhere else, use the nearest corner. */
static uint32_t
resize_edges_at(Client *c, double x, double y)
{
	int margin = MIN(24, MIN(c->geom.width / 4, c->geom.height / 4));
	uint32_t edges = 0;

	if (margin < 1)
		margin = 1;
	if (x < c->geom.x + margin)
		edges |= WLR_EDGE_LEFT;
	else if (x >= c->geom.x + c->geom.width - margin)
		edges |= WLR_EDGE_RIGHT;
	if (y < c->geom.y + margin)
		edges |= WLR_EDGE_TOP;
	else if (y >= c->geom.y + c->geom.height - margin)
		edges |= WLR_EDGE_BOTTOM;
	if (!edges) {
		edges = x < c->geom.x + c->geom.width / 2.0
				? WLR_EDGE_LEFT : WLR_EDGE_RIGHT;
		edges |= y < c->geom.y + c->geom.height / 2.0
				? WLR_EDGE_TOP : WLR_EDGE_BOTTOM;
	}
	return edges;
}


static const char *
resize_cursor_name(uint32_t edges)
{
	switch (edges & (WLR_EDGE_LEFT | WLR_EDGE_RIGHT
			| WLR_EDGE_TOP | WLR_EDGE_BOTTOM)) {
	case WLR_EDGE_LEFT | WLR_EDGE_TOP: return "nw-resize";
	case WLR_EDGE_RIGHT | WLR_EDGE_TOP: return "ne-resize";
	case WLR_EDGE_LEFT | WLR_EDGE_BOTTOM: return "sw-resize";
	case WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM: return "se-resize";
	case WLR_EDGE_LEFT: return "w-resize";
	case WLR_EDGE_RIGHT: return "e-resize";
	case WLR_EDGE_TOP: return "n-resize";
	case WLR_EDGE_BOTTOM: return "s-resize";
	default: return "se-resize";
	}
}


/* Keep the edges opposite the dragged ones fixed while the dragged edges
 * follow the pointer delta from the start of the resize. */
static struct wlr_box
resize_box(Client *c, uint32_t edges, struct wlr_box orig, int dx, int dy,
		int preserve_ratio)
{
	int min_size = 1 + 2 * (int)c->bw;
	int x = orig.x, y = orig.y, w = orig.width, h = orig.height;

	if (edges & WLR_EDGE_LEFT) {
		x += dx;
		w -= dx;
	} else if (edges & WLR_EDGE_RIGHT) {
		w += dx;
	}
	if (edges & WLR_EDGE_TOP) {
		y += dy;
		h -= dy;
	} else if (edges & WLR_EDGE_BOTTOM) {
		h += dy;
	}
	if (preserve_ratio && orig.width > 0 && orig.height > 0) {
		double sx = (double)w / orig.width;
		double sy = (double)h / orig.height;
		double scale = MAX(sx, sy);
		int pw = MAX(1, (int)round(orig.width * scale));
		int ph = MAX(1, (int)round(orig.height * scale));

		if (edges & WLR_EDGE_LEFT)
			x = orig.x + orig.width - pw;
		else if (edges & WLR_EDGE_RIGHT)
			x = orig.x;
		else
			x = orig.x + (orig.width - pw) / 2;
		if (edges & WLR_EDGE_TOP)
			y = orig.y + orig.height - ph;
		else if (edges & WLR_EDGE_BOTTOM)
			y = orig.y;
		else
			y = orig.y + (orig.height - ph) / 2;
		w = pw;
		h = ph;
	}
	if (w < min_size) {
		if (edges & WLR_EDGE_LEFT)
			x = orig.x + orig.width - min_size;
		w = min_size;
	}
	if (h < min_size) {
		if (edges & WLR_EDGE_TOP)
			y = orig.y + orig.height - min_size;
		h = min_size;
	}
	return (struct wlr_box){x, y, w, h};
}


void
motionabsolute(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits an _absolute_
	 * motion event, from 0..1 on each axis. This happens, for example, when
	 * wlroots is running under a Wayland window rather than KMS+DRM, and you
	 * move the mouse over the window. You could enter the window from any edge,
	 * so we have to warp the mouse there. Also, some hardware emits these events. */
	struct wlr_pointer_motion_absolute_event *event = data;
	double lx, ly, dx, dy;

	if (!event->time_msec) /* this is 0 with virtual pointers */
		wlr_cursor_warp_absolute(cursor, &event->pointer->base, event->x, event->y);

	wlr_cursor_absolute_to_layout_coords(cursor, &event->pointer->base, event->x, event->y, &lx, &ly);
	dx = lx - cursor->x;
	dy = ly - cursor->y;
	motionnotify(event->time_msec, &event->pointer->base, dx, dy, dx, dy);
}


void
motionnotify(uint32_t time, struct wlr_input_device *device, double dx, double dy,
		double dx_unaccel, double dy_unaccel)
{
	double sx = 0, sy = 0, sx_confined, sy_confined;
	Client *c = NULL, *w = NULL;
	LayerSurface *l = NULL;
	struct wlr_surface *surface = NULL;

	/* Find the client under the pointer and send the event along. */
	xytonode(cursor->x, cursor->y, &surface, &c, NULL, &sx, &sy);

	if (cursor_mode == CurPressed && !seat->drag
			&& surface != seat->pointer_state.focused_surface
			&& toplevel_from_wlr_surface(seat->pointer_state.focused_surface, &w, &l) >= 0) {
		c = w;
		surface = seat->pointer_state.focused_surface;
		if (w && canvas_active(w)) {
			sx = (cursor->x - w->scene->node.x) / w->mon->zoom - w->bw;
			sy = (cursor->y - w->scene->node.y) / w->mon->zoom - w->bw;
		} else {
			sx = cursor->x - (l ? l->scene->node.x : w->geom.x);
			sy = cursor->y - (l ? l->scene->node.y : w->geom.y);
		}
	}

	/* time is 0 in internal calls meant to restore pointer focus. */
	if (time) {
		wlr_relative_pointer_manager_v1_send_relative_motion(
				relative_pointer_mgr, seat, (uint64_t)time * 1000,
				dx, dy, dx_unaccel, dy_unaccel);

		cursorconstrain(wlr_pointer_constraints_v1_constraint_for_surface(
				pointer_constraints, seat->pointer_state.focused_surface, seat));

		if (active_constraint && cursor_mode != CurResize && cursor_mode != CurMove) {
			toplevel_from_wlr_surface(active_constraint->surface, &c, NULL);
			if (c && active_constraint->surface == seat->pointer_state.focused_surface) {
				sx = cursor->x - c->geom.x - c->bw;
				sy = cursor->y - c->geom.y - c->bw;
				if (wlr_region_confine(&active_constraint->region, sx, sy,
						sx + dx, sy + dy, &sx_confined, &sy_confined)) {
					dx = sx_confined - sx;
					dy = sy_confined - sy;
				}

				if (active_constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED)
					return;
			}
		}

		wlr_cursor_move(cursor, device, dx, dy);
		wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

		if (cfg.sloppyfocus)
			selmon = xytomon(cursor->x, cursor->y);
	}

	/* Update drag icon's position */
	wlr_scene_node_set_position(&drag_icon->node, (int)round(cursor->x), (int)round(cursor->y));

	/* If we are currently grabbing the mouse, handle and return */
	switch (cursor_mode) {
	case CurMove:
		if (canvas_active(grabc)) {
			grabc->world_x = grabc->mon->m.x + grabc->mon->canvas_x
					+ ((int)round(cursor->x) - grabcx - grabc->mon->m.x)
					/ grabc->mon->zoom;
			grabc->world_y = grabc->mon->m.y + grabc->mon->canvas_y
					+ ((int)round(cursor->y) - grabcy - grabc->mon->m.y)
					/ grabc->mon->zoom;
			canvas_layout(grabc->mon);
			return;
		}
		/* Move the grabbed client to the new position. */
		resize(grabc, (struct wlr_box){.x = (int)round(cursor->x) - grabcx, .y = (int)round(cursor->y) - grabcy,
			.width = grabc->geom.width, .height = grabc->geom.height}, 1);
		if (grabc->mon && (grabc->mon->canvas_tags & grabc->mon->tagset[grabc->mon->seltags])) {
			grabc->world_x = grabc->mon->m.x + grabc->mon->canvas_x
					+ (grabc->geom.x - grabc->mon->m.x) / grabc->mon->zoom;
			grabc->world_y = grabc->mon->m.y + grabc->mon->canvas_y
					+ (grabc->geom.y - grabc->mon->m.y) / grabc->mon->zoom;
		}
		return;
	case CurResize: {
		if (canvas_active(grabc)) {
			canvas_restore(grabc);
			grabc->world_width = MAX(1.0,
					(cursor->x - grabc->mon->m.x) / grabc->mon->zoom
					+ grabc->mon->m.x + grabc->mon->canvas_x - grabc->world_x);
			grabc->world_height = MAX(1.0,
					(cursor->y - grabc->mon->m.y) / grabc->mon->zoom
					+ grabc->mon->m.y + grabc->mon->canvas_y - grabc->world_y);
			resize(grabc, (struct wlr_box){
				.x = (int)round(grabc->world_x),
				.y = (int)round(grabc->world_y),
				.width = (int)round(grabc->world_width),
				.height = (int)round(grabc->world_height),
			}, 1);
			canvas_layout(grabc->mon);
			return;
		}
		int dx = (int)round(cursor->x) - grabcx;
		int dy = (int)round(cursor->y) - grabcy;

		resize(grabc, resize_box(grabc, resize_edges, resize_orig, dx, dy,
				resize_preserve_ratio), 1);
		if (grabc->mon && (grabc->mon->canvas_tags & grabc->mon->tagset[grabc->mon->seltags])) {
			grabc->world_width = grabc->geom.width / grabc->mon->zoom;
			grabc->world_height = grabc->geom.height / grabc->mon->zoom;
		}
		return;
	}
	case CurTileResize: {
		int dx = (int)round(cursor->x) - tile_resize_x;
		int dy = (int)round(cursor->y) - tile_resize_y;
		int amount_x = (tile_resize_edges & WLR_EDGE_RIGHT) ? dx : -dx;
		int amount_y = (tile_resize_edges & WLR_EDGE_BOTTOM) ? dy : -dy;

		if (amount_x && (tile_resize_edges & RESIZE_AXIS_HORIZONTAL))
			resize_tiled_client(grabc,
					tile_resize_edges & RESIZE_AXIS_HORIZONTAL,
					amount_x, ResizeUnitPx);
		if (amount_y && (tile_resize_edges & RESIZE_AXIS_VERTICAL))
			resize_tiled_client(grabc,
					tile_resize_edges & RESIZE_AXIS_VERTICAL,
					amount_y, ResizeUnitPx);
		tile_resize_x = (int)round(cursor->x);
		tile_resize_y = (int)round(cursor->y);
		return;
	}
	case CurTileDrag: {
		resize(grabc, (struct wlr_box){
			.x = (int)round(cursor->x) - grabcx,
			.y = (int)round(cursor->y) - grabcy,
			.width = tiledrag_orig_geom.width,
			.height = tiledrag_orig_geom.height,
		}, 1);

		/* tiled_client_at, not xytonode: grabc is on LyrFloat now and
		 * covers whatever's under the cursor, so a scene hit-test would
		 * just find grabc itself and stop. */
		Client *target = tiled_client_at(cursor->x, cursor->y, grabc);

		if (target) {
			preselect_target = target;
			preselect_edge = edge_at_point(target->geom, cursor->x, cursor->y);
		} else {
			preselect_target = NULL;
			preselect_edge = EDGE_NONE;
		}

		if (preselect_target && preselect_edge != EDGE_NONE
				&& preselect_indicator) {
			struct wlr_box ind = preselect_indicator_box(preselect_target->geom, preselect_edge);
			wlr_scene_node_set_position(&preselect_indicator->node, ind.x, ind.y);
			wlr_scene_rect_set_size(preselect_indicator, ind.width, ind.height);
			wlr_scene_node_set_enabled(&preselect_indicator->node, true);
		} else {
			clear_preselect();
		}
		return;
	}
	case CurCanvasPan:
		/* Pan the monitor the drag started on, even if selmon follows
		 * the cursor onto another output */
		panmon->canvas_x = panmon->pan_start_ox
				- (cursor->x - panmon->pan_start_cx) / panmon->zoom;
		panmon->canvas_y = panmon->pan_start_oy
				- (cursor->y - panmon->pan_start_cy) / panmon->zoom;
		pan_track(panmon);
		canvas_layout(panmon);
		return;
	default:
		break;
	}

	/* If there's no client surface under the cursor, set the cursor image to a
	 * default. This is what makes the cursor image appear when you move it
	 * off of a client or over its border. */
	if (!surface && !seat->drag)
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");

	pointerfocus(c, surface, sx, sy, time);
}


void
motionrelative(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits a _relative_
	 * pointer motion event (i.e. a delta) */
	struct wlr_pointer_motion_event *event = data;
	/* The cursor doesn't move unless we tell it to. The cursor automatically
	 * handles constraining the motion to the output layout, as well as any
	 * special configuration applied for the specific input device which
	 * generated the event. You can pass NULL for the device if you want to move
	 * the cursor around without any input. */
	motionnotify(event->time_msec, &event->pointer->base, event->delta_x, event->delta_y,
			event->unaccel_dx, event->unaccel_dy);
}


void
canvaspan(const Arg *arg)
{
	(void)arg;
	/* Canvas mode is intentionally disabled. */
}


void
moveresize(const Arg *arg)
{
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	xytonode(cursor->x, cursor->y, NULL, &grabc, NULL, NULL, NULL);
	if (!grabc || client_is_unmanaged(grabc) || grabc->isfullscreen)
		return;
	if (canvas_active(grabc)) {
		setfloating(grabc, 1);
		cursor_mode = arg->ui;
		grabcx = (int)round(cursor->x) - grabc->scene->node.x;
		grabcy = (int)round(cursor->y) - grabc->scene->node.y;
		wlr_cursor_set_xcursor(cursor, cursor_mgr,
				arg->ui == CurMove ? "all-scroll" : "se-resize");
		if (arg->ui == CurResize)
			wlr_cursor_warp_closest(cursor, NULL,
					grabc->scene->node.x + (int)round(grabc->world_width * grabc->mon->zoom),
					grabc->scene->node.y + (int)round(grabc->world_height * grabc->mon->zoom));
		return;
	}

	switch (arg->ui) {
	case CurMove:
		if (!grabc->isfloating
				&& grabc->mon->lt[grabc->mon->sellt]->arrange) {
			cursor_mode = CurTileDrag;
			tiledrag_orig_geom = grabc->geom;
			grabcx = (int)round(cursor->x) - grabc->geom.x;
			grabcy = (int)round(cursor->y) - grabc->geom.y;
			wlr_scene_node_reparent(&grabc->scene->node, layers[LyrFloat]);
			wlr_cursor_set_xcursor(cursor, cursor_mgr, "grabbing");
			return;
		}
		break;
	case CurResize: {
		/* Resizing a tiled client adjusts dwindle split ratios instead
		 * of floating it. Only axes with a resizeable sibling start the
		 * operation. */
		Monitor *m;
		DwindleNode *root, *leaf;
		uint32_t edges;
		int index;

		if (grabc->isfloating
				|| grabc->mon->lt[grabc->mon->sellt]->arrange != dwindle)
			break;

		m = grabc->mon;
		root = m->dwindle_root[current_tag_idx(m)];
		leaf = root ? dwindle_find_leaf(root, grabc) : NULL;
		if (!leaf)
			return;

		edges = resize_edges_at(grabc, cursor->x, cursor->y);
		if ((edges & RESIZE_AXIS_HORIZONTAL)
				&& !dwindle_resize_parent(leaf,
						edges & RESIZE_AXIS_HORIZONTAL, &index))
			edges &= ~RESIZE_AXIS_HORIZONTAL;
		if ((edges & RESIZE_AXIS_VERTICAL)
				&& !dwindle_resize_parent(leaf,
						edges & RESIZE_AXIS_VERTICAL, &index))
			edges &= ~RESIZE_AXIS_VERTICAL;
		if (!edges)
			return;

		tile_resize_edges = edges;
		tile_resize_x = (int)round(cursor->x);
		tile_resize_y = (int)round(cursor->y);
		cursor_mode = CurTileResize;
		wlr_cursor_set_xcursor(cursor, cursor_mgr,
				resize_cursor_name(edges));
		return;
	}
	default:
		break;
	}

	/* Float the window and tell motionnotify to grab it */
	setfloating(grabc, 1);
	switch (cursor_mode = arg->ui) {
	case CurMove:
		grabcx = (int)round(cursor->x) - grabc->geom.x;
		grabcy = (int)round(cursor->y) - grabc->geom.y;
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "all-scroll");
		break;
	case CurResize: {
		struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);

		resize_preserve_ratio = keyboard &&
				(wlr_keyboard_get_modifiers(keyboard) & WLR_MODIFIER_SHIFT);
		resize_edges = resize_edges_at(grabc, cursor->x, cursor->y);
		resize_orig = grabc->geom;
		grabcx = (int)round(cursor->x);
		grabcy = (int)round(cursor->y);
		wlr_cursor_set_xcursor(cursor, cursor_mgr,
				resize_cursor_name(resize_edges));
		break;
	}
	}
}


void
pointerfocus(Client *c, struct wlr_surface *surface, double sx, double sy,
		uint32_t time)
{
	struct timespec now;

	if (surface != seat->pointer_state.focused_surface &&
			cfg.sloppyfocus && time && c && !client_is_unmanaged(c))
		focusclient(c, 0);

	/* If surface is NULL, clear pointer focus */
	if (!surface) {
		wlr_seat_pointer_notify_clear_focus(seat);
		cursorconstrain(NULL);
		return;
	}

	if (!time) {
		clock_gettime(CLOCK_MONOTONIC, &now);
		time = now.tv_sec * 1000 + now.tv_nsec / 1000000;
	}

	/* Let the client know that the mouse cursor has entered one
	 * of its surfaces, and make keyboard focus follow if desired.
	 * wlroots makes this a no-op if surface is already focused */
	wlr_seat_pointer_notify_enter(seat, surface, sx, sy);
	wlr_seat_pointer_notify_motion(seat, time, sx, sy);
	cursorconstrain(wlr_pointer_constraints_v1_constraint_for_surface(
			pointer_constraints, surface, seat));
}


void
requeststartdrag(struct wl_listener *listener, void *data)
{
	struct wlr_seat_request_start_drag_event *event = data;

	if (wlr_seat_validate_pointer_grab_serial(seat, event->origin,
			event->serial))
		wlr_seat_start_pointer_drag(seat, event->drag, event->serial);
	else
		wlr_data_source_destroy(event->drag->source);
}


void
setcursor(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client provides a cursor image */
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	/* If we're "grabbing" the cursor, don't use the client's image, we will
	 * restore it after "grabbing" sending a leave event, followed by a enter
	 * event, which will result in the client requesting set the cursor surface */
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	/* This can be sent by any client, so we check to make sure this one
	 * actually has pointer focus first. If so, we can tell the cursor to
	 * use the provided surface as the cursor image. It will set the
	 * hardware cursor on the output that it's currently on and continue to
	 * do so as the cursor moves between outputs. */
	if (event->seat_client == seat->pointer_state.focused_client)
		wlr_cursor_set_surface(cursor, event->surface,
				event->hotspot_x, event->hotspot_y);
}


void
setcursorshape(struct wl_listener *listener, void *data)
{
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	/* This can be sent by any client, so we check to make sure this one
	 * actually has pointer focus first. If so, we can tell the cursor to
	 * use the provided cursor shape. */
	if (event->seat_client == seat->pointer_state.focused_client)
		wlr_cursor_set_xcursor(cursor, cursor_mgr,
				wlr_cursor_shape_v1_name(event->shape));
}


void
startdrag(struct wl_listener *listener, void *data)
{
	struct wlr_drag *drag = data;
	if (!drag->icon)
		return;

	drag->icon->data = &wlr_scene_drag_icon_create(drag_icon, drag->icon)->node;
	LISTEN_STATIC(&drag->icon->events.destroy, destroydragicon);
}


void
virtualkeyboard(struct wl_listener *listener, void *data)
{
	struct wlr_virtual_keyboard_v1 *kb = data;
	/* virtual keyboards shouldn't share keyboard group */
	KeyboardGroup *group = createkeyboardgroup();
	/* Set the keymap to match the group keymap */
	wlr_keyboard_set_keymap(&kb->keyboard, group->wlr_group->keyboard.keymap);
	LISTEN(&kb->keyboard.base.events.destroy, &group->destroy, destroykeyboardgroup);

	/* Add the new keyboard to the group */
	wlr_keyboard_group_add_keyboard(group->wlr_group, &kb->keyboard);
}


void
virtualpointer(struct wl_listener *listener, void *data)
{
	struct wlr_virtual_pointer_v1_new_pointer_event *event = data;
	struct wlr_input_device *device = &event->new_pointer->pointer.base;

	wlr_cursor_attach_input_device(cursor, device);
	if (event->suggested_output)
		wlr_cursor_map_input_to_output(cursor, device, event->suggested_output);
}



void
destroypointer(struct wl_listener *listener, void *data)
{
	Pointer *p = wl_container_of(listener, p, destroy);
	wl_list_remove(&p->destroy.link);
	wl_list_remove(&p->link);
	free(p);
}


void
destroypointerconstraint(struct wl_listener *listener, void *data)
{
	PointerConstraint *pointer_constraint = wl_container_of(listener, pointer_constraint, destroy);

	if (active_constraint == pointer_constraint->constraint) {
		cursorwarptohint();
		active_constraint = NULL;
	}

	wl_list_remove(&pointer_constraint->destroy.link);
	free(pointer_constraint);
}


void
destroykeyboardgroup(struct wl_listener *listener, void *data)
{
	KeyboardGroup *group = wl_container_of(listener, group, destroy);
	wl_event_source_remove(group->key_repeat_source);
	wl_list_remove(&group->link);
	wl_list_remove(&group->key.link);
	wl_list_remove(&group->modifiers.link);
	wl_list_remove(&group->destroy.link);
	wlr_keyboard_group_destroy(group->wlr_group);
	free(group);
}


void
setpsel(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client wants to set the selection,
	 * usually when the user copies something. wlroots allows compositors to
	 * ignore such requests if they so choose, but in dwl we always honor them
	 */
	struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(seat, event->source, event->serial);
}


void
setsel(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client wants to set the selection,
	 * usually when the user copies something. wlroots allows compositors to
	 * ignore such requests if they so choose, but in dwl we always honor them
	 */
	struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(seat, event->source, event->serial);
}


void
xytonode(double x, double y, struct wlr_surface **psurface,
		Client **pc, LayerSurface **pl, double *nx, double *ny)
{
	struct wlr_scene_node *node, *pnode;
	struct wlr_surface *surface = NULL;
	Client *c = NULL;
	LayerSurface *l = NULL;
	int layer;

	for (layer = NUM_LAYERS - 1; !surface && !c && !l && layer >= 0; layer--) {
		if (!(node = wlr_scene_node_at(&layers[layer]->node, x, y, nx, ny)))
			continue;

		if (node->type == WLR_SCENE_NODE_BUFFER) {
			/* Not every buffer is a surface, e.g. closing snapshots */
			struct wlr_scene_surface *scene_surface = wlr_scene_surface_try_from_buffer(
					wlr_scene_buffer_from_node(node));
			surface = scene_surface ? scene_surface->surface : NULL;
		}
		/* Walk the tree to find a node that knows the client */
		for (pnode = node; pnode; pnode = pnode->parent ? &pnode->parent->node : NULL) {
			if (pnode->data) {
				c = pnode->data;
				break;
			}
		}
		if (c && c->type == LayerShell) {
			c = NULL;
			l = pnode->data;
		} else if (c && c->leaving) {
			c = NULL;
			surface = NULL;
		}
	}

	if (psurface) *psurface = surface;
	if (pc) *pc = c;
	if (pl) *pl = l;
}
