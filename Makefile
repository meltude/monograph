.POSIX:
.SUFFIXES:

# Build configuration (was config.mk; inlined here).
_VERSION = 0.10
VERSION  = `git describe --tags --dirty 2>/dev/null || echo $(_VERSION)`

PKG_CONFIG = pkg-config

# paths
PREFIX = /usr/local
MANDIR = $(PREFIX)/share/man
DATDIR = $(PREFIX)/share

WLR_INCS = `$(PKG_CONFIG) --cflags wlroots-0.20`
WLR_LIBS = `$(PKG_CONFIG) --libs wlroots-0.20`

# Allow using an alternative wlroots installation
#WLR_INCS = -I/usr/include/pixman-1 -I/usr/include/elogind -I/usr/include/libdrm \
#	-I$(PWD)/wlroots/include
#WLR_LIBS = -Wl,-rpath,$(PWD)/wlroots/build -L$(PWD)/wlroots/build -lwlroots-0.19

#XWAYLAND =
#XLIBS =
# Uncomment to build XWayland support
XWAYLAND = -DXWAYLAND
XLIBS = xcb xcb-icccm

# lua
LUA_PKG = lua5.4

PKGS      = scenefx-0.5 wayland-server pixman-1 xkbcommon libinput $(LUA_PKG) $(XLIBS)

# Requires C11: _Alignas and anonymous unions in wlroots headers.
CC = cc

# POSIX mode supplies a built-in -O1; keep only explicitly supplied CFLAGS.
ifeq ($(origin CFLAGS),default)
CFLAGS =
endif

OPTFLAGS = -O2
DEBUGFLAGS = -g
BUILD_FLAGS = $(OPTFLAGS) $(DEBUGFLAGS) -Wall -Wextra -Wno-unused-parameter $(CFLAGS)

DWLCFLAGS = `$(PKG_CONFIG) --cflags $(PKGS)` $(WLR_INCS) \
	-Iinclude -Iconfig -Isrc -Iprotocols/generated -DWLR_USE_UNSTABLE -D_POSIX_C_SOURCE=200809L -DVERSION=\"$(VERSION)\" \
	$(XWAYLAND) -std=c11 $(BUILD_FLAGS)
LDLIBS    = `$(PKG_CONFIG) --libs $(PKGS)` $(WLR_LIBS) -lm $(LIBS)

SCANNER   = `$(PKG_CONFIG) --variable=wayland_scanner wayland-scanner`
PROTOCOLS = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)

SMSG_CFLAGS = `$(PKG_CONFIG) --cflags wayland-client` $(BUILD_FLAGS) -Itools/monoctl/include
SMSG_LDLIBS = `$(PKG_CONFIG) --libs wayland-client`

MONO_BUILD = build
SMSG_BUILD = tools/monoctl/build

all: $(MONO_BUILD)/monograph $(SMSG_BUILD)/monoctl

OBJCOPY = objcopy
STRIP = strip

.PHONY: all check check-headless performance release install-release clean install uninstall

release: all
	mkdir -p $(MONO_BUILD)/release $(SMSG_BUILD)/release
	$(OBJCOPY) --only-keep-debug $(MONO_BUILD)/monograph $(MONO_BUILD)/release/monograph.debug
	$(STRIP) --strip-unneeded -o $(MONO_BUILD)/release/monograph $(MONO_BUILD)/monograph
	$(OBJCOPY) --add-gnu-debuglink=$(MONO_BUILD)/release/monograph.debug $(MONO_BUILD)/release/monograph
	$(OBJCOPY) --only-keep-debug $(SMSG_BUILD)/monoctl $(SMSG_BUILD)/release/monoctl.debug
	$(STRIP) --strip-unneeded -o $(SMSG_BUILD)/release/monoctl $(SMSG_BUILD)/monoctl
	$(OBJCOPY) --add-gnu-debuglink=$(SMSG_BUILD)/release/monoctl.debug $(SMSG_BUILD)/release/monoctl

install-release: release
	$(MAKE) INSTALL_MONOGRAPH=$(MONO_BUILD)/release/monograph INSTALL_MONOCTL=$(SMSG_BUILD)/release/monoctl install

performance: $(MONO_BUILD)/test-performance
	$(MONO_BUILD)/test-performance performance

$(MONO_BUILD)/test-performance: tests/animation.c tests/bugs.h tests/performance.h tools/monoctl/include/dwl-ipc-unstable-v2-protocol.h $(MONO_BUILD)/monograph
	$(CC) $(DWLCFLAGS) -DMONO_PERFORMANCE -o $@ tests/animation.c $(MONO_BUILD)/util.o \
		$(MONO_BUILD)/parser.o $(MONO_BUILD)/workspace.o \
		$(MONO_BUILD)/dwl-ipc-unstable-v2-protocol.o \
		$(MONO_BUILD)/ext-workspace-v1-protocol.o $(LDFLAGS) $(LDLIBS) $(SMSG_LDLIBS) -Wl,--wrap=calloc,--wrap=free

check-headless: all $(MONO_BUILD)/test-headless-client
	python3 tests/headless.py $(MONO_BUILD)/monograph $(SMSG_BUILD)/monoctl $(MONO_BUILD)/test-headless-client

$(MONO_BUILD)/test-xdg-shell.h: $(PROTOCOLS)/stable/xdg-shell/xdg-shell.xml | $(MONO_BUILD)
	$(SCANNER) client-header $< $@

$(MONO_BUILD)/test-xdg-shell.c: $(PROTOCOLS)/stable/xdg-shell/xdg-shell.xml | $(MONO_BUILD)
	$(SCANNER) private-code $< $@

$(MONO_BUILD)/test-headless-client: tests/headless-client.c $(MONO_BUILD)/test-xdg-shell.h $(MONO_BUILD)/test-xdg-shell.c
	$(CC) $(SMSG_CFLAGS) -I$(MONO_BUILD) -o $@ tests/headless-client.c $(MONO_BUILD)/test-xdg-shell.c $(LDFLAGS) $(SMSG_LDLIBS)

check: $(MONO_BUILD)/test-animation $(MONO_BUILD)/test-parser $(MONO_BUILD)/test-monoctl
	$(MONO_BUILD)/test-animation
	$(MONO_BUILD)/test-parser
	$(MONO_BUILD)/test-monoctl

$(MONO_BUILD)/test-animation: tests/animation.c tests/bugs.h tools/monoctl/include/dwl-ipc-unstable-v2-protocol.h $(MONO_BUILD)/monograph
	$(CC) $(DWLCFLAGS) -o $@ tests/animation.c $(MONO_BUILD)/util.o \
		$(MONO_BUILD)/parser.o $(MONO_BUILD)/workspace.o \
		$(MONO_BUILD)/dwl-ipc-unstable-v2-protocol.o \
		$(MONO_BUILD)/ext-workspace-v1-protocol.o $(LDFLAGS) $(LDLIBS) $(SMSG_LDLIBS)

$(MONO_BUILD)/test-parser: tests/parser.c src/parser.c include/mono/parser.h | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ tests/parser.c $(LDFLAGS) $(LDLIBS)

$(MONO_BUILD)/test-monoctl: tests/monoctl.c tools/monoctl/src/main.c tools/monoctl/include/arg.h tools/monoctl/include/dwl-ipc-unstable-v2-protocol.h $(SMSG_BUILD)/dwl-ipc-unstable-v2-protocol.o | $(MONO_BUILD)
	$(CC) $(SMSG_CFLAGS) -o $@ tests/monoctl.c $(SMSG_BUILD)/dwl-ipc-unstable-v2-protocol.o $(LDFLAGS) $(SMSG_LDLIBS)

$(MONO_BUILD) $(SMSG_BUILD) protocols/generated:
	mkdir -p $@

$(MONO_BUILD)/monograph: $(MONO_BUILD)/main.o $(MONO_BUILD)/util.o \
	$(MONO_BUILD)/parser.o $(MONO_BUILD)/workspace.o \
	$(MONO_BUILD)/dwl-ipc-unstable-v2-protocol.o \
	$(MONO_BUILD)/ext-workspace-v1-protocol.o | $(MONO_BUILD)
	$(CC) $^ $(DWLCFLAGS) $(LDFLAGS) $(LDLIBS) -o $@

$(MONO_BUILD)/main.o: src/main.c src/dwindle.c src/canvas.c src/window.c \
	src/output.c src/input.c src/status.c src/actions.c src/xwayland.c \
	include/mono/client.h config/config.h include/mono/ipc.h \
	include/mono/actions.h include/mono/xwayland.h \
	protocols/generated/dwl-ipc-unstable-v2-protocol.h \
	include/mono/ext.h include/mono/animation.h include/mono/workspace.h protocols/generated/ext-workspace-v1-protocol.h \
	protocols/generated/cursor-shape-v1-protocol.h protocols/generated/pointer-constraints-unstable-v1-protocol.h \
	protocols/generated/wlr-layer-shell-unstable-v1-protocol.h \
	protocols/generated/wlr-output-power-management-unstable-v1-protocol.h protocols/generated/xdg-shell-protocol.h \
	include/mono/parser.h | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

$(MONO_BUILD)/util.o: src/util.c include/mono/util.h | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

$(MONO_BUILD)/workspace.o: src/workspace.c include/mono/workspace.h protocols/generated/ext-workspace-v1-protocol.h | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

$(MONO_BUILD)/parser.o: src/parser.c include/mono/parser.h | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

$(MONO_BUILD)/dwl-ipc-unstable-v2-protocol.o: protocols/generated/dwl-ipc-unstable-v2-protocol.c | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

$(MONO_BUILD)/ext-workspace-v1-protocol.o: protocols/generated/ext-workspace-v1-protocol.c | $(MONO_BUILD)
	$(CC) $(DWLCFLAGS) -o $@ -c $<

protocols/generated/cursor-shape-v1-protocol.h: $(PROTOCOLS)/staging/cursor-shape/cursor-shape-v1.xml | protocols/generated
	$(SCANNER) enum-header $< $@
protocols/generated/pointer-constraints-unstable-v1-protocol.h: $(PROTOCOLS)/unstable/pointer-constraints/pointer-constraints-unstable-v1.xml | protocols/generated
	$(SCANNER) enum-header $< $@
protocols/generated/wlr-layer-shell-unstable-v1-protocol.h: protocols/xml/wlr-layer-shell-unstable-v1.xml | protocols/generated
	$(SCANNER) enum-header $< $@
protocols/generated/wlr-output-power-management-unstable-v1-protocol.h: protocols/xml/wlr-output-power-management-unstable-v1.xml | protocols/generated
	$(SCANNER) server-header $< $@
protocols/generated/xdg-shell-protocol.h: $(PROTOCOLS)/stable/xdg-shell/xdg-shell.xml | protocols/generated
	$(SCANNER) server-header $< $@
protocols/generated/dwl-ipc-unstable-v2-protocol.h: protocols/xml/dwl-ipc-unstable-v2.xml | protocols/generated
	$(SCANNER) server-header $< $@
protocols/generated/dwl-ipc-unstable-v2-protocol.c: protocols/xml/dwl-ipc-unstable-v2.xml | protocols/generated
	$(SCANNER) private-code $< $@
protocols/generated/ext-workspace-v1-protocol.h: protocols/xml/ext-workspace-v1.xml | protocols/generated
	$(SCANNER) server-header $< $@
protocols/generated/ext-workspace-v1-protocol.c: protocols/xml/ext-workspace-v1.xml | protocols/generated
	$(SCANNER) private-code $< $@

tools/monoctl/include/dwl-ipc-unstable-v2-protocol.h: tools/monoctl/protocols/dwl-ipc-unstable-v2.xml
	$(SCANNER) client-header $< $@
tools/monoctl/include/dwl-ipc-unstable-v2-protocol.c: tools/monoctl/protocols/dwl-ipc-unstable-v2.xml
	$(SCANNER) private-code $< $@
$(SMSG_BUILD)/dwl-ipc-unstable-v2-protocol.o: tools/monoctl/include/dwl-ipc-unstable-v2-protocol.c | $(SMSG_BUILD)
	$(CC) $(SMSG_CFLAGS) -o $@ -c $<
$(SMSG_BUILD)/main.o: tools/monoctl/src/main.c tools/monoctl/include/dwl-ipc-unstable-v2-protocol.h tools/monoctl/include/arg.h | $(SMSG_BUILD)
	$(CC) $(SMSG_CFLAGS) -o $@ -c $<
$(SMSG_BUILD)/monoctl: $(SMSG_BUILD)/main.o $(SMSG_BUILD)/dwl-ipc-unstable-v2-protocol.o | $(SMSG_BUILD)
	$(CC) $^ $(SMSG_CFLAGS) $(LDFLAGS) $(SMSG_LDLIBS) -o $@

clean:
	rm -rf $(MONO_BUILD) $(SMSG_BUILD)
	rm -f monograph tools/monoctl/monoctl src/*.o protocols/generated/*.o \
		tools/monoctl/src/*.o tools/monoctl/include/*.o \
		tools/monoctl/include/*-protocol.h tools/monoctl/include/*-protocol.c \
		protocols/generated/*-protocol.h protocols/generated/*-protocol.c

INSTALL_MONOGRAPH = $(MONO_BUILD)/monograph
INSTALL_MONOCTL = $(SMSG_BUILD)/monoctl

install: all
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	cp -f $(INSTALL_MONOGRAPH) $(DESTDIR)$(PREFIX)/bin/monograph
	chmod 755 $(DESTDIR)$(PREFIX)/bin/monograph
	cp -f $(INSTALL_MONOCTL) $(DESTDIR)$(PREFIX)/bin/monoctl
	chmod 755 $(DESTDIR)$(PREFIX)/bin/monoctl
	mkdir -p $(DESTDIR)$(PREFIX)/share/wayland-sessions
	cp -f share/wayland-sessions/monograph.desktop \
		$(DESTDIR)$(PREFIX)/share/wayland-sessions/monograph.desktop
	chmod 644 $(DESTDIR)$(PREFIX)/share/wayland-sessions/monograph.desktop
	mkdir -p $(DESTDIR)/etc/monograph
	# keep an admin-edited config
	[ -e $(DESTDIR)/etc/monograph/config.lua ] || \
		cp examples/config.lua $(DESTDIR)/etc/monograph/config.lua

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/monograph
	rm -f $(DESTDIR)$(PREFIX)/bin/monoctl
	rm -f $(DESTDIR)$(PREFIX)/share/wayland-sessions/monograph.desktop
	rmdir $(DESTDIR)$(PREFIX)/share/wayland-sessions 2>/dev/null || true
	# only remove the config if it is still the unmodified example
	if cmp -s examples/config.lua $(DESTDIR)/etc/monograph/config.lua; then \
		rm -f $(DESTDIR)/etc/monograph/config.lua; fi
	rmdir $(DESTDIR)/etc/monograph 2>/dev/null || true

# Rebuild objects/tests when build defaults or dependency settings change.
$(MONO_BUILD)/main.o \
	$(MONO_BUILD)/util.o \
	$(MONO_BUILD)/parser.o \
	$(MONO_BUILD)/workspace.o \
	$(MONO_BUILD)/dwl-ipc-unstable-v2-protocol.o \
	$(MONO_BUILD)/ext-workspace-v1-protocol.o \
	$(SMSG_BUILD)/main.o \
	$(SMSG_BUILD)/dwl-ipc-unstable-v2-protocol.o \
	$(MONO_BUILD)/test-animation \
	$(MONO_BUILD)/test-parser \
	$(MONO_BUILD)/test-performance \
	$(MONO_BUILD)/test-monoctl \
	$(MONO_BUILD)/test-headless-client: Makefile
