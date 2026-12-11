#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <libinput.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/libinput.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_alpha_modifier_v1.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_drm.h>
#include <wlr/types/wlr_export_dmabuf_v1.h>
#include <wlr/types/wlr_ext_data_control_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_keyboard_group.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_linux_dmabuf_v1.h>
#include <wlr/types/wlr_linux_drm_syncobj_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_output_power_management_v1.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/wlr_scene.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_server_decoration.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <wlr/util/region.h>
#include <wlr/util/transform.h>
#include <xkbcommon/xkbcommon.h>
#ifdef XWAYLAND
#include <wlr/xwayland.h>
#include <xcb/xcb.h>
#include <xcb/xcb_icccm.h>
#endif

#include "mono/util.h"
#include "mono/parser.h"

/* macros */
#define MAX(A, B)               ((A) > (B) ? (A) : (B))
#define MIN(A, B)               ((A) < (B) ? (A) : (B))
#define CLEANMASK(mask)         (mask & ~WLR_MODIFIER_CAPS)
#define VISIBLEON(C, M)         ((M) && (C)->mon == (M) && ((C)->tags & (M)->tagset[(M)->seltags]))
#define LENGTH(X)               (sizeof X / sizeof X[0])
#define END(A)                  ((A) + LENGTH(A))
#define TAGMASK                 ((1u << TAGCOUNT) - 1)
#define LISTEN(E, L, H)         wl_signal_add((E), ((L)->notify = (H), (L)))
#define LISTEN_STATIC(E, H)     do { struct wl_listener *_l = ecalloc(1, sizeof(*_l)); _l->notify = (H); wl_signal_add((E), _l); } while (0)

/* enums */
enum { CurNormal, CurPressed, CurMove, CurResize, CurTileResize, CurTileDrag, CurCanvasPan };
enum { XDGShell, LayerShell, X11 }; /* client types */
typedef enum {
	ActionUnknown,
	ActionSpawn, ActionKillClient, ActionToggleFloating, ActionToggleFullscreen,
	ActionToggleGaps, ActionQuit, ActionViewShift, ActionCanvasToggle,
	ActionCanvasPan, ActionTagShift, ActionMoveCenter, ActionView,
	ActionToggleView, ActionTag, ActionToggleTag, ActionFocusDir,
	ActionSwapDir, ActionFocusMonitor, ActionSetLayout, ActionTagMonitor,
	ActionMoveResize, ActionChvt, ActionResize, ActionMode, ActionMove,
	ActionSplit
} ActionType;
enum { LyrBg, LyrBottom, LyrTile, LyrFloat, LyrTop, LyrFS, LyrOverlay, LyrBlock, NUM_LAYERS }; /* scene layers */
enum { ResizeUnitPx, ResizeUnitPpt, ResizeUnitDefault };
/* Orientation requested by splitclient(); not a layout selector. */
typedef enum { SplitHorizontal, SplitVertical, SplitToggle } SplitKind;
#define RESIZE_AXIS_HORIZONTAL (WLR_EDGE_LEFT | WLR_EDGE_RIGHT)
#define RESIZE_AXIS_VERTICAL   (WLR_EDGE_TOP | WLR_EDGE_BOTTOM)

typedef union {
	int i;
	uint32_t ui;
	float f;
	const void *v;
} Arg;

typedef struct {
	unsigned int mod;
	unsigned int button;
	void (*func)(const Arg *);
	const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct CanvasNodeState CanvasNodeState;
typedef struct DwindleNode DwindleNode;
struct CanvasNodeState {
	struct wl_list link;
	void *client;
	struct wlr_scene_node *node;
	struct wlr_addon addon;
	struct wl_listener surface_commit;
	int x, y, width, height;
	int dst_width, dst_height;
	struct wlr_fbox src_box;
	int enabled;
	double scale_x, scale_y;
	int clip_x, clip_y;
	enum wlr_scale_filter_mode filter_mode;
	wlr_scene_buffer_point_accepts_input_func_t accepts_input;
	unsigned int generation;
};

typedef struct {
	/* Must keep this field first */
	unsigned int type; /* XDGShell or X11* */

	Monitor *mon;
  double world_x, world_y;
  double world_width, world_height;
  int world_set;
	int incanvas; /* placed by canvas_layout; undone by canvas_leave */
	int canvas_wasfloating; /* isfloating before canvas forced it */
	double visual_scale;
	double content_scale_x, content_scale_y;
	unsigned int canvas_generation;
	struct wl_list canvas_nodes;
	struct wl_event_source *canvas_refresh;
	int canvas_applied, canvas_clipped;
	struct wlr_box render_native, render_content;
	double render_scale;
	unsigned int render_ibw, render_obw;
	int render_valid;
	/* Animation state, see animation.h. geom is always the target; these
	 * describe what is displayed on the way there. */
	int placed;                  /* initial layout done; later moves animate */
	uint32_t geom_start;         /* displayed box moves from geom_from to geom */
	struct wlr_box geom_from;
	double geom_scale_from;      /* border scale when leaving a zoomed canvas */
	struct wlr_box rendered;     /* displayed frame before pop/workspace effects */
	uint32_t pop_start;          /* opening: grow and fade in */
	uint32_t slide_start;        /* workspace switch: x offset slide_from -> slide_to */
	int slide_from, slide_to;
	int slide_from_y;
	double slide_opacity_from;
	int leaving;                 /* shown until its slide ends, though not VISIBLEON */
	double opacity;              /* applied to buffers and border colors */
	float inner_color[4], outer_color[4]; /* border colors before opacity */
	struct wlr_scene_tree *scene;
	struct wlr_scene_rect *inner_border[4]; /* inner top, bottom, left, right */
	struct wlr_scene_rect *outer_border[4]; /* outer top, bottom, left, right */
	struct wlr_scene_tree *scene_surface;
	struct wl_list link;
	struct wl_list flink;
	struct wlr_box geom; /* layout-relative, includes border */
	struct wlr_box prev; /* layout-relative, includes border */
	struct wlr_box bounds; /* only width and height are used */
	union {
		struct wlr_xdg_surface *xdg;
		struct wlr_xwayland_surface *xwayland;
	} surface;
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wl_listener commit;
	struct wl_listener new_subsurface;
	struct wl_listener map;
	struct wl_listener maximize;
	struct wl_listener unmap;
	struct wl_listener destroy;
	struct wl_listener set_title;
	struct wl_listener fullscreen;
	struct wl_listener set_decoration_mode;
	struct wl_listener destroy_decoration;
#ifdef XWAYLAND
	struct wl_listener activate;
	struct wl_listener associate;
	struct wl_listener dissociate;
	struct wl_listener configure;
	struct wl_listener override_redirect;
	struct wl_listener request_close;
	struct wl_listener request_minimize;
	struct wl_listener request_move;
	struct wl_listener request_resize;
	struct wl_listener set_class;
	struct wl_listener set_decorations;
	struct wl_listener set_geometry;
	struct wl_listener set_hints;
	struct wl_listener set_window_type;
	int x11_csd;       /* client draws its own decorations; no server border */
	int x11_unmanaged; /* managed/unmanaged state last applied to the tree */
#endif
	unsigned int bw;  /* total border width = ibw + obw */
	unsigned int ibw; /* inner border width */
	unsigned int obw; /* outer border width */
	uint32_t tags;
	int isfloating, isurgent, isfullscreen;
	uint32_t resize; /* configure serial of a pending resize */
	DwindleNode *layout_leaf; /* scratch membership, rebuilt by dwindle() */
} Client;

typedef struct {
	uint32_t mod;
	xkb_keysym_t keysym;
	void (*func)(const Arg *);
	const Arg arg;
} Key;

#define KEYBOARD_MAX_KEYSYMS 8

typedef struct {
	struct wlr_keyboard_group *wlr_group;

	int nsyms;
	xkb_keysym_t keysyms[KEYBOARD_MAX_KEYSYMS]; /* invalid if nsyms == 0 */
	xkb_keycode_t keycode; /* physical key that started key repeat */
	uint32_t mods; /* invalid if nsyms == 0 */
	struct wl_event_source *key_repeat_source;

	struct wl_list link; /* keyboard_groups */
	struct wl_listener modifiers;
	struct wl_listener key;
	struct wl_listener destroy;
} KeyboardGroup;

typedef struct {
	/* Must keep this field first */
	unsigned int type; /* LayerShell */

	Monitor *mon;
	struct wlr_scene_tree *scene;
	struct wlr_scene_tree *popups;
	struct wlr_scene_layer_surface_v1 *scene_layer;
	struct wl_list link;
	int mapped;
	struct wlr_layer_surface_v1 *layer_surface;

	struct wl_listener destroy;
	struct wl_listener unmap;
	struct wl_listener surface_commit;
	struct wl_list backdrop_buffers;
	struct wl_event_source *backdrop_refresh;
} LayerSurface;

typedef struct {
	struct wl_list link;
	LayerSurface *layer;
	struct wlr_scene_buffer *buffer;
	struct wlr_fbox source;
	struct wl_listener commit, destroy;
} BackdropBuffer;

typedef struct {
	const char *symbol;
	void (*arrange)(Monitor *);
} Layout;

#ifndef TAGCOUNT
#define TAGCOUNT 9
#endif

/* dwindle tree */
struct DwindleNode {
	DwindleNode   *children[2];
	DwindleNode   *parent;
	Client        *client;
	struct wlr_box box;
	float          split_ratio;
	int            split_top;
	int            split_fixed;  /* don't re-derive split_top from aspect */
	int            split_pinned; /* split() set split_top; use it for insertion */
	int            is_node;
};

/* which physical edge of its old box a leaf's geometry moved toward/from */
typedef enum { EDGE_NONE, EDGE_LEFT, EDGE_RIGHT, EDGE_TOP, EDGE_BOTTOM } DwindleEdge;

/* Filled in by dwindle_insert()/dwindle_remove() when a non-NULL hint
 * pointer is passed in*/

/*Left untouched (caller should zero it first) if
 * the operation didn't actually split/collapse anything, i.e. first
 * insert into an empty tree. */

typedef struct {
	DwindleEdge edge;
	struct wlr_box old_box;
} DwindleHint;

typedef struct {
	uint32_t occupied, urgent, selected;
	uint32_t counts[TAGCOUNT];
	Client *focused;
} MonitorStatus;

struct Monitor {
	MonitorStatus status;
	char status_text[1024]; /* last human-readable line */
	int camera_updated;
  double zoom;
  uint32_t canvas_tags;      /* bitmask: which tags are in canvas mode */
  double canvas_x, canvas_y; /* current pan offset for the active tag */
  double pan_start_cx, pan_start_cy;   /* cursor position when pan began */
  double pan_start_ox, pan_start_oy;   /* canvas_x/y when pan began */
	/* Smooth zoom keeps world point (zoom_wx, zoom_wy) under the monitor
	 * offset (zoom_ax, zoom_ay) while zoom goes from zoom_from to zoom_to */
	uint32_t zoom_start;
	double zoom_from, zoom_to;
	double zoom_ax, zoom_ay, zoom_wx, zoom_wy;
	uint32_t backdrop_start;
	double backdrop_mix, backdrop_from, backdrop_to;
	uint32_t backdrop_last;
	double backdrop_camera_x, backdrop_camera_y;
	double backdrop_offset_x, backdrop_offset_y;
	/* Pan velocity in canvas units per ms; pan_glide keeps it moving after release */
	double pan_vx, pan_vy;
	double pan_px, pan_py; /* canvas position at pan_last */
	uint32_t pan_last;
	int pan_glide;
	struct wl_list link;
	struct wlr_output *wlr_output;
	struct wlr_scene_output *scene_output;
	struct wlr_scene_rect *fullscreen_bg; /* See createmon() for info */
	struct wl_listener frame;
	struct wl_listener destroy;
	struct wl_listener request_state;
	struct wl_listener destroy_lock_surface;
	struct wlr_session_lock_surface_v1 *lock_surface;
	struct wlr_box m; /* monitor area, layout-relative */
	struct wlr_box w; /* window area, layout-relative */
	struct wl_list layers[4]; /* LayerSurface.link */
	const Layout *lt[2];
	int gaps;
	unsigned int seltags;
	struct wlr_ext_workspace_group_handle_v1 *ext_group;
	unsigned int sellt;
	uint32_t tagset[2];
	float mfact;
	int gamma_lut_changed;
	int nmaster;
	char ltsymbol[16];
	int asleep;
	DwindleNode *dwindle_root[TAGCOUNT]; /* one tree per tag */
	Client      *dwindle_focus[TAGCOUNT]; /* insertion anchor, one per tag */
};

typedef struct {
	const char *name;
	float mfact;
	int nmaster;
	float scale;
	const Layout *lt;
	enum wl_output_transform rr;
	int x, y;
} MonitorRule;

typedef struct {
	struct wlr_pointer_constraint_v1 *constraint;
	struct wl_listener destroy;
} PointerConstraint;

/* libinput pointer, kept so config reloads can re-apply input settings */
typedef struct {
	struct libinput_device *device;
	struct wl_listener destroy;
	struct wl_list link;
} Pointer;

typedef struct {
	const char *id;
	const char *title;
	uint32_t tags;
	int isfloating;
	int monitor;
} Rule;

typedef struct {
	struct wlr_scene_tree *scene;

	struct wlr_session_lock_v1 *lock;
	struct wl_listener new_surface;
	struct wl_listener unlock;
	struct wl_listener destroy;
} SessionLock;

/* function declarations */
static void applybounds(Client *c, struct wlr_box *bbox);
static void applyrules(Client *c);
static void arrange(Monitor *m);
static void backdrop_update(Monitor *m);
static void backdrop_restore(LayerSurface *l);
static void backdrop_finish(LayerSurface *l);
static void backdrop_schedule(LayerSurface *l);
static void canvas_apply(Client *c, double scale, int capture_native);
static int canvas_active(Client *c);
static void canvas_clear(Client *c);
static void canvas_node_destroy(struct wlr_addon *addon);
static void canvas_unapply(Client *c);
static void canvas_new_subsurface(struct wl_listener *listener, void *data);
static void canvas_surface_commit(struct wl_listener *listener, void *data);
static void canvas_refresh_idle(void *data);
static void canvas_restore(Client *c);
static void canvas_leave(Client *c);
static void client_render(Client *c);
static struct wlr_box scene_clip_node(struct wlr_scene_node *node,
		struct wlr_fbox src, struct wlr_box box, const struct wlr_box *clip);
static bool canvas_buffer_accepts_input(struct wlr_scene_buffer *buffer,
		double *sx, double *sy);
static void canvas_cancel_grab(Client *c);
static void arrangelayer(Monitor *m, struct wl_list *list,
		struct wlr_box *usable_area, int exclusive);
static void arrangelayers(Monitor *m);
static void axisnotify(struct wl_listener *listener, void *data);
static void buttonpress(struct wl_listener *listener, void *data);
static void chvt(const Arg *arg);
static void checkidleinhibitor(struct wlr_surface *exclude);
static void cleanup(void);
static void cleanupmon(struct wl_listener *listener, void *data);
static void cleanuplisteners(void);
static void closemon(Monitor *m);
static void dwindle_free_tree(DwindleNode *n);
static void dwindle_remove_client(Client *c);
static void dwindle_insert(DwindleNode **root, Client *new_c, Client *focused, DwindleHint *hint);
static int dwindle_insert_at_edge(DwindleNode **root, Client *new_c, Client *target, DwindleEdge edge);
static void dwindle_remove(DwindleNode **root, Client *c, DwindleHint *hint);
static DwindleEdge edge_at_point(struct wlr_box box, double x, double y);
static struct wlr_box preselect_indicator_box(struct wlr_box target, DwindleEdge edge);
static Client *tiled_client_at(double x, double y, Client *exclude);
static inline int current_tag_idx(Monitor *m);
static void commitlayersurfacenotify(struct wl_listener *listener, void *data);
static void commitnotify(struct wl_listener *listener, void *data);
static void commitpopup(struct wl_listener *listener, void *data);
static void createdecoration(struct wl_listener *listener, void *data);
static void createidleinhibitor(struct wl_listener *listener, void *data);
static void createkeyboard(struct wlr_keyboard *keyboard);
static KeyboardGroup *createkeyboardgroup(void);
static void createlayersurface(struct wl_listener *listener, void *data);
static void createlocksurface(struct wl_listener *listener, void *data);
static void applymonrule(Monitor *m, const CfgMonitorRule *r, struct wlr_output_state *state);
static void createmon(struct wl_listener *listener, void *data);
static void createnotify(struct wl_listener *listener, void *data);
static void configurepointer(struct libinput_device *device);
static void createpointer(struct wlr_pointer *pointer);
static void createpointerconstraint(struct wl_listener *listener, void *data);
static void createpopup(struct wl_listener *listener, void *data);
static void cursorconstrain(struct wlr_pointer_constraint_v1 *constraint);
static void cursorframe(struct wl_listener *listener, void *data);
static void cursorwarptohint(void);
static void destroydecoration(struct wl_listener *listener, void *data);
static void destroydragicon(struct wl_listener *listener, void *data);
static void destroyidleinhibitor(struct wl_listener *listener, void *data);
static void destroylayersurfacenotify(struct wl_listener *listener, void *data);
static void destroylock(SessionLock *lock, int unlocked);
static void destroylocksurface(struct wl_listener *listener, void *data);
static void destroynotify(struct wl_listener *listener, void *data);
static void destroypointer(struct wl_listener *listener, void *data);
static void destroypointerconstraint(struct wl_listener *listener, void *data);
static void destroysessionlock(struct wl_listener *listener, void *data);
static void destroykeyboardgroup(struct wl_listener *listener, void *data);
static Monitor *dirtomon(enum wlr_direction dir);
static void focusclient(Client *c, int lift);
static void focusmon(const Arg *arg);
static void focusdir(const Arg *arg);
static int swapdir(const Arg *arg);
static void swaptiled(Client *a, Client *b);
static int dwindle_move_to_edge(Client *a, Client *b, DwindleEdge edge);
static Client *focustop(Monitor *m);
static void fullscreennotify(struct wl_listener *listener, void *data);
static void gpureset(struct wl_listener *listener, void *data);
static void handlesig(int signo);
static void inputdevice(struct wl_listener *listener, void *data);
static int keybinding(uint32_t mods, xkb_keysym_t sym, uint32_t keycode);
static void keypress(struct wl_listener *listener, void *data);
static void keypressmod(struct wl_listener *listener, void *data);
static int keyrepeat(void *data);
static void killclient(const Arg *arg);
static void locksession(struct wl_listener *listener, void *data);
static void mapnotify(struct wl_listener *listener, void *data);
static void maximizenotify(struct wl_listener *listener, void *data);
static void motionabsolute(struct wl_listener *listener, void *data);
static void motionnotify(uint32_t time, struct wlr_input_device *device, double sx,
		double sy, double sx_unaccel, double sy_unaccel);
static void motionrelative(struct wl_listener *listener, void *data);
static void moveresize(const Arg *arg);
static void outputmgrapply(struct wl_listener *listener, void *data);
static void outputmgrapplyortest(struct wlr_output_configuration_v1 *config, int test);
static void outputmgrtest(struct wl_listener *listener, void *data);
static void pointerfocus(Client *c, struct wlr_surface *surface,
		double sx, double sy, uint32_t time);
static void printstatus(void);
static void powermgrsetmode(struct wl_listener *listener, void *data);
static void quit(const Arg *arg);
static void rendermon(struct wl_listener *listener, void *data);
static void requestdecorationmode(struct wl_listener *listener, void *data);
static void requeststartdrag(struct wl_listener *listener, void *data);
static void requestmonstate(struct wl_listener *listener, void *data);
static void resize(Client *c, struct wlr_box geo, int interact);
static void resizeclient(int grow, uint32_t axis, int amount, int unit);
static void resizeclientset(uint32_t axis, int amount, int unit);
static void moveclient(int direction, int amount);
static void splitclient(int kind);
static void run(char *startup_cmd);
static void setcursor(struct wl_listener *listener, void *data);
static void setcursorshape(struct wl_listener *listener, void *data);
static void setfloating(Client *c, int floating);
static void setfullscreen(Client *c, int fullscreen);
static void setlayout(const Arg *arg);
static void setmon(Client *c, Monitor *m, uint32_t newtags);
static void settags(Client *c, uint32_t newtags);
static void setpsel(struct wl_listener *listener, void *data);
static void setsel(struct wl_listener *listener, void *data);
static void setup(void);
static void spawn(const Arg *arg);
static void startdrag(struct wl_listener *listener, void *data);
static void tag(const Arg *arg);
static void tagmon(const Arg *arg);
static void dwindle(Monitor *m);
static void togglefloating(const Arg *arg);
static void togglefullscreen(const Arg *arg);
static void togglegaps(const Arg *arg);
static void toggletag(const Arg *arg);
static void toggleview(const Arg *arg);
static void unlocksession(struct wl_listener *listener, void *data);
static void unmaplayersurfacenotify(struct wl_listener *listener, void *data);
static void unmapnotify(struct wl_listener *listener, void *data);
static void updatemons(struct wl_listener *listener, void *data);
static void updatetitle(struct wl_listener *listener, void *data);
static void urgent(struct wl_listener *listener, void *data);
static void view(const Arg *arg);
static void viewshift(const Arg *arg);
static void tagshift(const Arg *arg);
static void togglecanvas(const Arg *arg);
void canvas_layout(Monitor *m);
void canvaspan(const Arg *arg);
static void movecenter(const Arg *arg);
static void virtualkeyboard(struct wl_listener *listener, void *data);
static void virtualpointer(struct wl_listener *listener, void *data);
static Monitor *xytomon(double x, double y);
static void xytonode(double x, double y, struct wlr_surface **psurface,
		Client **pc, LayerSurface **pl, double *nx, double *ny);

/* variables */
static pid_t child_pid = -1;
static int locked;
static void *exclusive_focus;
static struct wl_display *dpy;
static struct wl_event_loop *event_loop;
static struct wlr_backend *backend;
static struct wlr_scene *scene;
static struct wlr_scene_tree *layers[NUM_LAYERS];
static struct wlr_scene_tree *drag_icon;
/* Map from ZWLR_LAYER_SHELL_* constants to Lyr* enum */
static const int layermap[] = { LyrBg, LyrBottom, LyrTop, LyrOverlay };
static struct wlr_renderer *drw;
static struct wlr_allocator *alloc;
static struct wlr_compositor *compositor;
static struct wlr_session *session;

static struct wlr_xdg_shell *xdg_shell;
static struct wlr_xdg_activation_v1 *activation;
static struct wlr_xdg_decoration_manager_v1 *xdg_decoration_mgr;
static struct wl_list clients; /* tiling order */
static struct wl_list fstack;  /* focus order */
static struct wlr_idle_notifier_v1 *idle_notifier;
static struct wlr_idle_inhibit_manager_v1 *idle_inhibit_mgr;
static struct wlr_layer_shell_v1 *layer_shell;
static struct wlr_output_manager_v1 *output_mgr;
static struct wlr_virtual_keyboard_manager_v1 *virtual_keyboard_mgr;
static struct wlr_virtual_pointer_manager_v1 *virtual_pointer_mgr;
static struct wlr_cursor_shape_manager_v1 *cursor_shape_mgr;
static struct wlr_output_power_manager_v1 *power_mgr;

static struct wlr_pointer_constraints_v1 *pointer_constraints;
static struct wlr_relative_pointer_manager_v1 *relative_pointer_mgr;
static struct wlr_pointer_constraint_v1 *active_constraint;

static struct wlr_cursor *cursor;
static struct wlr_xcursor_manager *cursor_mgr;

static struct wlr_scene_rect *root_bg;
static struct wlr_session_lock_manager_v1 *session_lock_mgr;
static struct wlr_scene_rect *locked_bg;
static struct wlr_session_lock_v1 *cur_lock;

static struct wlr_seat *seat;
static KeyboardGroup *kb_group;
static unsigned int cursor_mode;
static Client *grabc;
static int grabcx, grabcy; /* move offset or resize start cursor position */
static uint32_t resize_edges; /* WLR_EDGE_* being dragged in a floating resize */
static struct wlr_box resize_orig; /* geometry at the start of a resize */
static int resize_preserve_ratio; /* Shift: keep floating aspect ratio */
static uint32_t tile_resize_edges; /* WLR_EDGE_* dragged in CurTileResize */
static int tile_resize_x, tile_resize_y; /* last cursor position */
static Monitor *panmon; /* monitor whose canvas a CurCanvasPan drag moves */

/* Tile-drag preselect recomputes every motion event while cursor_mode ==
 CurTileDrag edge == EDGE_NONE means "dead centre of target, do a plain
 swap on release"." */
static Client *preselect_target;
static DwindleEdge preselect_edge;
static struct wlr_scene_rect *preselect_indicator;

/* Tile drag keeps the tile's size while following the cursor, like Sway's
 * floating-modifier drag. The original box is restored when the drop misses. */
static struct wlr_box tiledrag_orig_geom;

static struct wlr_output_layout *output_layout;
static struct wlr_box sgeom;
static struct wl_list mons;
static struct wl_list pointers; /* Pointer.link */
static struct wl_list keyboard_groups; /* KeyboardGroup.link */
static Monitor *selmon;

/* global event handlers */
static struct wl_listener cursor_axis = {.notify = axisnotify};
static struct wl_listener cursor_button = {.notify = buttonpress};
static struct wl_listener cursor_frame = {.notify = cursorframe};
static struct wl_listener cursor_motion = {.notify = motionrelative};
static struct wl_listener cursor_motion_absolute = {.notify = motionabsolute};
static struct wl_listener gpu_reset = {.notify = gpureset};
static struct wl_listener layout_change = {.notify = updatemons};
static struct wl_listener new_idle_inhibitor = {.notify = createidleinhibitor};
static struct wl_listener new_input_device = {.notify = inputdevice};
static struct wl_listener new_virtual_keyboard = {.notify = virtualkeyboard};
static struct wl_listener new_virtual_pointer = {.notify = virtualpointer};
static struct wl_listener new_pointer_constraint = {.notify = createpointerconstraint};
static struct wl_listener new_output = {.notify = createmon};
static struct wl_listener new_xdg_toplevel = {.notify = createnotify};
static struct wl_listener new_xdg_popup = {.notify = createpopup};
static struct wl_listener new_xdg_decoration = {.notify = createdecoration};
static struct wl_listener new_layer_surface = {.notify = createlayersurface};
static struct wl_listener output_mgr_apply = {.notify = outputmgrapply};
static struct wl_listener output_mgr_test = {.notify = outputmgrtest};
static struct wl_listener output_power_mgr_set_mode = {.notify = powermgrsetmode};
static struct wl_listener request_activate = {.notify = urgent};
static struct wl_listener request_cursor = {.notify = setcursor};
static struct wl_listener request_set_psel = {.notify = setpsel};
static struct wl_listener request_set_sel = {.notify = setsel};
static struct wl_listener request_set_cursor_shape = {.notify = setcursorshape};
static struct wl_listener request_start_drag = {.notify = requeststartdrag};
static struct wl_listener start_drag = {.notify = startdrag};
static struct wl_listener new_session_lock = {.notify = locksession};

#ifdef XWAYLAND
static void activatex11(struct wl_listener *listener, void *data);
static void associatex11(struct wl_listener *listener, void *data);
static void commitx11(struct wl_listener *listener, void *data);
static void configurex11(struct wl_listener *listener, void *data);
static void createnotifyx11(struct wl_listener *listener, void *data);
static void dissociatex11(struct wl_listener *listener, void *data);
static void override_redirectx11(struct wl_listener *listener, void *data);
static void requestclosex11(struct wl_listener *listener, void *data);
static void requestminimizex11(struct wl_listener *listener, void *data);
static void requestmovex11(struct wl_listener *listener, void *data);
static void requestresizex11(struct wl_listener *listener, void *data);
static void setclassx11(struct wl_listener *listener, void *data);
static void setdecorationsx11(struct wl_listener *listener, void *data);
static void setgeometryx11(struct wl_listener *listener, void *data);
static void sethints(struct wl_listener *listener, void *data);
static void setwindowtypex11(struct wl_listener *listener, void *data);
static void xwaylandready(struct wl_listener *listener, void *data);
static struct wl_listener new_xwayland_surface = {.notify = createnotifyx11};
static struct wl_listener xwayland_ready = {.notify = xwaylandready};
static struct wlr_xwayland *xwayland;
#endif

static struct wl_event_source *status_idle;
static void status_collect(Monitor *m, MonitorStatus *status);
static void status_flush(void *data);

/* Runtime config */

static Config cfg;
static struct wl_event_source *cfg_watch_src;
static const char *custom_cfg_path;
static int debug_logging; /* -d: keep debug logging across config reloads */
static int key_mode_changed; /* a binding switched modal mode */

#include "config.h"

/* attempt to encapsulate suck into one file */
#include "mono/client.h"
#include "mono/ipc.h"
#include "mono/ext.h"
#include "mono/animation.h"

/* Domain implementation units. These are included, not linked
 * separately, so statics and the test harness keep working. */
#include "dwindle.c"
#include "canvas.c"
#include "window.c"
#include "output.c"
#include "input.c"
#include "status.c"
#include "actions.c"
#include "xwayland.c"



void
cleanup(void)
{
	if (status_idle) {
		wl_event_source_remove(status_idle);
		status_idle = NULL;
	}
	config_watch_stop(cfg_watch_src);
	cfg_watch_src = NULL;
#ifdef XWAYLAND
	wlr_xwayland_destroy(xwayland);
	xwayland = NULL;
#endif
	cleanuplisteners();
	wl_display_destroy_clients(dpy);
	if (child_pid > 0) {
		kill(-child_pid, SIGTERM);
		waitpid(child_pid, NULL, 0);
	}
	config_autostart_stop();
	wlr_xcursor_manager_destroy(cursor_mgr);

	destroykeyboardgroup(&kb_group->destroy, NULL);

	/* If it's not destroyed manually, it will cause a use-after-free of wlr_seat.
	 * Destroy it until it's fixed on the wlroots side */
	wlr_backend_destroy(backend);

	wl_display_destroy(dpy);
	/* Destroy after the wayland display (when the monitors are already destroyed)
	   to avoid destroying them with an invalid scene output. */
	/* Unmapping during teardown leaves closing snapshots behind */
	anim_cleanup();
	wlr_scene_node_destroy(&scene->tree.node);

	config_finish(&cfg);
	/* Last, since key bindings call into Lua until input is torn down */
	if (g_L) {
		lua_close(g_L);
		g_L = NULL;
	}
}

void
cleanuplisteners(void)
{
	wl_list_remove(&cursor_axis.link);
	wl_list_remove(&cursor_button.link);
	wl_list_remove(&cursor_frame.link);
	wl_list_remove(&cursor_motion.link);
	wl_list_remove(&cursor_motion_absolute.link);
	wl_list_remove(&gpu_reset.link);
	wl_list_remove(&new_idle_inhibitor.link);
	wl_list_remove(&layout_change.link);
	wl_list_remove(&new_input_device.link);
	wl_list_remove(&new_virtual_keyboard.link);
	wl_list_remove(&new_virtual_pointer.link);
	wl_list_remove(&new_pointer_constraint.link);
	wl_list_remove(&new_output.link);
	wl_list_remove(&new_xdg_toplevel.link);
	wl_list_remove(&new_xdg_decoration.link);
	wl_list_remove(&new_xdg_popup.link);
	wl_list_remove(&new_layer_surface.link);
	wl_list_remove(&output_mgr_apply.link);
	wl_list_remove(&output_mgr_test.link);
	wl_list_remove(&output_power_mgr_set_mode.link);
	wl_list_remove(&request_activate.link);
	wl_list_remove(&request_cursor.link);
	wl_list_remove(&request_set_psel.link);
	wl_list_remove(&request_set_sel.link);
	wl_list_remove(&request_set_cursor_shape.link);
	wl_list_remove(&request_start_drag.link);
	wl_list_remove(&start_drag.link);
	wl_list_remove(&new_session_lock.link);
#ifdef XWAYLAND
	wl_list_remove(&new_xwayland_surface.link);
	wl_list_remove(&xwayland_ready.link);
#endif
}

void
gpureset(struct wl_listener *listener, void *data)
{
	struct wlr_renderer *old_drw = drw;
	struct wlr_allocator *old_alloc = alloc;
	struct Monitor *m;
	if (!(drw = fx_renderer_create(backend)))
		die("couldn't recreate renderer");

	if (!(alloc = wlr_allocator_autocreate(backend, drw)))
		die("couldn't recreate allocator");

	wl_list_remove(&gpu_reset.link);
	wl_signal_add(&drw->events.lost, &gpu_reset);

	wlr_compositor_set_renderer(compositor, drw);

	wl_list_for_each(m, &mons, link) {
		wlr_output_init_render(m->wlr_output, alloc, drw);
	}

	wlr_allocator_destroy(old_alloc);
	wlr_renderer_destroy(old_drw);
}

void
handlesig(int signo)
{
	if (signo == SIGCHLD)
		while (waitpid(-1, NULL, WNOHANG) > 0);
	else if (signo == SIGINT || signo == SIGTERM)
		quit(NULL);
}

void
run(char *startup_cmd)
{
	/* Add a Unix socket to the Wayland display. */
	const char *socket = wl_display_add_socket_auto(dpy);
	if (!socket)
		die("startup: display_add_socket_auto");
	setenv("WAYLAND_DISPLAY", socket, 1);

	/* Start the backend. This will enumerate outputs and inputs, become the DRM
	 * master, etc */
	if (!wlr_backend_start(backend))
		die("startup: backend_start");

	/* Now that the socket exists and the backend is started, run the startup command */
	if (startup_cmd) {
		int piperw[2];
		if (pipe(piperw) < 0)
			die("startup: pipe:");
		if ((child_pid = fork()) < 0)
			die("startup: fork:");
		if (child_pid == 0) {
			setsid();
			dup2(piperw[0], STDIN_FILENO);
			close(piperw[0]);
			close(piperw[1]);
			execl("/bin/sh", "/bin/sh", "-c", startup_cmd, NULL);
			die("startup: execl:");
		}
		dup2(piperw[1], STDOUT_FILENO);
		close(piperw[1]);
		close(piperw[0]);
	}

	/* Mark stdout as non-blocking as to avoid the startup script
	 * causing mono to freeze when a user neither closes stdin
	 * nor consumes standard input in their startup script */

	if (fd_set_nonblock(STDOUT_FILENO) < 0)
		close(STDOUT_FILENO);

	printstatus();

	/* Launch autostart commands now that the socket is live and the backend
	 * is running. Commands run sequentially in a detached child process so
	 * the compositor never blocks. */
	config_autostart_run(cfg.autostart, cfg.nautostart);

	/* At this point the outputs are initialized, choose initial selmon based on
	 * cursor position, and set default cursor image. Keep the monitor
	 * updatemons() already selected when the cursor starts outside the
	 * layout (e.g. an output placed at a non-zero monitor-rule position). */
	Monitor *cursor_mon = xytomon(cursor->x, cursor->y);
	if (cursor_mon)
		selmon = cursor_mon;

	wlr_cursor_warp_closest(cursor, NULL, cursor->x, cursor->y);
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");

	/* Run the Wayland event loop. This does not return until you exit the
	 * compositor. Starting the backend rigged up all of the necessary event
	 * loop configuration to listen to libinput events, DRM events, generate
	 * frame events at the refresh rate, and so on. */
	wl_display_run(dpy);
}

/* Config hot reload callback is fired by the inotify watcher */

static void
on_config_reload(Config *newcfg, void *ud)
{
	/* static: Config parts are large; reloads never nest */
	static CfgMonitorRule oldrules[CFG_MAX_MONITORS];
	static CfgAutostart added[CFG_MAX_AUTOSTART];
	int noldrules = cfg.nmonitors, nadded = 0, i, j;
	int gaps_switched = !cfg.appearance.gaps != !newcfg->appearance.gaps;
	Monitor *m;
	Client *c, *focused = selmon ? focustop(selmon) : NULL;
	Pointer *p;
	(void)ud;

	/* Autostart only the commands this reload adds; the others still run */
	for (i = 0; i < newcfg->nautostart; i++) {
		for (j = 0; j < cfg.nautostart; j++)
			if (!strcmp(newcfg->autostart[i].cmd, cfg.autostart[j].cmd))
				break;
		if (j == cfg.nautostart)
			added[nadded++] = newcfg->autostart[i];
	}
	memcpy(oldrules, cfg.monitors, sizeof(oldrules));
	config_finish(&cfg);
	cfg = *newcfg;
	memset(newcfg, 0, sizeof(*newcfg));
	key_mode_changed = 0;
	if (debug_logging)
		cfg.log_level = WLR_DEBUG;
	wlr_log_init(cfg.log_level, NULL);

	/* Input. Every keyboard group (including virtual keyboards) must get
	 * the new keymap, and held-key repeat state points into the old keymap. */
	struct xkb_keymap *keymap = config_compile_keyboard_keymap(&cfg.input);
	KeyboardGroup *group;
	wl_list_for_each(group, &keyboard_groups, link) {
		struct wlr_keyboard *keyboard = &group->wlr_group->keyboard;

		group->nsyms = 0;
		if (group->key_repeat_source)
			wl_event_source_timer_update(group->key_repeat_source, 0);
		wlr_keyboard_set_repeat_info(keyboard,
				cfg.input.repeat_rate, cfg.input.repeat_delay);
		if (keymap)
			wlr_keyboard_set_keymap(keyboard, keymap);
	}
	if (keymap) {
		struct wlr_keyboard *keyboard = &kb_group->wlr_group->keyboard;

		wlr_seat_set_keyboard(seat, keyboard);
		wlr_seat_keyboard_notify_modifiers(seat, &keyboard->modifiers);
		xkb_keymap_unref(keymap);
	}
	wl_list_for_each(p, &pointers, link)
		configurepointer(p->device);

	/* Re-apply a monitor rule only if it changed, so runtime layout
	 * switches survive unrelated edits */
	wl_list_for_each(m, &mons, link) {
		const CfgMonitorRule *r = monrule(m->wlr_output, cfg.monitors, cfg.nmonitors);
		struct wlr_output_state state;

		if (monrule_equal(r, monrule(m->wlr_output, oldrules, noldrules)))
			continue;
		wlr_output_state_init(&state);
		applymonrule(m, r, &state);
		wlr_output_commit_state(m->wlr_output, &state);
		wlr_output_state_finish(&state);
		/* updatemons() keeps disabled outputs out of the layout */
		if (m->wlr_output->enabled)
			placemon(m, r);
	}

	/* Palette changes must repaint existing scene nodes, not only new clients. */
	if (root_bg)
		wlr_scene_rect_set_color(root_bg, cfg.appearance.root_color);
	wl_list_for_each(c, &clients, link) {
		if (client_is_unmanaged(c))
			continue;
		if (c->isurgent)
			client_set_border_color(c, cfg.appearance.inner_urgent_color,
				cfg.appearance.outer_urgent_color);
		else if (c == focused)
			client_set_border_color(c, cfg.appearance.inner_focus_color,
				cfg.appearance.outer_focus_color);
		else
			client_set_border_color(c, cfg.appearance.inner_border_color,
				cfg.appearance.outer_border_color);

		/* Fullscreen and client-decorated windows keep their (zero) borders */
		if (c->isfullscreen || client_is_csd(c)
				|| (c->ibw == cfg.appearance.inner_border_px
				&& c->obw == cfg.appearance.outer_border_px))
			continue;
		c->ibw = cfg.appearance.inner_border_px;
		c->obw = cfg.appearance.outer_border_px;
		c->bw = c->ibw + c->obw;
		/* Drop the canvas transform; arrange() below re-applies it */
		canvas_restore(c);
		resize(c, c->geom, 0);
	}
	wl_list_for_each(m, &mons, link) {
		if (m->fullscreen_bg)
			wlr_scene_rect_set_color(m->fullscreen_bg, cfg.appearance.fullscreen_bg);
		/* Follow the config when gaps switch between zero and non-zero;
		 * otherwise keep each monitor's togglegaps state */
		if (gaps_switched)
			m->gaps = cfg.appearance.gaps > 0;
		arrange(m);
	}
	if (nadded)
		config_autostart_run(added, nadded);
	printstatus();
}

void
setup(void)
{
	int drm_fd, i, sig[] = {SIGCHLD, SIGINT, SIGTERM, SIGPIPE};
	struct sigaction sa = {.sa_flags = SA_RESTART, .sa_handler = handlesig};
	sigemptyset(&sa.sa_mask);

	for (i = 0; i < (int)LENGTH(sig); i++)
		sigaction(sig[i], &sa, NULL);

	/* Load config before anything else so all settings are ready */
	{
		char cfgpath[1024];
		const char *path;
		int debug_override = debug_logging; /* set by -d flag in main() */
		if (custom_cfg_path)
			path = custom_cfg_path;
		else {
			config_resolve_path(cfgpath, sizeof(cfgpath));
			path = cfgpath;
		}
		fprintf(stderr, "monograph config: loading '%s'\n", path);
		if (config_load(path, &cfg) < 0)
			die("failed to load config from '%s'", path);
		if (debug_override)
			cfg.log_level = WLR_DEBUG;
	}

	wlr_log_init(cfg.log_level, NULL);

	/* The Wayland display is managed by libwayland. It handles accepting
	 * clients from the Unix socket, managing Wayland globals, and so on and so forth */
	dpy = wl_display_create();
	event_loop = wl_display_get_event_loop(dpy);
	ipc_init();
	workspaces_init();

	/* Start the inotify config watcher */

	{
		char cfgpath[1024];
		const char *path = custom_cfg_path;
		if (!path) {
			config_resolve_path(cfgpath, sizeof(cfgpath));
			path = cfgpath;
		}
		cfg_watch_src = config_watch_start(event_loop, path,
		                                    on_config_reload, NULL);
	}

	/* The backend is a wlroots feature which abstracts the underlying input and
	 * output hardware. The autocreate option will choose the most suitable
	 * backend based on the current environment, such as opening an X11 window
	 * if an X11 server is running. */
	if (!(backend = wlr_backend_autocreate(event_loop, &session)))
		die("couldn't create backend");

	/* Initialize the scene graph used to lay out windows */
	scene = wlr_scene_create();
	root_bg = wlr_scene_rect_create(&scene->tree, 0, 0, cfg.appearance.root_color);
	for (i = 0; i < NUM_LAYERS; i++)
		layers[i] = wlr_scene_tree_create(&scene->tree);
	drag_icon = wlr_scene_tree_create(&scene->tree);
	wlr_scene_node_place_below(&drag_icon->node, &layers[LyrBlock]->node);

	{
		static const float preselect_color[4] = {0.25f, 0.25f, 0.25f, 0.25f};
		preselect_indicator = wlr_scene_rect_create(layers[LyrOverlay], 0, 0, preselect_color);
		wlr_scene_node_set_enabled(&preselect_indicator->node, false);
	}

	/* Autocreates a renderer, either Pixman, GLES2 or Vulkan for us. The user
	 * can also specify a renderer using the WLR_RENDERER env var.
	 * The renderer is responsible for defining the various pixel formats it
	 * supports for shared memory, this configures that for clients. */
	if (!(drw = fx_renderer_create(backend)))
		die("couldn't create renderer");
	wl_signal_add(&drw->events.lost, &gpu_reset);

	/* Create shm, drm and linux_dmabuf interfaces by ourselves.
	 * The simplest way is to call:
	 *      wlr_renderer_init_wl_display(drw);
	 * but we need to create the linux_dmabuf interface manually to integrate it
	 * with wlr_scene. */
	wlr_renderer_init_wl_shm(drw, dpy);

	if (wlr_renderer_get_texture_formats(drw, WLR_BUFFER_CAP_DMABUF)) {
		wlr_drm_create(dpy, drw);
		wlr_scene_set_linux_dmabuf_v1(scene,
				wlr_linux_dmabuf_v1_create_with_renderer(dpy, 5, drw));
	}

	if ((drm_fd = wlr_renderer_get_drm_fd(drw)) >= 0 && drw->features.timeline
			&& backend->features.timeline)
		wlr_linux_drm_syncobj_manager_v1_create(dpy, 1, drm_fd);

	/* Autocreates an allocator for us.
	 * The allocator is the bridge between the renderer and the backend. It
	 * handles the buffer creation, allowing wlroots to render onto the
	 * screen */
	if (!(alloc = wlr_allocator_autocreate(backend, drw)))
		die("couldn't create allocator");

	/* This creates some hands-off wlroots interfaces. The compositor is
	 * necessary for clients to allocate surfaces and the data device manager
	 * handles the clipboard. Each of these wlroots interfaces has room for you
	 * to dig your fingers in and play with their behavior if you want. Note that
	 * the clients cannot set the selection directly without compositor approval,
	 * see the setsel() function. */
	compositor = wlr_compositor_create(dpy, 6, drw);
	wlr_subcompositor_create(dpy);
	wlr_data_device_manager_create(dpy);
	wlr_export_dmabuf_manager_v1_create(dpy);
	wlr_screencopy_manager_v1_create(dpy);
	wlr_data_control_manager_v1_create(dpy);
	wlr_ext_data_control_manager_v1_create(dpy, 1);
	wlr_primary_selection_v1_device_manager_create(dpy);
	wlr_viewporter_create(dpy);
	wlr_single_pixel_buffer_manager_v1_create(dpy);
	wlr_fractional_scale_manager_v1_create(dpy, 1);
	wlr_presentation_create(dpy, backend, 2);
	wlr_alpha_modifier_v1_create(dpy);

	/* Initializes the interface used to implement urgency hints */
	activation = wlr_xdg_activation_v1_create(dpy);
	wl_signal_add(&activation->events.request_activate, &request_activate);

	wlr_scene_set_gamma_control_manager_v1(scene, wlr_gamma_control_manager_v1_create(dpy));

	power_mgr = wlr_output_power_manager_v1_create(dpy);
	wl_signal_add(&power_mgr->events.set_mode, &output_power_mgr_set_mode);

	/* Creates an output layout, which is a wlroots utility for working with an
	 * arrangement of screens in a physical layout. */
	output_layout = wlr_output_layout_create(dpy);
	wl_signal_add(&output_layout->events.change, &layout_change);

    wlr_xdg_output_manager_v1_create(dpy, output_layout);

	/* Configure a listener to be notified when new outputs are available on the
	 * backend. */
	wl_list_init(&mons);
	wl_list_init(&snapshots);
	wl_list_init(&pointers);
	wl_list_init(&keyboard_groups);
	wl_signal_add(&backend->events.new_output, &new_output);

	/* Set up our client lists, the xdg-shell and the layer-shell. The xdg-shell is a
	 * Wayland protocol which is used for application windows. For more
	 * detail on shells, refer to the article:
	 *
	 * https://drewdevault.com/2018/07/29/Wayland-shells.html
	 */
	wl_list_init(&clients);
	wl_list_init(&fstack);

	xdg_shell = wlr_xdg_shell_create(dpy, 6);
	wl_signal_add(&xdg_shell->events.new_toplevel, &new_xdg_toplevel);
	wl_signal_add(&xdg_shell->events.new_popup, &new_xdg_popup);

	layer_shell = wlr_layer_shell_v1_create(dpy, 3);
	wl_signal_add(&layer_shell->events.new_surface, &new_layer_surface);

	idle_notifier = wlr_idle_notifier_v1_create(dpy);

	idle_inhibit_mgr = wlr_idle_inhibit_v1_create(dpy);
	wl_signal_add(&idle_inhibit_mgr->events.new_inhibitor, &new_idle_inhibitor);

	session_lock_mgr = wlr_session_lock_manager_v1_create(dpy);
	wl_signal_add(&session_lock_mgr->events.new_lock, &new_session_lock);
	locked_bg = wlr_scene_rect_create(layers[LyrBlock], sgeom.width, sgeom.height,
			(float [4]){0.1f, 0.1f, 0.1f, 1.0f});
	wlr_scene_node_set_enabled(&locked_bg->node, 0);

	/* Use decoration protocols to negotiate server-side decorations */
	wlr_server_decoration_manager_set_default_mode(
			wlr_server_decoration_manager_create(dpy),
			WLR_SERVER_DECORATION_MANAGER_MODE_SERVER);
	xdg_decoration_mgr = wlr_xdg_decoration_manager_v1_create(dpy);
	wl_signal_add(&xdg_decoration_mgr->events.new_toplevel_decoration, &new_xdg_decoration);

	pointer_constraints = wlr_pointer_constraints_v1_create(dpy);
	wl_signal_add(&pointer_constraints->events.new_constraint, &new_pointer_constraint);

	relative_pointer_mgr = wlr_relative_pointer_manager_v1_create(dpy);

	/*
	 * Creates a cursor, which is a wlroots utility for tracking the cursor
	 * image shown on screen.
	 */
	cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(cursor, output_layout);

	/* Creates an xcursor manager, another wlroots utility which loads up
	 * Xcursor themes to source cursor images from and makes sure that cursor
	 * images are available at all scale factors on the screen (necessary for
	 * HiDPI support). Scaled cursors will be loaded with each output. */
	cursor_mgr = wlr_xcursor_manager_create(NULL, 24);
	setenv("XCURSOR_SIZE", "24", 1);

	/*
	 * wlr_cursor *only* displays an image on screen. It does not move around
	 * when the pointer moves. However, we can attach input devices to it, and
	 * it will generate aggregate events for all of them. In these events, we
	 * can choose how we want to process them, forwarding them to clients and
	 * moving the cursor around. More detail on this process is described in
	 * https://drewdevault.com/2018/07/17/Input-handling-in-wlroots.html
	 *
	 * And more comments are sprinkled throughout the notify functions above.
	 */
	wl_signal_add(&cursor->events.motion, &cursor_motion);
	wl_signal_add(&cursor->events.motion_absolute, &cursor_motion_absolute);
	wl_signal_add(&cursor->events.button, &cursor_button);
	wl_signal_add(&cursor->events.axis, &cursor_axis);
	wl_signal_add(&cursor->events.frame, &cursor_frame);

	cursor_shape_mgr = wlr_cursor_shape_manager_v1_create(dpy, 1);
	wl_signal_add(&cursor_shape_mgr->events.request_set_shape, &request_set_cursor_shape);

	/*
	 * Configures a seat, which is a single "seat" at which a user sits and
	 * operates the computer. This conceptually includes up to one keyboard,
	 * pointer, touch, and drawing tablet device. We also rig up a listener to
	 * let us know when new input devices are available on the backend.
	 */
	wl_signal_add(&backend->events.new_input, &new_input_device);
	virtual_keyboard_mgr = wlr_virtual_keyboard_manager_v1_create(dpy);
	wl_signal_add(&virtual_keyboard_mgr->events.new_virtual_keyboard,
			&new_virtual_keyboard);
	virtual_pointer_mgr = wlr_virtual_pointer_manager_v1_create(dpy);
    wl_signal_add(&virtual_pointer_mgr->events.new_virtual_pointer,
            &new_virtual_pointer);

	seat = wlr_seat_create(dpy, "seat0");
	wl_signal_add(&seat->events.request_set_cursor, &request_cursor);
	wl_signal_add(&seat->events.request_set_selection, &request_set_sel);
	wl_signal_add(&seat->events.request_set_primary_selection, &request_set_psel);
	wl_signal_add(&seat->events.request_start_drag, &request_start_drag);
	wl_signal_add(&seat->events.start_drag, &start_drag);

	kb_group = createkeyboardgroup();
	wl_list_init(&kb_group->destroy.link);

	output_mgr = wlr_output_manager_v1_create(dpy);
	wl_signal_add(&output_mgr->events.apply, &output_mgr_apply);
	wl_signal_add(&output_mgr->events.test, &output_mgr_test);

	/* Make sure XWayland clients don't connect to the parent X server,
	 * e.g when running in the x11 backend or the wayland backend and the
	 * compositor has Xwayland support */
	unsetenv("DISPLAY");
#ifdef XWAYLAND
	/*
	 * Initialise the XWayland X server.
	 * It will be started when the first X client is started.
	 */
	if ((xwayland = wlr_xwayland_create(dpy, compositor, 1))) {
		wl_signal_add(&xwayland->events.ready, &xwayland_ready);
		wl_signal_add(&xwayland->events.new_surface, &new_xwayland_surface);

		setenv("DISPLAY", xwayland->display_name, 1);
	} else {
		fprintf(stderr, "failed to setup XWayland X server, continuing without it\n");
	}
#endif
}

int
main(int argc, char *argv[])
{
	char *startup_cmd = NULL;
	int c;

	while ((c = getopt(argc, argv, "c:s:hdv")) != -1) {
		switch (c) {
		case 'c':
		{
			struct stat st;
			if (stat(optarg, &st) < 0) {
				if (errno == ENOENT)
					die("error: config file '%s' does not exist", optarg);
				die("error: config file '%s': %s", optarg, strerror(errno));
			}
			if (S_ISDIR(st.st_mode))
				die("error: config file '%s' is a directory, expected a regular file", optarg);
			if (access(optarg, R_OK) < 0)
				die("error: config file '%s' is not readable (permission denied)", optarg);
			custom_cfg_path = optarg;
			break;
		}
		case 's':
			startup_cmd = optarg;
			break;
		case 'd':
			debug_logging = 1;
			cfg.log_level = WLR_DEBUG; /* override before setup() */
			break;
		case 'v':
			die("monograph " VERSION);
		default:
			goto usage;
		}
	}
	if (optind < argc)
		goto usage;

	/* Wayland requires XDG_RUNTIME_DIR for creating its communications socket */
	if (!getenv("XDG_RUNTIME_DIR"))
		die("XDG_RUNTIME_DIR must be set");
	setup();
	run(startup_cmd);
	cleanup();
	return EXIT_SUCCESS;

usage:
	die("Usage: %s [-v] [-d] [-s startup command] [-c config file]", argv[0]);
}
