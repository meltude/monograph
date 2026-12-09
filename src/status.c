/* Included by src/main.c; do not compile separately. */

/* Status output for bars and IPC. */


static void
status_collect(Monitor *m, MonitorStatus *status)
{
	Client *c;
	memset(status, 0, sizeof(*status));
	status->focused = focustop(m);
	status->selected = status->focused ? status->focused->tags : 0;
	wl_list_for_each(c, &clients, link) {
		if (c->mon != m)
			continue;
		status->occupied |= c->tags;
		if (c->isurgent)
			status->urgent |= c->tags;
		for (int tag = 0; tag < TAGCOUNT; tag++)
			if (c->tags & (1u << tag))
				status->counts[tag]++;
	}
}


static void
status_emit(void)
{
	Monitor *m;
	Client *c;
	wl_list_for_each(m, &mons, link) {
		status_collect(m, &m->status);
		if ((c = m->status.focused)) {
			printf("%s title %s\n", m->wlr_output->name, client_get_title(c));
			printf("%s appid %s\n", m->wlr_output->name, client_get_appid(c));
			printf("%s fullscreen %d\n", m->wlr_output->name, c->isfullscreen);
			printf("%s floating %d\n", m->wlr_output->name, c->isfloating);
		} else {
			printf("%s title \n", m->wlr_output->name);
			printf("%s appid \n", m->wlr_output->name);
			printf("%s fullscreen \n", m->wlr_output->name);
			printf("%s floating \n", m->wlr_output->name);
		}

		printf("%s selmon %u\n", m->wlr_output->name, m == selmon);
		printf("%s tags %"PRIu32" %"PRIu32" %"PRIu32" %"PRIu32"\n",
			m->wlr_output->name, m->status.occupied, m->tagset[m->seltags], m->status.selected, m->status.urgent);
		printf("%s layout %s\n", m->wlr_output->name, m->ltsymbol);
		ext_workspace_printstatus(m);
	}
	fflush(stdout);
	ipc_printstatus();
}


static void
status_flush(void *data)
{
	status_idle = NULL;
	status_emit();
}


void
printstatus(void)
{
	if (!status_idle) {
		status_idle = wl_event_loop_add_idle(event_loop, status_flush, NULL);
		if (!status_idle)
			status_emit();
	}
}

