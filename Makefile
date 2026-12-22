# Builds usbctl
# Copyright (C) 2005 Joachim Nilsson <jocke()vmlinux!org>
# Free to use under the terms of the GNU General Public License.

CFLAGS   ?= -g -O2
CPPFLAGS += -Wall -I.
LDLIBS   += -lusb

APPS      = usbctl
OBJS      = usbctl.o usbmisc.o usbext.o
JUNK      = *~ $(OBJS) $(APPS)

all: $(APPS)

usbctl: $(OBJS)

usbctl.o: usbmisc.h usbext.h
usbext.o: usbext.h error.h
usbmisc.o: usbmisc.h

clean:
	$(RM) $(JUNK)

.PHONY: all clean
