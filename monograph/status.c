/* Included by monograph/main.c; do not compile separately. */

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
status_tag_list(char *buf, size_t len, uint32_t mask)
{
	size_t off = 0;
	int first = 1;

	buf[0] = '\0';
	if (!mask) {
		snprintf(buf, len, "-");
		return;
	}
	for (int i = 0; i < TAGCOUNT; i++) {
		if (!(mask & (1u << i)))
			continue;
		int written = snprintf(buf + off, len - off, first ? "%d" : ",%d",
				i + 1);
		if (written < 0 || (size_t)written >= len - off)
			break;
		off += written;
		first = 0;
	}
}


static int
status_use_human(void)
{
	struct stat st;

	if (!strcmp(cfg.status_format, "human"))
		return 1;
	if (!strcmp(cfg.status_format, "dwl"))
		return 0;
	/* auto: terminals and redirected log files get readable lines; pipes
	 * (status bars) keep the machine-readable dwl protocol. */
	if (isatty(STDOUT_FILENO))
		return 1;
	return fstat(STDOUT_FILENO, &st) == 0 && S_ISREG(st.st_mode);
}


static void
status_human(Monitor *m, Client *c)
{
	char tags[64], occupied[64], urgent[64], line[1024];
	const char *mode = cfg.key_mode[0] ? cfg.key_mode : "default";

	status_tag_list(tags, sizeof(tags), m->tagset[m->seltags]);
	status_tag_list(occupied, sizeof(occupied), m->status.occupied);
	status_tag_list(urgent, sizeof(urgent), m->status.urgent);

	if (c) {
		snprintf(line, sizeof(line),
				"%s%s  tags=%s  occupied=%s  urgent=%s  layout=%s"
				"  mode=%s  fullscreen=%d  floating=%d"
				"  focused=%s  title=%s\n",
				m->wlr_output->name, m == selmon ? " [selmon]" : "",
				tags, occupied, urgent, m->ltsymbol, mode,
				c->isfullscreen, c->isfloating,
				client_get_appid(c), client_get_title(c));
	} else {
		snprintf(line, sizeof(line),
				"%s%s  tags=%s  occupied=%s  urgent=%s  layout=%s"
				"  mode=%s  focused=-\n",
				m->wlr_output->name, m == selmon ? " [selmon]" : "",
				tags, occupied, urgent, m->ltsymbol, mode);
	}

	if (!strcmp(line, m->status_text))
		return;
	snprintf(m->status_text, sizeof(m->status_text), "%s", line);
	fputs(line, stdout);
}


static void
status_emit(void)
{
	Monitor *m;
	Client *c;
	int human = status_use_human();

	wl_list_for_each(m, &mons, link) {
		status_collect(m, &m->status);
		if (human) {
			status_human(m, m->status.focused);
		} else if ((c = m->status.focused)) {
			printf("%s title %s\n", m->wlr_output->name, client_get_title(c));
			printf("%s appid %s\n", m->wlr_output->name, client_get_appid(c));
			printf("%s fullscreen %d\n", m->wlr_output->name, c->isfullscreen);
			printf("%s floating %d\n", m->wlr_output->name, c->isfloating);
			printf("%s selmon %u\n", m->wlr_output->name, m == selmon);
			printf("%s tags %"PRIu32" %"PRIu32" %"PRIu32" %"PRIu32"\n",
				m->wlr_output->name, m->status.occupied,
				m->tagset[m->seltags], m->status.selected,
				m->status.urgent);
			printf("%s layout %s\n", m->wlr_output->name, m->ltsymbol);
			printf("%s mode %s\n", m->wlr_output->name,
					cfg.key_mode[0] ? cfg.key_mode : "default");
		} else {
			printf("%s title \n", m->wlr_output->name);
			printf("%s appid \n", m->wlr_output->name);
			printf("%s fullscreen \n", m->wlr_output->name);
			printf("%s floating \n", m->wlr_output->name);
			printf("%s selmon %u\n", m->wlr_output->name, m == selmon);
			printf("%s tags %"PRIu32" %"PRIu32" %"PRIu32" %"PRIu32"\n",
				m->wlr_output->name, m->status.occupied,
				m->tagset[m->seltags], m->status.selected,
				m->status.urgent);
			printf("%s layout %s\n", m->wlr_output->name, m->ltsymbol);
			printf("%s mode %s\n", m->wlr_output->name,
					cfg.key_mode[0] ? cfg.key_mode : "default");
		}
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

