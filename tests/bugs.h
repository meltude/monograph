/* Correctness regressions using the animation suite's CPU scene fixture. */
#include "../build/monoctl/dwl-ipc-unstable-v2-protocol.h"

/* A valid second layout for the layout-toggle test. It has no arrange
 * function, so arrange() leaves client geometry alone. */
static const Layout alternate_layout = { "[F]", NULL };

static void bug_window_state(void)
{
	Fixture f, g;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	f.c.isfloating = 1;
	f.c.geom = (struct wlr_box){2100, 200, 400, 300};
	f.c.bounds = f.c.geom;
	struct wlr_box normal = f.c.geom;
	setfullscreen(&f.c, 1);
	setfullscreen(&f.c, 1);
	assert(wlr_box_equal(&normal, &f.c.prev));
	setfullscreen(&f.c, 0);
	assert(wlr_box_equal(&normal, &f.c.geom));
	setfullscreen(&f.c, 0);
	assert(wlr_box_equal(&normal, &f.c.geom));

	f.m.w = (struct wlr_box){1940, 140, 960, 660};
	movecenter(NULL);
	assert(f.c.geom.x == 1940 + (960 - 400) / 2);
	assert(f.c.geom.y == 140 + (660 - 300) / 2);
	f.m.canvas_tags = 1;
	f.m.zoom = 0.5;
	f.m.canvas_x = 123;
	f.m.canvas_y = -90;
	f.c.world_set = f.c.incanvas = 1;
	f.c.world_x = 2100;
	f.c.world_y = 200;
	f.c.world_width = 400;
	f.c.world_height = 300;
	movecenter(NULL);
	assert(abs(f.c.rendered.x + f.c.rendered.width / 2 - (1940 + 960 / 2)) <= 1);
	assert(abs(f.c.rendered.y + f.c.rendered.height / 2 - (140 + 660 / 2)) <= 1);

	fixture_init(&g);
	g.m.lt[0] = g.m.lt[1] = &layouts[0];
	g.c.isfloating = 1;
	g.c.geom.x = 3000;
	int before = g.c.geom.x;
	locked = 1;
	selmon = &f.m;
	g.output.enabled = true;
	struct wlr_output disabled_output = {.name = "DISABLED"};
	Monitor disabled = {.wlr_output = &disabled_output};
	wl_list_insert(&mons, &disabled.link);
	closemon(&f.m);
	assert(g.c.mon == &g.m && g.c.geom.x == before);
	assert(selmon == &g.m);
	wl_list_remove(&disabled.link);
	locked = 0;
	fixture_finish(&g);
	fixture_finish(&f);
	cfg.animations.enabled = true;
}

static void bug_fullscreen_monitor_move(void)
{
	Fixture f, g;
	fixture_init(&f);
	fixture_init(&g);
	f.m.lt[0] = f.m.lt[1] = g.m.lt[0] = g.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	f.c.isfloating = 1;
	f.c.geom = (struct wlr_box){2100, 200, 400, 300};
	f.c.bounds = f.c.geom;
	setfullscreen(&f.c, 1);
	locked = 1;
	setmon(&f.c, &g.m, 1);
	locked = 0;
	assert(f.c.prev.width == 400 && f.c.prev.height == 300);
	setfullscreen(&f.c, 0);
	assert(f.c.geom.width == 400 && f.c.geom.height == 300);
	fixture_finish(&g);
	fixture_finish(&f);
	cfg.animations.enabled = true;
}

static void bug_actions_and_status(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	Client urgent = {.mon = &f.m, .tags = 1, .isurgent = 1};
	wl_list_insert(clients.prev, &urgent.link);
	status_collect(&f.m, &f.m.status);
	assert(get_tag_status(1, &f.m) == 2);
	wl_list_remove(&urgent.link);
	status_collect(&f.m, &f.m.status);
	assert(get_tag_status(1, &f.m) == 1);
	status_collect(&f.m, &f.m.status);
	assert(get_tag_status(2, &f.m) == 0);

	cfg.input.repeat_rate = 40;
	cfg.input.repeat_delay = 250;
	strcpy(cfg.input.xkb_layout, "us,ru");
	kb_group = createkeyboardgroup();
	wl_list_init(&kb_group->destroy.link);
	const xkb_keysym_t sym = XKB_KEY_a;
	kb_group->nsyms = 1;
	kb_group->keysyms[0] = sym;
	cfg.nkeybinds = 1;
	CfgCommand command = {.action = "togglegaps"};
	CfgKeybind binding = {.key = sym, .lua_ref = LUA_NOREF, .command = &command};
	cfg.keybinds = &binding;
	locked = 1;
	int gaps = f.m.gaps;
	keyrepeat(kb_group);
	assert(f.m.gaps == gaps && kb_group->nsyms == 0);
	locked = 0;
	/* The physical A key must match logo-less "a" even though the keymap
	 * also contains a non-English layout. */
	struct xkb_keymap *keymap = xkb_state_get_keymap(
			kb_group->wlr_group->keyboard.xkb_state);
	xkb_keycode_t a_key = xkb_keymap_key_by_name(keymap, "AC01");
	assert(a_key != XKB_KEYCODE_INVALID);
	gaps = f.m.gaps;
	assert(keybinding_layout_independent(0,
			&kb_group->wlr_group->keyboard, a_key));
	assert(f.m.gaps != gaps);
	/* An explicit keycode binding ignores the layout entirely. */
	binding.key = XKB_KEY_NoSymbol;
	binding.keycode = (uint32_t)a_key;
	gaps = f.m.gaps;
	assert(keybinding(0, XKB_KEY_NoSymbol, a_key));
	assert(f.m.gaps != gaps);
	assert(!keybinding(0, XKB_KEY_NoSymbol, a_key + 1));
	binding.keycode = 0;
	binding.key = sym;
	/* Bindings only match inside their own modal mode. */
	strcpy(binding.mode, "resize");
	strcpy(cfg.key_mode, "resize");
	gaps = f.m.gaps;
	assert(keybinding(0, sym, 0));
	assert(f.m.gaps != gaps);
	strcpy(cfg.key_mode, "default");
	assert(!keybinding(0, sym, 0));
	strcpy(binding.mode, "default");
	char mode_args[CFG_MAX_ARGS][CFG_MAX_STRLEN] = {{0}};
	strcpy(mode_args[0], "resize");
	dispatch_action("mode", mode_args, 1);
	assert(!strcmp(cfg.key_mode, "resize"));
	strcpy(mode_args[0], "default");
	dispatch_action("mode", mode_args, 1);
	assert(!strcmp(cfg.key_mode, "default"));
	key_mode_changed = 0;
	cfg.nkeybinds = 0;
	cfg.keybinds = NULL;

	wl_list_init(&pointers);
	cfg.appearance.inner_border_px = cfg.appearance.outer_border_px = 2;
	Config *fresh = malloc(sizeof(*fresh));
	assert(fresh);
	*fresh = cfg;
	fresh->log_level = WLR_DEBUG;
	on_config_reload(fresh, NULL);
	assert(wlr_log_get_verbosity() == WLR_DEBUG);
	wlr_log_init(WLR_ERROR, NULL);
	free(fresh);
	destroykeyboardgroup(&kb_group->destroy, NULL);
	kb_group = NULL;

	/* No argument toggles the two remembered layouts. */
	f.m.lt[0] = &layouts[0];
	f.m.lt[1] = &alternate_layout;
	f.m.sellt = 0;
	f.c.isfloating = 1;
	dispatch_action("setlayout", NULL, 0);
	assert(f.m.lt[f.m.sellt] == &alternate_layout);
	dispatch_action("setlayout", NULL, 0);
	assert(f.m.lt[f.m.sellt] == &layouts[0]);
	fixture_finish(&f);
}

static void bug_dwindle_depth(void)
{
	Fixture f;
	fixture_init(&f);
	cfg.animations.enabled = false;
	enum { N = 600 };
	Client *extra = calloc(N, sizeof(*extra));
	assert(extra);
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	for (int i = 0; i < N; i++) {
		extra[i].mon = &f.m;
		extra[i].tags = 1;
		extra[i].surface.xdg = &f.xdg;
		wl_list_insert(&clients, &extra[i].link);
		dwindle_insert(root, &extra[i], &f.c, NULL);
	}
	dwindle(&f.m);
	/* Pruning more than the old 512-entry stale limit must also finish. */
	for (int i = 0; i < N; i++)
		extra[i].isfloating = 1;
	dwindle(&f.m);
	assert(*root && (*root)->kind == DWINDLE_LEAF && (*root)->client == &f.c);
	for (int i = 0; i < N; i++)
		wl_list_remove(&extra[i].link);
	free(extra);
	dwindle_free_tree(*root);
	*root = NULL;
	fixture_finish(&f);
	cfg.animations.enabled = true;
}

static void bug_tiled_resize(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;

	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	f.c.scene->node.data = &f.c;
	f.c.scene_surface->node.data = &f.c;
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	(*root)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*root, 0);

	/* The focused client is the left child, so drag its right edge. */
	cursor->x = f.c.geom.x + f.c.geom.width - 5;
	cursor->y = f.c.geom.y + f.c.geom.height / 2;
	cursor_mode = CurNormal;
	moveresize(&(Arg){.ui = CurResize});

	/* Resizing a tiled client changes the split, never floats the client. */
	assert(!f.c.isfloating);
	assert(cursor_mode == CurTileResize);
	assert(tile_resize_edges == WLR_EDGE_RIGHT);
	float before = (*root)->split_ratio;
	cursor->x += 500;
	motionnotify(0, NULL, 0, 0, 0, 0);
	assert((*root)->split_ratio > before);

	cursor_mode = CurNormal;
	grabc = NULL;
	tile_resize_edges = 0;
	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
}

static void bug_resize_commands(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	(*root)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*root, 0);

	char args[CFG_MAX_ARGS][CFG_MAX_STRLEN] = {{0}};
	float before = (*root)->split_ratio;
	strcpy(args[0], "grow");
	strcpy(args[1], "width");
	strcpy(args[2], "10");
	strcpy(args[3], "ppt");
	dispatch_action("resize", args, 4);
	assert((*root)->split_ratio > before);

	before = (*root)->split_ratio;
	strcpy(args[0], "shrink");
	dispatch_action("resize", args, 4);
	assert((*root)->split_ratio < before);

	/* The focused client is the left child, so it has no left sibling. */
	before = (*root)->split_ratio;
	strcpy(args[0], "grow");
	strcpy(args[1], "left");
	dispatch_action("resize", args, 4);
	assert((*root)->split_ratio == before);

	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);

	Fixture g;
	fixture_init(&g);
	struct wlr_box saved_sgeom = sgeom;
	sgeom = (struct wlr_box){0, 0, 4000, 3000};
	g.m.lt[0] = g.m.lt[1] = &layouts[0];
	g.c.isfloating = 1;
	g.c.geom = (struct wlr_box){100, 100, 400, 300};
	int width = g.c.geom.width;
	int x = g.c.geom.x;

	strcpy(args[0], "grow");
	strcpy(args[1], "width");
	strcpy(args[2], "20");
	strcpy(args[3], "px");
	dispatch_action("resize", args, 4);
	assert(g.c.geom.width == width + 20);
	assert(g.c.geom.x == x - 10);

	strcpy(args[0], "set");
	strcpy(args[1], "width");
	strcpy(args[2], "800");
	strcpy(args[3], "px");
	dispatch_action("resize", args, 4);
	assert(g.c.geom.width == 800);

	sgeom = saved_sgeom;
	fixture_finish(&g);
}

static void bug_move_commands(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	wl_list_insert(&clients, &extra.link);
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	(*root)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*root, 0);
	assert((*root)->children[0]->client == &f.c);

	char args[CFG_MAX_ARGS][CFG_MAX_STRLEN] = {{0}};
	strcpy(args[0], "right");
	strcpy(args[1], "10");
	strcpy(args[2], "px");
	dispatch_action("move", args, 3);
	assert((*root)->children[1]->client == &f.c);

	dwindle_free_tree(*root);
	*root = NULL;
	wl_list_remove(&extra.link);
	cfg.animations.enabled = true;
	fixture_finish(&f);

	Fixture g;
	fixture_init(&g);
	struct wlr_box saved_sgeom = sgeom;
	sgeom = (struct wlr_box){0, 0, 4000, 3000};
	g.m.lt[0] = g.m.lt[1] = &layouts[0];
	g.c.isfloating = 1;
	g.c.geom = (struct wlr_box){100, 100, 400, 300};
	int x = g.c.geom.x;

	strcpy(args[0], "left");
	strcpy(args[1], "20");
	strcpy(args[2], "px");
	dispatch_action("move", args, 3);
	assert(g.c.geom.x == x - 20);

	strcpy(args[0], "center");
	dispatch_action("move", args, 1);
	assert(g.c.geom.x == g.m.w.x + (g.m.w.width - g.c.geom.width) / 2);
	assert(g.c.geom.y == g.m.w.y + (g.m.w.height - g.c.geom.height) / 2);

	sgeom = saved_sgeom;
	fixture_finish(&g);
}

static void bug_split_command(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	Client third = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];
	char args[CFG_MAX_ARGS][CFG_MAX_STRLEN] = {{0}};

	/* f.c and extra form the root pair; third nests under extra. */
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	dwindle_insert(root, &third, &extra, NULL);
	(*root)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*root, 0);
	assert(!(*root)->split_top);
	DwindleNode *third_leaf = dwindle_find_leaf(*root, &third);
	assert(third_leaf && third_leaf->parent != *root);

	/* Root pair: flip to stacked, checking the relayout, then back. */
	strcpy(args[0], "vertical");
	dispatch_action("split", args, 1);
	assert((*root)->split_top && (*root)->split_fixed);
	assert((*root)->children[0]->box.width == 1000);
	assert((*root)->children[0]->box.height == 350);

	/* A tuned ratio follows the pair across an orientation change. */
	(*root)->split_ratio = 1.6f;
	strcpy(args[0], "toggle");
	dispatch_action("split", args, 1);
	assert(!(*root)->split_top);
	assert((*root)->split_ratio == 1.6f);
	assert((*root)->children[0]->box.width == 800);
	assert((*root)->children[0]->box.height == 700);
	(*root)->split_ratio = 1.0f;

	/* Unknown and missing arguments leave the tree alone. */
	strcpy(args[0], "sideways");
	dispatch_action("split", args, 1);
	assert(!(*root)->split_top);
	dispatch_action("split", args, 0);
	assert(!(*root)->split_top);

	/* Focus the nested leaf to reorient only its parent. */
	wl_list_insert(&fstack, &third.flink);
	int root_top = (*root)->split_top;
	DwindleNode *parent = third_leaf->parent;
	int parent_top = parent->split_top;

	/* Floating clients are ignored. */
	third.isfloating = 1;
	strcpy(args[0], "toggle");
	dispatch_action("split", args, 1);
	assert(parent->split_top == parent_top);
	third.isfloating = 0;

	strcpy(args[0], "h");
	dispatch_action("split", args, 1);
	assert((*root)->split_top == root_top);
	assert(!parent->split_top && parent->split_fixed);
	assert(parent->children[0]->box.width == 250);
	assert(parent->children[1]->box.x == parent->children[0]->box.x + 250);

	strcpy(args[0], "v");
	dispatch_action("split", args, 1);
	assert(parent->split_top && parent->split_fixed);
	assert(parent->children[0]->box.height == 175);
	assert(parent->children[1]->box.y
			== parent->children[0]->box.y + 175);

	wl_list_remove(&third.flink);
	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);

	/* A lone tiled client has no parent; split stores the direction that
	 * the next window must use. */
	Fixture g;
	fixture_init(&g);
	g.m.lt[0] = g.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	DwindleNode **groot = &g.m.dwindle_root[0];
	dwindle_insert(groot, &g.c, NULL, NULL);
	(*groot)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*groot, 0);
	strcpy(args[0], "toggle");
	dispatch_action("split", args, 1);
	assert((*groot)->split_top && !(*groot)->split_fixed);

	dwindle_free_tree(*groot);
	*groot = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&g);

	/* A window opened next to a split pair inherits that orientation for
	 * the pair it creates; the new pair is not explicitly pinned. */
	Fixture h;
	fixture_init(&h);
	h.m.lt[0] = h.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;
	Client sibling = {
		.mon = &h.m,
		.tags = 1,
		.surface.xdg = &h.xdg,
	};
	Client fourth = {
		.mon = &h.m,
		.tags = 1,
		.surface.xdg = &h.xdg,
	};
	Client fifth = {
		.mon = &h.m,
		.tags = 1,
		.surface.xdg = &h.xdg,
	};
	DwindleNode **hroot = &h.m.dwindle_root[0];
	dwindle_insert(hroot, &h.c, NULL, NULL);
	dwindle_insert(hroot, &sibling, &h.c, NULL);
	(*hroot)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*hroot, 0);

	strcpy(args[0], "v");
	dispatch_action("split", args, 1);
	assert((*hroot)->split_top && (*hroot)->split_pinned);
	dwindle_insert(hroot, &fourth, &h.c, NULL);
	dwindle_recalc(*hroot, 0);
	DwindleNode *fourth_leaf = dwindle_find_leaf(*hroot, &fourth);
	DwindleNode *top = fourth_leaf->parent;
	assert(top && top != *hroot);
	assert(top->split_top && top->split_fixed);
	assert(!top->split_pinned);
	assert(dwindle_find_leaf(top, &h.c));
	assert(fourth_leaf->box.height == 175);

	/* The next insert anchors on the new window and keeps stacking: the
	 * direction is sticky, not re-derived from the new box. */
	dwindle_insert(hroot, &fifth, &fourth, NULL);
	dwindle_recalc(*hroot, 0);
	DwindleNode *fifth_leaf = dwindle_find_leaf(*hroot, &fifth);
	DwindleNode *inner = fifth_leaf->parent;
	assert(inner && inner->parent == top);
	assert(top->split_top && top->split_fixed);
	assert(inner->kind == DWINDLE_SPLIT && inner->split_top);
	assert(inner->split_fixed && !inner->split_pinned);
	assert(inner->children[0]->box.width == 1000);
	assert(inner->children[0]->box.height == 87);

	dwindle_free_tree(*hroot);
	*hroot = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&h);
}

static void bug_dwindle_split_blocks(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;

	Client b = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	Client c = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];

	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &b, &f.c, NULL);
	dwindle_insert(root, &c, &b, NULL);
	(*root)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*root, 0);

	/* Classic dwindle: each new window halves the focused tile. */
	DwindleNode *a_leaf = dwindle_find_leaf(*root, &f.c);
	DwindleNode *b_leaf = dwindle_find_leaf(*root, &b);
	DwindleNode *c_leaf = dwindle_find_leaf(*root, &c);
	assert(!(*root)->split_top);
	assert(a_leaf->box.width == 500);
	assert(b_leaf->box.width == 250);
	assert(c_leaf->box.width == 250);

	/* A tall root must not flip the existing horizontal splits. */
	(*root)->box = (struct wlr_box){0, 0, 400, 1400};
	dwindle_recalc(*root, 0);
	assert(!(*root)->split_top);
	assert(!a_leaf->parent->split_top);
	assert(a_leaf->box.width == 200);
	assert(b_leaf->box.width == 100);
	assert(c_leaf->box.width == 100);

	/* Closing the last sibling promotes it into the vacated half. */
	dwindle_remove(root, &c, NULL);
	(*root)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*root, 0);
	assert(a_leaf->box.width == 500);
	assert(b_leaf->box.width == 500);

	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
}

static void bug_nested_tabbed(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	f.output.enabled = true;
	cfg.appearance.titlebar = true;
	cfg.appearance.titlebar_height = 24;
	cfg.animations.enabled = false;

	Client b = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	Client c = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];

	/* A | B, then turn the split into a tabbed group. */
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &b, &f.c, NULL);
	(*root)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*root, 0);
	dispatch_action("tabbed", NULL, 0);
	assert((*root)->kind == DWINDLE_TABBED);
	assert((*root)->ntabs == 2);
	assert((*root)->active_tab == 0);

	/* A third window opened next to a tab joins the same group. */
	dwindle_insert(root, &c, &f.c, NULL);
	assert((*root)->kind == DWINDLE_TABBED);
	assert((*root)->ntabs == 3);
	assert((*root)->active_tab == 2);
	arrange(&f.m);
	assert(dwindle_find_leaf((*root)->tabs[2], &c));

	/* The tab bar sits above the shared content area. */
	DwindleNode *a_leaf = dwindle_find_leaf(*root, &f.c);
	DwindleNode *b_leaf = dwindle_find_leaf(*root, &b);
	assert(a_leaf && b_leaf);
	assert(a_leaf->box.width == b_leaf->box.width);
	assert(a_leaf->box.height == b_leaf->box.height);
	assert(a_leaf->box.height < 700);
	assert(f.c.tb == 0 && b.tb == 0);

	/* Focusing the third tab and toggling again rebuilds dwindle splits. */
	wl_list_insert(&fstack, &c.flink);
	arrange(&f.m);
	dispatch_action("tabbed", NULL, 0);
	assert((*root)->kind == DWINDLE_SPLIT);
	assert(dwindle_find_leaf(*root, &f.c));
	assert(dwindle_find_leaf(*root, &b));
	assert(dwindle_find_leaf(*root, &c));
	arrange(&f.m);
	assert(dwindle_find_leaf(*root, &f.c)->box.width == 500);
	assert(dwindle_find_leaf(*root, &b)->box.width == 250);
	assert(dwindle_find_leaf(*root, &c)->box.width == 250);
	assert(f.c.tb == 24 && b.tb == 24);

	wl_list_remove(&c.flink);
	dwindle_free_tree(*root);
	*root = NULL;
	cfg.appearance.titlebar = false;
	fixture_finish(&f);

	/* A lone tile becomes a one-tab group; the next window joins it. */
	Fixture g;
	fixture_init(&g);
	g.m.lt[0] = g.m.lt[1] = &layouts[0];
	g.output.enabled = true;
	DwindleNode **groot = &g.m.dwindle_root[0];
	dwindle_insert(groot, &g.c, NULL, NULL);
	(*groot)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*groot, 0);
	dispatch_action("tabbed", NULL, 0);
	assert((*groot)->kind == DWINDLE_TABBED && (*groot)->ntabs == 1);

	Client d = {
		.mon = &g.m,
		.tags = 1,
		.surface.xdg = &g.xdg,
	};
	dwindle_insert(groot, &d, &g.c, NULL);
	assert((*groot)->ntabs == 2 && (*groot)->active_tab == 1);
	dwindle_free_tree(*groot);
	*groot = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&g);
}

static void bug_dwindle_no_overlap(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	cfg.animations.enabled = false;

	enum { N = 12 };
	Client extra[N];
	DwindleNode **root = &f.m.dwindle_root[0];

	dwindle_insert(root, &f.c, NULL, NULL);
	Client *previous = &f.c;
	for (int i = 0; i < N; i++) {
		memset(&extra[i], 0, sizeof(extra[i]));
		extra[i].mon = &f.m;
		extra[i].tags = 1;
		extra[i].surface.xdg = &f.xdg;
		dwindle_insert(root, &extra[i], previous, NULL);
		previous = &extra[i];
	}

	(*root)->box = (struct wlr_box){0, 0, 200, 100};
	dwindle_recalc(*root, 0);

	struct wlr_box boxes[N + 1];
	int count = 0;
	for (DwindleNode *leaf = dwindle_first_leaf(*root); leaf && count < N + 1;
			leaf = dwindle_next_leaf(leaf)) {
		struct wlr_box b = leaf->box;
		assert(b.x >= 0 && b.y >= 0);
		assert(b.x + b.width <= 200);
		assert(b.y + b.height <= 100);
		if (b.width > 0 && b.height > 0)
			boxes[count++] = b;
	}
	for (int i = 0; i < count; i++)
		for (int j = i + 1; j < count; j++) {
			struct wlr_box a = boxes[i], b = boxes[j];
			int overlap = a.x < b.x + b.width && b.x < a.x + a.width
					&& a.y < b.y + b.height && b.y < a.y + a.height;
			assert(!overlap);
		}

	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
}

static void bug_human_status(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	strcpy(cfg.status_format, "human");
	strcpy(cfg.key_mode, "resize");

	FILE *out = tmpfile();
	assert(out);
	int saved = dup(STDOUT_FILENO);
	assert(saved >= 0);
	fflush(stdout);
	assert(dup2(fileno(out), STDOUT_FILENO) >= 0);
	status_emit();
	status_emit(); /* unchanged state must not repeat the line */
	fflush(stdout);
	assert(dup2(saved, STDOUT_FILENO) >= 0);
	close(saved);

	rewind(out);
	char buf[4096];
	size_t n = fread(buf, 1, sizeof(buf) - 1, out);
	buf[n] = '\0';
	fclose(out);

	assert(strstr(buf, "TEST"));
	assert(strstr(buf, "tags=1"));
	assert(strstr(buf, "mode=resize"));
	assert(!strstr(buf, "title \n"));
	int lines = 0;
	for (char *p = buf; *p; p++)
		if (*p == '\n')
			lines++;
	assert(lines == 1);

	strcpy(cfg.status_format, "auto");
	strcpy(cfg.key_mode, "default");
	fixture_finish(&f);
}

static void bug_hit_testing(void)
{
	/* A scene rectangle without an owner must safely reach the root. */
	struct wlr_scene_rect *rect = wlr_scene_rect_create(layers[LyrTop], 200, 200,
			(float[4]){1, 1, 1, 1});
	xytonode(50, 50, NULL, NULL, NULL, NULL, NULL);
	wlr_scene_node_destroy(&rect->node);
	LayerSurface layer = {.type = LayerShell};
	layer.scene = wlr_scene_tree_create(layers[LyrTop]);
	layer.scene->node.data = &layer;
	wlr_scene_rect_create(layer.scene, 200, 200, (float[4]){1, 1, 1, 1});
	LayerSurface *hit = NULL;
	xytonode(50, 50, NULL, NULL, &hit, NULL, NULL);
	assert(hit == &layer);
	wlr_scene_node_destroy(&layer.scene->node);

	Fixture f, g;
	fixture_init(&f);
	fixture_init(&g);
	f.c.scene->node.data = &f.c;
	g.c.scene->node.data = &g.c;
	attach_buffer(&g, 992, 692);
	client_render(&f.c);
	client_render(&g.c);
	wlr_scene_node_reparent(&f.c.scene->node, layers[LyrFloat]);
	wlr_scene_node_set_position(&f.c.scene->node, 0, 0);
	wlr_scene_node_set_position(&g.c.scene->node, 0, -10);
	Client *client = NULL;
	struct wlr_surface *surface = NULL;
	xytonode(50, 1, &surface, &client, NULL, NULL, NULL);
	assert(client == &f.c && !surface);
	fixture_finish(&g);
	fixture_finish(&f);
}

static void bug_pointer_constraints(void)
{
	Fixture f, g;
	fixture_init(&f);
	fixture_init(&g);
	struct wlr_pointer_constraint_v1 a = {.seat = seat, .surface = f.surface};
	struct wlr_pointer_constraint_v1 b = {.seat = seat, .surface = g.surface};
	wl_list_insert(&pointer_constraints->constraints, &a.link);
	wl_list_insert(&pointer_constraints->constraints, &b.link);
	pointerfocus(NULL, f.surface, 10, 10, 0);
	assert(active_constraint == &a);
	pointerfocus(NULL, g.surface, 10, 10, 0);
	assert(active_constraint == &b);
	pointerfocus(NULL, NULL, 0, 0, 0);
	assert(!active_constraint);
	assert(constraint_activations == 2 && constraint_deactivations == 2);
	wl_list_remove(&a.link);
	wl_list_remove(&b.link);
	fixture_finish(&g);
	fixture_finish(&f);
}

static void bug_output_test(void)
{
	Fixture f;
	fixture_init(&f);
	f.output.data = &f.m;
	wl_signal_init(&f.output.events.destroy);
	f.m.asleep = 1;
	struct wlr_box before = f.m.m;
	struct wlr_output_configuration_v1 *config = wlr_output_configuration_v1_create();
	wlr_output_configuration_head_v1_create(config, &f.output);
	outputmgrapplyortest(config, 1);
	assert(output_tests == 1 && f.m.asleep == 1);
	assert(wlr_box_equal(&before, &f.m.m) && f.c.mon == &f.m);
	fixture_finish(&f);
}

static void bug_workspace_ids(void)
{
	Fixture f, g;
	fixture_init(&f);
	fixture_init(&g);
	f.output.name = "TEST-1";
	g.output.name = "TEST-2";
	ext_workspace_manager = wlr_ext_workspace_manager_v1_create(dpy, 1);
	f.m.ext_group = wlr_ext_workspace_group_handle_v1_create(ext_workspace_manager, 0);
	g.m.ext_group = wlr_ext_workspace_group_handle_v1_create(ext_workspace_manager, 0);
	ext_workspace_create(1, &f.m);
	ext_workspace_create(1, &g.m);
	struct ext_workspace *first = wl_container_of(ext_workspaces.next, first, link);
	struct ext_workspace *last = wl_container_of(ext_workspaces.prev, last, link);
	assert(first->handle->id && last->handle->id);
	assert(strcmp(first->handle->id, last->handle->id));
	assert(!strcmp(first->handle->name, last->handle->name));
	/* A duplicate connector name must not advertise a duplicate stable ID. */
	g.output.name = "TEST-1";
	ext_workspace_create(1, &g.m);
	struct ext_workspace *duplicate = wl_container_of(ext_workspaces.prev, duplicate, link);
	assert(!duplicate->handle->id);
	ext_workspace_destroy(duplicate);
	ext_workspace_destroy(last);
	ext_workspace_destroy(first);
	wlr_ext_workspace_group_handle_v1_destroy(g.m.ext_group);
	wlr_ext_workspace_group_handle_v1_destroy(f.m.ext_group);
	g.m.ext_group = NULL;
	f.m.ext_group = NULL;
	fixture_finish(&g);
	fixture_finish(&f);
}

static void performance_regressions(void)
{
	Fixture f, g;
	fixture_init(&f);
	fixture_init(&g);
	f.m.zoom = 1;
	f.c.pop_start = g.c.pop_start = 1000;
	client_render(&f.c);
	client_render(&g.c);
	double untouched = g.c.opacity;
	now_ms = 1050;
	assert(anim_tick(&f.m));
	assert(f.c.opacity > 0 && g.c.opacity == untouched);
	struct wlr_surface_output overlap = {.output = &g.output};
	wl_list_insert(&f.surface->current_outputs, &overlap.link);
	double before = f.c.opacity;
	now_ms = 1100;
	assert(anim_tick(&g.m));
	assert(f.c.opacity > before); /* spanning windows follow affected outputs */
	wl_list_remove(&overlap.link);
	f.output.enabled = g.output.enabled = true;
	scheduled_frames = 0;
	anim_start(&f.m);
	assert(scheduled_frames == 1 && scheduled_output == &f.output);
	f.output.enabled = g.output.enabled = false;
	fixture_finish(&g);
	fixture_finish(&f);
}

static void bug_sync_done(void *data, struct wl_callback *cb, uint32_t serial)
{
	*(bool *)data = true;
	wl_callback_destroy(cb);
}

static void bug_roundtrip(void)
{
	bool done = false;
	const struct wl_callback_listener listener = {.done = bug_sync_done};
	struct wl_callback *cb = wl_display_sync(client_display);
	wl_callback_add_listener(cb, &listener, &done);
	dispatch_requests();
	while (!done)
		assert(wl_display_dispatch(client_display) >= 0);
}

static unsigned bug_tag_count, bug_ipc_frames;
static char bug_ipc_mode_name[CFG_MAX_STRLEN];
static void bug_ipc_tag(void *data, struct zdwl_ipc_output_v2 *output,
		uint32_t tag, uint32_t state, uint32_t count, uint32_t focused)
{
	if (!tag)
		bug_tag_count = count;
}
static void bug_ipc_frame(void *data, struct zdwl_ipc_output_v2 *output) { bug_ipc_frames++; }
static void bug_ipc_u32(void *data, struct zdwl_ipc_output_v2 *output, uint32_t value) {}
static void bug_ipc_string(void *data, struct zdwl_ipc_output_v2 *output, const char *value) {}
static void bug_ipc_mode(void *data, struct zdwl_ipc_output_v2 *output,
		const char *mode)
{
	snprintf(bug_ipc_mode_name, sizeof(bug_ipc_mode_name), "%s", mode);
}
static void bug_ipc_toggle(void *data, struct zdwl_ipc_output_v2 *output) {}
static void bug_ipc_tags(void *data, struct zdwl_ipc_manager_v2 *manager, uint32_t count) {}
static void bug_ipc_layout(void *data, struct zdwl_ipc_manager_v2 *manager, const char *name) {}

static void bug_ipc(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	Client other = {.mon = &f.m, .tags = 1};
	wl_list_insert(clients.prev, &other.link);
	struct zdwl_ipc_manager_v2 *manager = (void *)wl_proxy_create(
			(struct wl_proxy *)client_display, &zdwl_ipc_manager_v2_interface);
	const struct zdwl_ipc_manager_v2_listener manager_listener = {
		.tags = bug_ipc_tags, .layout = bug_ipc_layout,
	};
	zdwl_ipc_manager_v2_add_listener(manager, &manager_listener, NULL);
	ipc_bind(test_client, NULL, 3, wl_proxy_get_id((struct wl_proxy *)manager));
	struct zdwl_ipc_output_v2 *proxy = (void *)wl_proxy_create(
			(struct wl_proxy *)manager, &zdwl_ipc_output_v2_interface);
	const struct zdwl_ipc_output_v2_listener listener = {
		.tag = bug_ipc_tag, .frame = bug_ipc_frame, .active = bug_ipc_u32,
		.layout = bug_ipc_u32, .title = bug_ipc_string, .appid = bug_ipc_string,
		.layout_symbol = bug_ipc_string, .fullscreen = bug_ipc_u32,
		.floating = bug_ipc_u32, .mode = bug_ipc_mode,
		.toggle_visibility = bug_ipc_toggle,
	};
	zdwl_ipc_output_v2_add_listener(proxy, &listener, NULL);
	IpcOutput *out = ecalloc(1, sizeof(*out));
	out->mon = &f.m;
	/* An explicit mask opts into change-only frames. */
	out->event_mask = ZDWL_IPC_OUTPUT_V2_EVENT_ACTIVE
		| ZDWL_IPC_OUTPUT_V2_EVENT_TAGS
		| ZDWL_IPC_OUTPUT_V2_EVENT_LAYOUT
		| ZDWL_IPC_OUTPUT_V2_EVENT_TITLE
		| ZDWL_IPC_OUTPUT_V2_EVENT_APPID
		| ZDWL_IPC_OUTPUT_V2_EVENT_FULLSCREEN
		| ZDWL_IPC_OUTPUT_V2_EVENT_FLOATING
		| ZDWL_IPC_OUTPUT_V2_EVENT_MODE;
	out->resource = wl_resource_create(test_client, &zdwl_ipc_output_v2_interface, 4,
			wl_proxy_get_id((struct wl_proxy *)proxy));
	wl_resource_set_implementation(out->resource, &ipc_output_impl, out, ipc_output_destroy);
	wl_list_insert(&ipc_outputs, &out->link);
	status_emit();
	bug_roundtrip();
	assert(bug_tag_count == 2);
	assert(!strcmp(bug_ipc_mode_name, "default"));
	zdwl_ipc_manager_v2_release(manager);
	bug_roundtrip();
	unsigned frames_before = bug_ipc_frames;
	zdwl_ipc_output_v2_set_tags(proxy, 0, 1);
	bug_roundtrip();
	assert(f.m.seltags == 0 && f.m.tagset[0] == 1 && bug_ipc_frames == frames_before);
	zdwl_ipc_output_v2_set_layout(proxy, 0);
	bug_roundtrip();
	/* Setting the layout also publishes its symbol. */
	assert(bug_ipc_frames > frames_before);
	frames_before = bug_ipc_frames;
	/* Refreshing unchanged state must not wake watchers. */
	printstatus();
	printstatus();
	printstatus();
	wl_event_loop_dispatch_idle(event_loop);
	bug_roundtrip();
	assert(bug_ipc_frames == frames_before);
	/* A real change is coalesced into one frame. */
	snprintf(cfg.key_mode, sizeof(cfg.key_mode), "resize");
	printstatus();
	printstatus();
	printstatus();
	wl_event_loop_dispatch_idle(event_loop);
	bug_roundtrip();
	assert(bug_ipc_frames == frames_before + 1);
	/* A narrow subscription suppresses unrelated frames... */
	zdwl_ipc_output_v2_set_events(proxy, 0);
	bug_roundtrip();
	frames_before = bug_ipc_frames;
	snprintf(cfg.key_mode, sizeof(cfg.key_mode), "default");
	printstatus();
	wl_event_loop_dispatch_idle(event_loop);
	bug_roundtrip();
	assert(bug_ipc_frames == frames_before);
	/* ...and refreshes the selected state when enabled. */
	zdwl_ipc_output_v2_set_events(proxy, ZDWL_IPC_OUTPUT_V2_EVENT_MODE);
	bug_roundtrip();
	assert(bug_ipc_frames == frames_before + 1);
	ipc_cleanupmon(&f.m);
	assert(!out->mon);
	zdwl_ipc_output_v2_set_tags(proxy, 2, 1);
	zdwl_ipc_output_v2_release(proxy);
	bug_roundtrip();
	assert(wl_list_empty(&ipc_outputs));
	wl_list_remove(&other.link);
	fixture_finish(&f);
}

static void bug_dynamic_workspaces(void)
{
	Fixture f;
	fixture_init(&f);
	f.output.name = "DYN-1";
	if (!ext_workspace_manager)
		ext_workspace_manager = wlr_ext_workspace_manager_v1_create(dpy, 1);
	f.m.ext_group = wlr_ext_workspace_group_handle_v1_create(
			ext_workspace_manager, 0);
	f.m.tagset[0] = f.m.tagset[1] = 1;

	/* The selected workspace exists even when empty. */
	f.c.tags = 1;
	status_collect(&f.m, &f.m.status);
	ext_workspace_printstatus(&f.m);
	assert(ext_workspace_find(&f.m, 1) && !ext_workspace_find(&f.m, 2));

	/* Leaving an empty workspace removes it. */
	f.m.tagset[0] = 2;
	f.c.tags = 2;
	status_collect(&f.m, &f.m.status);
	ext_workspace_printstatus(&f.m);
	assert(!ext_workspace_find(&f.m, 1) && ext_workspace_find(&f.m, 2));

	/* A hidden but occupied workspace stays advertised. */
	f.c.tags = 1u << 2;
	status_collect(&f.m, &f.m.status);
	ext_workspace_printstatus(&f.m);
	assert(ext_workspace_find(&f.m, 2) && ext_workspace_find(&f.m, 3));
	assert(!ext_workspace_find(&f.m, 4));

	/* Removing the last client destroys the hidden workspace again. */
	f.c.tags = 0;
	status_collect(&f.m, &f.m.status);
	ext_workspace_printstatus(&f.m);
	assert(ext_workspace_find(&f.m, 2) && !ext_workspace_find(&f.m, 3));

	ext_workspace_cleanupmon(&f.m);
	assert(wl_list_empty(&ext_workspaces));
	fixture_finish(&f);
}

static void bug_floating_size(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	f.output.enabled = true;
	cfg.animations.enabled = false;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	(*root)->box = (struct wlr_box){1920, 100, 1000, 700};
	dwindle_recalc(*root, 0);

	/* Floating toggle must keep the tiled size and position, like Sway. */
	struct wlr_box tiled = f.c.geom;
	setfloating(&f.c, 1);
	assert(f.c.isfloating);
	assert(wlr_box_equal(&f.c.geom, &tiled));

	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
}

static void bug_tiledrag_size(void)
{
	Fixture f;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	f.output.enabled = true;
	struct wlr_box saved_sgeom = sgeom;
	sgeom = (struct wlr_box){0, 0, 4000, 3000};
	cfg.animations.enabled = false;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	DwindleNode **root = &f.m.dwindle_root[0];
	dwindle_insert(root, &f.c, NULL, NULL);
	dwindle_insert(root, &extra, &f.c, NULL);
	(*root)->box = (struct wlr_box){0, 0, 1000, 700};
	dwindle_recalc(*root, 0);
	f.c.scene->node.data = &f.c;
	f.c.scene_surface->node.data = &f.c;

	/* Sway keeps the tile size while dragging a tiled window. */
	struct wlr_box tiled = f.c.geom;
	cursor->x = f.c.geom.x + f.c.geom.width / 2;
	cursor->y = f.c.geom.y + f.c.geom.height / 2;
	cursor_mode = CurNormal;
	moveresize(&(Arg){.ui = CurMove});
	assert(cursor_mode == CurTileDrag);
	assert(wlr_box_equal(&f.c.geom, &tiled));

	cursor->x += 40;
	cursor->y += 30;
	motionnotify(0, NULL, 0, 0, 0, 0);
	assert(f.c.geom.width == tiled.width && f.c.geom.height == tiled.height);
	assert(f.c.geom.x == tiled.x + 40 && f.c.geom.y == tiled.y + 30);

	cursor_mode = CurNormal;
	grabc = NULL;
	clear_preselect();
	sgeom = saved_sgeom;
	dwindle_free_tree(*root);
	*root = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
}

static void
bug_titlebar_geometry(void)
{
	Fixture f;
	struct wlr_box content = {0, 0, 492, 372};

	cfg.appearance.titlebar = true;
	cfg.appearance.titlebar_height = 24;
	fixture_init(&f);
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	client_update_borders(&f.c);
	assert(f.c.tb == 24);
	assert(f.c.bw == f.c.ibw + f.c.obw);
	titlebar_create(&f.c);
	assert(f.c.titlebar && f.c.titlebar_bg && f.c.titlebar_text);
	assert(f.c.titlebar->node.enabled);

	client_place(&f.c, 500, 400, &content);
	assert(f.c.scene_surface->node.y == (int)f.c.bw + f.c.tb);
	assert(f.c.titlebar->node.x == (int)f.c.bw);

	/* Turning titlebars off returns the space to the client. */
	cfg.appearance.titlebar = false;
	client_update_borders(&f.c);
	assert(f.c.tb == 0);
	assert(!f.c.titlebar->node.enabled);

	cfg.appearance.titlebar_height = 24;
	fixture_finish(&f);
	cfg.appearance.titlebar = false;
}

static void
bug_tabbed_layout(void)
{
	Fixture f;
	Client extra = {
		.mon = &f.m,
		.tags = 1,
		.surface.xdg = &f.xdg,
	};
	int tab_h = 24;

	cfg.appearance.titlebar = true;
	cfg.appearance.titlebar_height = tab_h;
	cfg.animations.enabled = false;
	fixture_init(&f);
	extra.mon = &f.m;
	f.output.enabled = true;
	f.m.lt[0] = f.m.lt[1] = &layouts[1];
	f.m.tabbar = wlr_scene_tree_create(layers[LyrTile]);
	wl_list_init(&f.m.tabs);
	wl_list_insert(&clients, &extra.link);

	arrange(&f.m);
	assert(f.m.tabbar->node.enabled);
	assert(wl_list_length(&f.m.tabs) == 2);
	assert(f.c.geom.y == f.m.w.y + tab_h);
	assert(f.c.geom.height == f.m.w.height - tab_h);
	assert(f.c.scene->node.enabled);

	/* Focusing another tab shows only that client and refreshes colors. */
	wl_list_remove(&f.c.flink);
	wl_list_insert(&fstack, &extra.flink);
	tabbed_focus_changed(&f.m);
	assert(!f.c.scene->node.enabled);
	assert(wl_list_length(&f.m.tabs) == 2);

	wl_list_remove(&extra.flink);
	wl_list_insert(&fstack, &f.c.flink);

	/* Switching back restores every tiled window and hides the tab bar. */
	f.m.lt[0] = f.m.lt[1] = &layouts[0];
	arrange(&f.m);
	assert(!f.m.tabbar->node.enabled);
	assert(wl_list_empty(&f.m.tabs));

	wl_list_remove(&extra.link);
	wlr_scene_node_destroy(&f.m.tabbar->node);
	f.m.tabbar = NULL;
	cfg.animations.enabled = true;
	fixture_finish(&f);
	cfg.appearance.titlebar = false;
}

static void bug_regressions(void)
{
	int saved_stdout = dup(STDOUT_FILENO);
	FILE *status = tmpfile();
	assert(saved_stdout >= 0 && status);
	fflush(stdout);
	assert(dup2(fileno(status), STDOUT_FILENO) >= 0);
	bug_window_state();
	bug_fullscreen_monitor_move();
	bug_actions_and_status();
	bug_dwindle_depth();
	bug_tiled_resize();
	bug_resize_commands();
	bug_move_commands();
	bug_split_command();
	bug_dwindle_split_blocks();
	bug_nested_tabbed();
	bug_dwindle_no_overlap();
	bug_floating_size();
	bug_tiledrag_size();
	bug_titlebar_geometry();
	bug_tabbed_layout();
	bug_human_status();
	bug_hit_testing();
	bug_pointer_constraints();
	bug_output_test();
	bug_workspace_ids();
	performance_regressions();
	bug_ipc();
	bug_dynamic_workspaces();
	fflush(stdout);
	assert(dup2(saved_stdout, STDOUT_FILENO) >= 0);
	close(saved_stdout);
	fclose(status);
	puts("window-manager bug regressions passed");
}
