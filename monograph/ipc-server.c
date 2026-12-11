#include "dwl-ipc-unstable-v2-protocol.h"

/* Forward declarations for dwl.c static functions */

static void arrange(Monitor *m);
static void focusclient(Client *c, int lift);
static Client *focustop(Monitor *m);
static void printstatus(void);

/* globals  */

static struct wl_global *ipc_global = NULL;
/* Output subscriptions outlive the manager that created them. */
static struct wl_list ipc_outputs; /* IpcOutput.link; independent of managers */

typedef struct {
	struct wl_resource     *resource;
} IpcManager;

typedef struct {
	struct wl_resource     *resource;
	Monitor                *mon;
	uint32_t                event_mask;
	int                     state_sent;
	uint32_t                last_active;
	uint32_t                last_layout;
	uint32_t                last_fullscreen;
	uint32_t                last_floating;
	uint32_t                last_tag_state[TAGCOUNT];
	uint32_t                last_tag_clients[TAGCOUNT];
	uint32_t                last_tag_focused[TAGCOUNT];
	uint32_t                last_symbol_hash;
	uint32_t                last_title_hash;
	uint32_t                last_appid_hash;
	char                    last_mode[CFG_MAX_STRLEN];
	struct wl_list          link;     /* ipc_outputs */
} IpcOutput;

/* helpers  */

static uint32_t
ipc_hash_string(const char *s)
{
	uint32_t hash = 2166136261u;

	for (; s && *s; s++) {
		hash ^= (unsigned char)*s;
		hash *= 16777619u;
	}
	return hash;
}

/* Send the full state of monitor m to one IpcOutput resource.
 * Changed values only: a watcher that selected a narrow event mask should not
 * wake up because an unrelated field was refreshed. */
static void
ipc_send_output_state(IpcOutput *ipc_out)
{
	Monitor *m = ipc_out->mon;
	struct wl_resource *res = ipc_out->resource;
	Client *c = m->status.focused;
	uint32_t urg = m->status.urgent, sel_tags = m->status.selected;
	uint32_t mask = ipc_out->event_mask;
	/* Legacy clients do not set a mask. Keep sending the full state in
	 * every frame for them; explicit masks get change-only frames. */
	int first = !ipc_out->state_sent
		|| mask == ZDWL_IPC_OUTPUT_V2_EVENT_ALL;
	int dirty = 0;
	int tag;
	uint32_t focused;

	/* active */
	if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_ACTIVE) {
		uint32_t active = m == selmon ? 1 : 0;
		if (first || active != ipc_out->last_active) {
			zdwl_ipc_output_v2_send_active(res, active);
			ipc_out->last_active = active;
			dirty = 1;
		}
	}

	/* per-tag state */
	if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_TAGS) {
		for (tag = 0; tag < TAGCOUNT; tag++) {
			uint32_t tag_mask = 1u << tag;
			uint32_t state = ZDWL_IPC_OUTPUT_V2_TAG_STATE_NONE;
			uint32_t clients_on_tag = 0;

			/* Bitmask, as in dwl: a tag can be both active and urgent */
			if (m->tagset[m->seltags] & tag_mask)
				state |= ZDWL_IPC_OUTPUT_V2_TAG_STATE_ACTIVE;
			if (urg & tag_mask)
				state |= ZDWL_IPC_OUTPUT_V2_TAG_STATE_URGENT;
			clients_on_tag = m->status.counts[tag];

			focused = (sel_tags & tag_mask) ? 1 : 0;
			if (first
					|| state != ipc_out->last_tag_state[tag]
					|| clients_on_tag != ipc_out->last_tag_clients[tag]
					|| focused != ipc_out->last_tag_focused[tag]) {
				zdwl_ipc_output_v2_send_tag(res, tag, state,
						clients_on_tag, focused);
				ipc_out->last_tag_state[tag] = state;
				ipc_out->last_tag_clients[tag] = clients_on_tag;
				ipc_out->last_tag_focused[tag] = focused;
				dirty = 1;
			}
		}
	}

	/* layout index and symbol */
	if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_LAYOUT) {
		uint32_t i;

		for (i = 0; i < LENGTH(layouts); i++)
			if (&layouts[i] == m->lt[m->sellt])
				break;
		if (first || i != ipc_out->last_layout) {
			zdwl_ipc_output_v2_send_layout(res, i);
			ipc_out->last_layout = i;
			dirty = 1;
		}

		uint32_t symbol_hash = ipc_hash_string(m->ltsymbol);
		if (first || symbol_hash != ipc_out->last_symbol_hash) {
			zdwl_ipc_output_v2_send_layout_symbol(res, m->ltsymbol);
			ipc_out->last_symbol_hash = symbol_hash;
			dirty = 1;
		}
	}

	/* title/appid */
	if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_TITLE) {
		const char *title = c ? client_get_title(c) : "";
		uint32_t hash = ipc_hash_string(title);

		if (first || hash != ipc_out->last_title_hash) {
			zdwl_ipc_output_v2_send_title(res, title);
			ipc_out->last_title_hash = hash;
			dirty = 1;
		}
	}
	if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_APPID) {
		const char *appid = c ? client_get_appid(c) : "";
		uint32_t hash = ipc_hash_string(appid);

		if (first || hash != ipc_out->last_appid_hash) {
			zdwl_ipc_output_v2_send_appid(res, appid);
			ipc_out->last_appid_hash = hash;
			dirty = 1;
		}
	}

	/* fullscreen/floating */
	if (wl_resource_get_version(res) >= 2) {
		if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_FULLSCREEN) {
			uint32_t fullscreen = (c && c->isfullscreen) ? 1 : 0;
			if (first || fullscreen != ipc_out->last_fullscreen) {
				zdwl_ipc_output_v2_send_fullscreen(res, fullscreen);
				ipc_out->last_fullscreen = fullscreen;
				dirty = 1;
			}
		}
		if (mask & ZDWL_IPC_OUTPUT_V2_EVENT_FLOATING) {
			uint32_t floating = (c && c->isfloating) ? 1 : 0;
			if (first || floating != ipc_out->last_floating) {
				zdwl_ipc_output_v2_send_floating(res, floating);
				ipc_out->last_floating = floating;
				dirty = 1;
			}
		}
	}

	/* mode */
	if (wl_resource_get_version(res) >= 3
			&& (mask & ZDWL_IPC_OUTPUT_V2_EVENT_MODE)) {
		const char *mode = cfg.key_mode[0] ? cfg.key_mode : "default";

		if (first || strcmp(mode, ipc_out->last_mode)) {
			zdwl_ipc_output_v2_send_mode(res, mode);
			snprintf(ipc_out->last_mode, sizeof(ipc_out->last_mode),
					"%s", mode);
			dirty = 1;
		}
	}

	/* frame — signals end of this batch of events */
	if (dirty)
		zdwl_ipc_output_v2_send_frame(res);
	ipc_out->state_sent = 1;
}

/* Called instead of (or alongside) the old printstatus() */
static void
ipc_printstatus(void)
{
	IpcOutput *out;
	wl_list_for_each(out, &ipc_outputs, link)
		if (out->mon)
			ipc_send_output_state(out);
}

/* Detach outputs bound to a monitor that is being freed; their requests
 * become no-ops until the client destroys them */
static void
ipc_cleanupmon(Monitor *m)
{
	IpcOutput *out;
	wl_list_for_each(out, &ipc_outputs, link)
		if (out->mon == m)
			out->mon = NULL;
}

/* zdwl_ipc_output_v2 requests */

static void
ipc_output_handle_release(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

static void
ipc_output_handle_set_tags(struct wl_client *client, struct wl_resource *resource,
		uint32_t tagmask, uint32_t toggle_tagset)
{
	IpcOutput *out = wl_resource_get_user_data(resource);
	Monitor *m = out->mon;
	if (!m || !(tagmask &= TAGMASK)) return;

	if (toggle_tagset)
		m->seltags ^= 1;
	m->tagset[m->seltags] = tagmask & TAGMASK;
	focusclient(focustop(m), 1);
	arrange(m);
	printstatus();
}

static void
ipc_output_handle_set_client_tags(struct wl_client *client,
		struct wl_resource *resource, uint32_t and_tags, uint32_t xor_tags)
{
	IpcOutput *out = wl_resource_get_user_data(resource);
	Monitor *m = out->mon;
	Client *sel;
	uint32_t newtags;
	if (!m) return;

	sel = focustop(m);
	if (!sel) return;

	newtags = (sel->tags & and_tags) ^ xor_tags;
	settags(sel, newtags);
}

static void
ipc_output_handle_set_layout(struct wl_client *client,
		struct wl_resource *resource, uint32_t idx)
{
	IpcOutput *out = wl_resource_get_user_data(resource);
	Monitor *m = out->mon;
	if (!m || idx >= LENGTH(layouts)) return;

	m->lt[m->sellt] = &layouts[idx];
	snprintf(m->ltsymbol, sizeof(m->ltsymbol), "%s", layouts[idx].symbol);
	monitor_update_titlebars(m);
	arrange(m);
	printstatus();
}

static void
ipc_output_handle_set_events(struct wl_client *client,
		struct wl_resource *resource, uint32_t mask)
{
	IpcOutput *out = wl_resource_get_user_data(resource);
	Monitor *m = out->mon;

	out->event_mask = mask;
	/* Refresh the newly selected groups once, then send only changes. */
	out->state_sent = 0;
	if (m) {
		status_collect(m, &m->status);
		ipc_send_output_state(out);
	}
}

static const struct zdwl_ipc_output_v2_interface ipc_output_impl = {
	.release          = ipc_output_handle_release,
	.set_tags         = ipc_output_handle_set_tags,
	.set_client_tags  = ipc_output_handle_set_client_tags,
	.set_layout       = ipc_output_handle_set_layout,
	.set_events       = ipc_output_handle_set_events,
};

static void
ipc_output_destroy(struct wl_resource *resource)
{
	IpcOutput *out = wl_resource_get_user_data(resource);
	wl_list_remove(&out->link);
	free(out);
}

/* zdwl_ipc_manager_v2 requests */

static void
ipc_manager_handle_release(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

static void
ipc_manager_handle_get_output(struct wl_client *client, struct wl_resource *resource,
		uint32_t id, struct wl_resource *output_resource)
{
	struct wlr_output *wlr_out = wlr_output_from_resource(output_resource);
	Monitor *m = (wlr_out && wlr_out->data) ? wlr_out->data : NULL;

	IpcOutput *out = ecalloc(1, sizeof(*out));
	out->mon = m;
	out->event_mask = ZDWL_IPC_OUTPUT_V2_EVENT_ALL;
	out->resource = wl_resource_create(client, &zdwl_ipc_output_v2_interface,
			wl_resource_get_version(resource), id);
	if (!out->resource) {
		free(out);
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(out->resource, &ipc_output_impl,
			out, ipc_output_destroy);
	wl_list_insert(&ipc_outputs, &out->link);

	if (m) {
		status_collect(m, &m->status);
		ipc_send_output_state(out);
	}
}

static const struct zdwl_ipc_manager_v2_interface ipc_manager_impl = {
	.release    = ipc_manager_handle_release,
	.get_output = ipc_manager_handle_get_output,
};

static void
ipc_manager_destroy(struct wl_resource *resource)
{
	IpcManager *mgr = wl_resource_get_user_data(resource);
	free(mgr);
}

/* global bind */

static void
ipc_bind(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	IpcManager *mgr = ecalloc(1, sizeof(*mgr));
	mgr->resource = wl_resource_create(client, &zdwl_ipc_manager_v2_interface,
			version, id);
	if (!mgr->resource) {
		free(mgr);
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(mgr->resource, &ipc_manager_impl,
			mgr, ipc_manager_destroy);

	/* Announce tags and layouts */
	zdwl_ipc_manager_v2_send_tags(mgr->resource, TAGCOUNT);
	for (uint32_t i = 0; i < LENGTH(layouts); i++)
		zdwl_ipc_manager_v2_send_layout(mgr->resource, layouts[i].symbol);
}

static void
ipc_init(void)
{
	wl_list_init(&ipc_outputs);
	ipc_global = wl_global_create(dpy, &zdwl_ipc_manager_v2_interface,
			4, NULL, ipc_bind);
}
