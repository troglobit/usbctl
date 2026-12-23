# Builds usbctl
# Copyright (C) 2005-2026  Joachim Wiberg <troglobit@gmail.com>
# Free to use under the terms of the GNU General Public License.

NAME      = usbctl
VERSION   = 0.1
PKG       = $(NAME)-$(VERSION)
ARCHIVE   = $(PKG).tar.gz

prefix   ?= /usr/local
bindir   ?= $(prefix)/bin
mandir   ?= $(prefix)/share/man

CFLAGS   ?= -g -O2
CPPFLAGS += -Wall -DVERSION=\"$(VERSION)\" $(shell pkg-config --cflags libusb-1.0)
LDLIBS   += $(shell pkg-config --libs libusb-1.0)

APPS      = usbctl
OBJS      = usbctl.o
JUNK      = *~ $(OBJS) $(APPS) $(ARCHIVE)

all: $(APPS)

usbctl: $(OBJS)

usbctl.o: Makefile

install: all
	install -d $(DESTDIR)$(bindir) $(DESTDIR)$(mandir)/man1
	install -m 0755 usbctl $(DESTDIR)$(bindir)/usbctl
	install -m 0644 doc/usbctl.1 $(DESTDIR)$(mandir)/man1/usbctl.1

uninstall:
	$(RM) $(DESTDIR)$(bindir)/usbctl $(DESTDIR)$(mandir)/man1/usbctl.1

# Release tarball of what is committed, not of the working tree
dist:
	git archive --prefix=$(PKG)/ -o $(ARCHIVE) HEAD

clean:
	$(RM) $(JUNK)

.PHONY: all install uninstall dist clean
