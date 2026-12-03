# Wayland pointer-mode helper for 3Dconnexion SpaceMouse devices.
# Talks to spacenavd over AF_UNIX; libspnav is not required to build it.
PREFIX     ?= $(HOME)/.local
BINDIR     ?= $(PREFIX)/bin
LIBEXECDIR ?= $(PREFIX)/libexec
SRCDIR     ?= $(PREFIX)/src/spacemouse-pointer
CONFDIR    ?= $(HOME)/.config/spnav
CC         ?= gcc
CFLAGS     ?= -O2 -Wall -Wextra

.PHONY: all install install-config clean

all: spacemouse-pointer-daemon

spacemouse-pointer-daemon: src/spacemouse-pointer.c
	$(CC) $(CFLAGS) -o $@ $<

install: spacemouse-pointer-daemon
	mkdir -p $(LIBEXECDIR) $(BINDIR) $(SRCDIR)
	cp -f spacemouse-pointer-daemon $(LIBEXECDIR)/spacemouse-pointer-daemon
	chmod 755 $(LIBEXECDIR)/spacemouse-pointer-daemon
	cp -f bin/spacemouse-pointer $(BINDIR)/spacemouse-pointer
	chmod 755 $(BINDIR)/spacemouse-pointer
	cp -f src/spacemouse-pointer.c $(SRCDIR)/spacemouse-pointer.c

install-config:
	mkdir -p $(CONFDIR)
	test -f $(CONFDIR)/pointer.conf || cp config/pointer.conf $(CONFDIR)/pointer.conf
	test -f $(CONFDIR)/spnavrc || cp config/spnavrc $(CONFDIR)/spnavrc

clean:
	rm -f spacemouse-pointer-daemon
