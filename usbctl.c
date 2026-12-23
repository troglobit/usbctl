/* usbctl.c  --  Operate on USB devices from user space.
 *
 * Copyright (C) 2000-2003  Johannes Erdfelt <johannes@erdfelt.com>
 * Copyright (C) 2005-2026  Joachim Wiberg <troglobit@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses/>.
 */

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <libusb.h>

#define PATH_USBFS "/dev/bus/usb"
#define PATH_SYSFS "/sys/bus/usb/devices"
#define PATH_DRIVER "/sys/bus/usb/drivers/usb"

/* Seconds to keep a port powered off, for the device to lose its charge */
#define CYCLE_DELAY 2

/* Character device major of USB device nodes, see devices.txt in the kernel */
#define USB_DEVICE_MAJOR 189

/* Colours of the tree */
#define SGR_RESET  "\033[0m"
#define SGR_BOLD   "\033[1m"
#define SGR_DIM    "\033[2m"
#define SGR_GREEN  "\033[32m"
#define SGR_CYAN   "\033[36m"

/* Unless told with -C or -M, only when writing to a terminal */
static int color = -1;

/* Branches of the tree: to a device, to the last device, and past one */
static const char *twig[] = { "|- ", "`- ", "|  " };

/* The device, or devices, to operate on.  Unset fields match anything. */
struct match {
	int bus, addr;
	int vid, pid;
	const char *port;
	const char *serial;
};

static int usage(int code)
{
	printf("Usage: usbctl [OPTION...] [COMMAND]\n"
	       "\n"
	       "Commands, case insensitive:\n"
	       "  tree                  List devices by how they are connected, the default\n"
	       "  show                  List devices with their device nodes, one per line\n"
	       "  monitor               Show devices as they are connected and removed\n"
	       "  status                Show if a device is bus or self powered\n"
	       "  reset                 Reset a device\n"
	       "  reprobe               Unbind a device from its drivers and bind it again\n"
	       "  cycle                 Power cycle the port a device is connected to\n"
	       "  deauth                Take a device out of use, as if it was unplugged\n"
	       "  auth                  Put a device back in use\n"
	       "\n"
	       "All but tree, show and monitor need a device: -d, -D, -p, -s, or a\n"
	       "device node in $DEVICE.\n"
	       "\n"
	       "Options:\n"
	       "  -d, --find=VID[/PID]  Operate on all devices matching VendorID/ProductID\n"
	       "  -D, --device=PATH     Operate on this device, " PATH_USBFS "/BBB/DDD\n"
	       "  -p, --port=PORT       Operate on the device in this port, e.g. 3-1.4\n"
	       "  -s, --serial=SERIAL   Operate on the device with this serial number\n"
	       "  -C, --color           Colors in the tree, also when not writing to a terminal\n"
	       "  -M, --no-color        No colors in the tree\n"
	       "  -v, --verbose         Make show also list serial number and descriptors\n"
	       "  -x, --debug           Enable libusb debug messages, repeat for more\n"
	       "  -h, --help            Show this help text\n"
	       "  -V, --version         Show program version\n"
	       "\n"
	       "Bug report address: https://github.com/troglobit/usbctl/issues\n"
	       "Project home page:  https://github.com/troglobit/usbctl\n");

	return code;
}

static void print_endpoint(const struct libusb_endpoint_descriptor *endpoint)
{
	static const char *typeattr[] = { "Control", "Isochronous", "Bulk", "Interrupt" };
	static const char *syncattr[] = { "None", "Asynchronous", "Adaptive", "Synchronous" };
	static const char *usage[] = { "Data", "Feedback", "Implicit feedback Data", "(reserved)" };
	static const char *hb[] = { "1x", "2x", "3x", "(?\?)" };

	printf("    Endpoint Descriptor EP%u%s\n",
	       endpoint->bEndpointAddress & 0x0f,
	       (endpoint->bEndpointAddress & 0x80) ? "IN" : "OUT");
	printf("      bLength:          %5u\n", endpoint->bLength);
	printf("      bDescriptorType:  %5u\n", endpoint->bDescriptorType);
	printf("      bEndpointAddress:  0x%02X EP%u %s\n",
	       endpoint->bEndpointAddress,
	       endpoint->bEndpointAddress & 0x0f,
	       (endpoint->bEndpointAddress & 0x80) ? "IN" : "OUT");
	printf("      bmAttributes:      0x%02X\n"
	       "        Transfer Type:      %s\n"
	       "        Synch Type:         %s\n"
	       "        Usage Type:         %s\n",
	       endpoint->bmAttributes,
	       typeattr[endpoint->bmAttributes & 3],
	       syncattr[(endpoint->bmAttributes >> 2) & 3],
	       usage[(endpoint->bmAttributes >> 4) & 3]);
	printf("      wMaxPacketSize:  0x%04X %s %d bytes\n",
	       endpoint->wMaxPacketSize,
	       hb[(endpoint->wMaxPacketSize >> 11) & 3],
	       endpoint->wMaxPacketSize & 0x3ff);
	printf("      bInterval:        %5u ms\n", endpoint->bInterval);

	/* only for audio endpoints */
	if (endpoint->bLength == 9) {
		printf("      bRefresh:         %5u\n", endpoint->bRefresh);
		printf("      bSynchAddress:    %5u\n", endpoint->bSynchAddress);
	}
}

static void print_altsetting(const struct libusb_interface_descriptor *interface)
{
	int i;

	printf("    bInterfaceNumber:   %5u\n", interface->bInterfaceNumber);
	printf("    bAlternateSetting:  %5u\n", interface->bAlternateSetting);
	printf("    bInterfaceClass:    %5u\n", interface->bInterfaceClass);
	printf("    bInterfaceSubClass: %5u\n", interface->bInterfaceSubClass);
	printf("    bInterfaceProtocol: %5u\n", interface->bInterfaceProtocol);
	printf("    iInterface:         %5u\n", interface->iInterface);
	printf("    bNumEndpoints:      %5u\n", interface->bNumEndpoints);

	for (i = 0; i < interface->bNumEndpoints; i++)
		print_endpoint(&interface->endpoint[i]);
}

static void print_interface(const struct libusb_interface *interface)
{
	int i;

	for (i = 0; i < interface->num_altsetting; i++)
		print_altsetting(&interface->altsetting[i]);
}

static void print_configuration(const struct libusb_config_descriptor *config)
{
	int i;

	printf("  wTotalLength:         %5u\n", config->wTotalLength);
	printf("  bNumInterfaces:       %5u\n", config->bNumInterfaces);
	printf("  bConfigurationValue:  %5u\n", config->bConfigurationValue);
	printf("  iConfiguration:       %5u\n", config->iConfiguration);
	printf("  bmAttributes:          0x%02X\n", config->bmAttributes);
	if (config->bmAttributes & 0x40)
		printf("      Self Powered\n");
	if (config->bmAttributes & 0x20)
		printf("      Remote Wakeup\n");
	printf("  MaxPower:             %5u mA\n", config->MaxPower * 2);

	for (i = 0; i < config->bNumInterfaces; i++)
		print_interface(&config->interface[i]);
}

/* Device node, in a static buffer */
static const char *devnode(libusb_device *dev)
{
	static char path[sizeof(PATH_USBFS) + 10];

	snprintf(path, sizeof(path), PATH_USBFS "/%03d/%03d",
		 libusb_get_bus_number(dev), libusb_get_device_address(dev));

	return path;
}

/*
 * Name of the device in sysfs, which is also its port path.  Root hubs
 * are usbBUS, all other devices BUS-PORT[.PORT ...].  The interfaces
 * and ports of a root hub use BUS-0 as prefix instead, that is the name
 * returned when intf is set.
 */
static char *sysname(libusb_device *dev, int intf, char *buf, size_t len)
{
	int bus = libusb_get_bus_number(dev);
	uint8_t port[7];
	int i, num, pos;

	num = libusb_get_port_numbers(dev, port, sizeof(port));
	if (num <= 0) {
		snprintf(buf, len, intf ? "%d-0" : "usb%d", bus);
		return buf;
	}

	pos = snprintf(buf, len, "%d-", bus);
	for (i = 0; i < num && pos < (int)len; i++)
		pos += snprintf(&buf[pos], len - pos, "%s%d", i ? "." : "", port[i]);

	return buf;
}

/*
 * Read a sysfs attribute of the device, without trailing whitespace.
 * Strings come from the device, so control characters are replaced to
 * keep a hostile one from sending escape sequences to the terminal.
 */
static char *sysattr(libusb_device *dev, const char *attr, char *buf, size_t len)
{
	char path[PATH_MAX], name[32];
	unsigned char *ptr;
	size_t end;
	FILE *fp;

	snprintf(path, sizeof(path), PATH_SYSFS "/%s/%s", sysname(dev, 0, name, sizeof(name)), attr);
	fp = fopen(path, "r");
	if (!fp)
		return NULL;

	if (!fgets(buf, len, fp)) {
		buf = NULL;
	} else {
		/* Some devices pad their strings with spaces */
		end = strlen(buf);
		while (end > 0 && isspace((unsigned char)buf[end - 1]))
			buf[--end] = 0;

		for (ptr = (unsigned char *)buf; *ptr; ptr++) {
			/* C1 controls are 0xC2 0x80-0x9F in UTF-8 */
			if (ptr[0] == 0xc2 && ptr[1] >= 0x80 && ptr[1] <= 0x9f)
				ptr[0] = ptr[1] = '?';
			else if (iscntrl(*ptr))
				*ptr = '?';
		}
	}
	fclose(fp);

	return buf;
}

/*
 * Kernel driver bound to the first interface.  libusb can only tell if
 * there is one, and only for a device it can open, so ask sysfs.
 */
static char *driver_name(libusb_device *dev, char *buf, size_t len)
{
	struct libusb_config_descriptor *cfg;
	char path[PATH_MAX], link[PATH_MAX];
	char name[32];
	ssize_t rc;
	char *ptr;

	if (libusb_get_active_config_descriptor(dev, &cfg))
		return NULL;

	/* Nothing says a device has to have an interface */
	if (!cfg->bNumInterfaces || !cfg->interface[0].num_altsetting) {
		libusb_free_config_descriptor(cfg);
		return NULL;
	}

	snprintf(path, sizeof(path), PATH_SYSFS "/%s:%d.%d/driver",
		 sysname(dev, 1, name, sizeof(name)), cfg->bConfigurationValue,
		 cfg->interface[0].altsetting[0].bInterfaceNumber);
	libusb_free_config_descriptor(cfg);

	rc = readlink(path, link, sizeof(link) - 1);
	if (rc <= 0)
		return NULL;
	link[rc] = 0;

	ptr = strrchr(link, '/');
	ptr = ptr ? ptr + 1 : link;
	if (strlen(ptr) >= len)
		return NULL;

	return strcpy(buf, ptr);
}

/* Driver, IDs and strings.  The strings are from sysfs, no need for root */
static void print_ident(libusb_device *dev)
{
	struct libusb_device_descriptor desc;
	char str[256];

	libusb_get_device_descriptor(dev, &desc);

	if (driver_name(dev, str, sizeof(str)))
		printf("Driver:%s ", str);
	printf("ID:%04X/%04X/%04X", desc.idVendor, desc.idProduct, desc.bcdDevice);
	if (sysattr(dev, "manufacturer", str, sizeof(str)))
		printf(" %s", str);
	if (sysattr(dev, "product", str, sizeof(str)))
		printf(" - %s", str);
	printf("\n");
}

static void print_device(libusb_device *dev, int verbose)
{
	struct libusb_device_descriptor desc;
	struct libusb_config_descriptor *cfg;
	char str[256];
	int i;

	printf("%s Port:%s ", devnode(dev), sysname(dev, 0, str, sizeof(str)));
	print_ident(dev);

	if (!verbose)
		return;

	if (sysattr(dev, "serial", str, sizeof(str)))
		printf("  Serial Number: %s\n", str);

	libusb_get_device_descriptor(dev, &desc);
	for (i = 0; i < desc.bNumConfigurations; i++) {
		if (libusb_get_config_descriptor(dev, i, &cfg)) {
			printf("  Couldn't retrieve descriptors\n");
			continue;
		}

		print_configuration(cfg);
		libusb_free_config_descriptor(cfg);
	}
}

/*
 * Neither a reset nor a control request to the device itself needs an
 * interface claimed, so the kernel drivers can stay bound.
 */
static libusb_device_handle *open_device(libusb_device *dev)
{
	libusb_device_handle *udev;
	int rc;

	rc = libusb_open(dev, &udev);
	if (rc) {
		warnx("%s: %s", devnode(dev), libusb_strerror(rc));
		return NULL;
	}

	return udev;
}

static int reset(libusb_device *dev)
{
	libusb_device_handle *udev = open_device(dev);
	int rc;

	if (!udev)
		return 1;

	rc = libusb_reset_device(udev);
	libusb_close(udev);
	if (rc) {
		warnx("%s: reset failed: %s", devnode(dev), libusb_strerror(rc));
		return 1;
	}

	printf("%s Reset OK\n", devnode(dev));

	return 0;
}

/* Standard GET_STATUS, every device answers it on ep0 */
static int status(libusb_device *dev)
{
	libusb_device_handle *udev = open_device(dev);
	unsigned char buf[2];
	int rc;

	if (!udev)
		return 1;

	rc = libusb_control_transfer(udev, LIBUSB_ENDPOINT_IN | LIBUSB_REQUEST_TYPE_STANDARD |
				     LIBUSB_RECIPIENT_DEVICE, LIBUSB_REQUEST_GET_STATUS,
				     0, 0, buf, sizeof(buf), 5000);
	libusb_close(udev);
	if (rc != sizeof(buf)) {
		warnx("%s: status failed: %s", devnode(dev),
		      rc < 0 ? libusb_strerror(rc) : "short read");
		return 1;
	}

	printf("%s Status:0x%02X%02X %s powered, remote wakeup %s\n", devnode(dev), buf[1], buf[0],
	       (buf[0] & 1) ? "self" : "bus",
	       (buf[0] & 2) ? "enabled" : "disabled");

	return 0;
}

static int sysattr_write(const char *path, const char *value)
{
	ssize_t len = strlen(value);
	int fd, rc = 0;

	fd = open(path, O_WRONLY);
	if (fd < 0)
		return -1;

	if (write(fd, value, len) != len)
		rc = -1;
	close(fd);

	return rc;
}

/*
 * Unbind the device from the usb device driver and bind it again.  This
 * takes all the interface drivers down with it, and when it comes back
 * the interfaces are probed again, also those that had no driver.
 */
static int reprobe(libusb_device *dev)
{
	char name[32];

	sysname(dev, 0, name, sizeof(name));
	if (sysattr_write(PATH_DRIVER "/unbind", name) && errno != ENODEV) {
		warn("%s: unbind failed", devnode(dev));
		return 1;
	}

	if (sysattr_write(PATH_DRIVER "/bind", name)) {
		warn("%s: bind failed", devnode(dev));
		return 1;
	}

	printf("%s Reprobe OK\n", devnode(dev));

	return 0;
}

/*
 * Power cycle the port the device is connected to, by way of the port's
 * disable attribute.  The kernel disconnects the device and asks the
 * hub to turn off power to the port.  Hubs without per-port power
 * switching ignore that, the device is still enumerated again.
 */
static int cycle(libusb_device *dev)
{
	libusb_device *hub = libusb_get_parent(dev);
	char path[PATH_MAX], intf[32], name[32];

	if (!hub) {
		warnx("%s: a root hub is not connected to a port", devnode(dev));
		return 1;
	}

	snprintf(path, sizeof(path), PATH_SYSFS "/%s:1.0/%s-port%d/disable",
		 sysname(hub, 1, intf, sizeof(intf)), sysname(hub, 0, name, sizeof(name)),
		 libusb_get_port_number(dev));

	if (sysattr_write(path, "1")) {
		if (errno == ENOENT)
			warnx("%s: no %s, needs Linux 6.0 or later", devnode(dev), path);
		else
			warn("%s: power off failed", devnode(dev));
		return 1;
	}

	sleep(CYCLE_DELAY);

	if (sysattr_write(path, "0")) {
		warn("%s: power on failed, port is still off", devnode(dev));
		return 1;
	}

	printf("%s Cycle OK\n", devnode(dev));

	return 0;
}

/*
 * A device that is not authorized stays on the bus, but the kernel
 * takes its configuration away and with that all its drivers.
 */
static int authorize(libusb_device *dev, int enable)
{
	char path[PATH_MAX], name[32];

	snprintf(path, sizeof(path), PATH_SYSFS "/%s/authorized", sysname(dev, 0, name, sizeof(name)));
	if (sysattr_write(path, enable ? "1" : "0")) {
		warn("%s: %s failed", devnode(dev), enable ? "auth" : "deauth");
		return 1;
	}

	printf("%s %s OK\n", devnode(dev), enable ? "Auth" : "Deauth");

	return 0;
}

static int auth(libusb_device *dev)
{
	return authorize(dev, 1);
}

static int deauth(libusb_device *dev)
{
	return authorize(dev, 0);
}

/* What to do with each matching device, for all commands but show */
static const struct {
	const char *name;
	int (*op)(libusb_device *dev);
} commands[] = {
	{ "status",  status  },
	{ "reset",   reset   },
	{ "reprobe", reprobe },
	{ "cycle",   cycle   },
	{ "auth",    auth    },
	{ "deauth",  deauth  },
};

static int matches(libusb_device *dev, const struct match *match)
{
	struct libusb_device_descriptor desc;
	char buf[256];

	if (match->bus && (libusb_get_bus_number(dev) != match->bus ||
			   libusb_get_device_address(dev) != match->addr))
		return 0;

	libusb_get_device_descriptor(dev, &desc);
	if (match->vid && desc.idVendor != match->vid)
		return 0;
	if (match->pid && desc.idProduct != match->pid)
		return 0;

	if (match->port && strcmp(match->port, sysname(dev, 0, buf, sizeof(buf))))
		return 0;
	if (match->serial && (!sysattr(dev, "serial", buf, sizeof(buf)) || strcmp(match->serial, buf)))
		return 0;

	return 1;
}

/* True if the device, or a hub it is connected through, matches */
static int matches_branch(libusb_device *dev, const struct match *match)
{
	for (; dev; dev = libusb_get_parent(dev)) {
		if (matches(dev, match))
			return 1;
	}

	return 0;
}

/* Order by bus and port path, a hub is followed by what is connected to it */
static int compare_port(const void *a, const void *b)
{
	libusb_device *x = *(libusb_device **)a;
	libusb_device *y = *(libusb_device **)b;
	uint8_t px[7], py[7];
	int nx, ny, i;

	if (libusb_get_bus_number(x) != libusb_get_bus_number(y))
		return libusb_get_bus_number(x) - libusb_get_bus_number(y);

	nx = libusb_get_port_numbers(x, px, sizeof(px));
	ny = libusb_get_port_numbers(y, py, sizeof(py));
	for (i = 0; i < nx && i < ny; i++) {
		if (px[i] != py[i])
			return px[i] - py[i];
	}

	return nx - ny;
}

static const char *sgr(const char *code)
{
	return color ? code : "";
}

/* Root hubs in bold and other hubs in cyan, to set them apart from devices */
static void print_node(libusb_device *dev)
{
	struct libusb_device_descriptor desc;
	int root = !libusb_get_parent(dev);
	const char *hl = "";
	char str[256];
	int speed;

	libusb_get_device_descriptor(dev, &desc);
	if (root)
		hl = sgr(SGR_BOLD);
	else if (desc.bDeviceClass == LIBUSB_CLASS_HUB)
		hl = sgr(SGR_CYAN);

	printf("%s%s%s", hl, sysname(dev, 0, str, sizeof(str)), sgr(SGR_RESET));

	printf(" %s%04x:%04x", sgr(SGR_DIM), desc.idVendor, desc.idProduct);
	if (sysattr(dev, "speed", str, sizeof(str))) {
		/* In Mbit/s, the only fraction is the 1.5 of low speed */
		speed = atoi(str);
		if (speed >= 1000)
			printf(" %dG", speed / 1000);
		else
			printf(" %sM", str);
	}
	printf("%s%s", sgr(SGR_RESET), hl);

	/* The manufacturer of a root hub is the kernel version, skip it */
	if (!root && sysattr(dev, "manufacturer", str, sizeof(str)))
		printf(" %s", str);
	if (sysattr(dev, "product", str, sizeof(str)))
		printf(" %s", str);
	printf("%s", sgr(SGR_RESET));

	if (driver_name(dev, str, sizeof(str)))
		printf(" %s[%s]%s", sgr(SGR_GREEN), str, sgr(SGR_RESET));
	printf("\n");
}

/* What is connected to the hub, the list is sorted with compare_port() */
static void print_tree(libusb_device **list, ssize_t num, libusb_device *hub, const char *indent)
{
	ssize_t i, last = -1;
	char next[64];

	for (i = 0; i < num; i++) {
		if (libusb_get_parent(list[i]) == hub)
			last = i;
	}

	for (i = 0; i <= last; i++) {
		if (libusb_get_parent(list[i]) != hub)
			continue;

		printf("%s%s%s%s", sgr(SGR_DIM), indent, twig[i == last], sgr(SGR_RESET));
		print_node(list[i]);

		snprintf(next, sizeof(next), "%s%s", indent, i == last ? "   " : twig[2]);
		print_tree(list, num, list[i], next);
	}
}

static int hotplug(libusb_context *ctx, libusb_device *dev, libusb_hotplug_event event, void *arg)
{
	char name[32];

	(void)ctx;
	if (!matches_branch(dev, arg))
		return 0;

	printf("%s %s Port:%s ", event == LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED ? "Add   " : "Remove",
	       devnode(dev), sysname(dev, 0, name, sizeof(name)));
	print_ident(dev);
	fflush(stdout);

	return 0;
}

/* Runs until interrupted */
static int monitor(libusb_context *ctx, struct match *match)
{
	int rc;

	rc = libusb_hotplug_register_callback(ctx, LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED |
					      LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT, 0,
					      LIBUSB_HOTPLUG_MATCH_ANY, LIBUSB_HOTPLUG_MATCH_ANY,
					      LIBUSB_HOTPLUG_MATCH_ANY, hotplug, match, NULL);
	while (!rc)
		rc = libusb_handle_events(ctx);

	warnx("Failed monitoring USB devices: %s", libusb_strerror(rc));

	return 1;
}

/* Order by bus and address, like the device nodes */
static int compare(const void *a, const void *b)
{
	libusb_device *x = *(libusb_device **)a;
	libusb_device *y = *(libusb_device **)b;

	if (libusb_get_bus_number(x) != libusb_get_bus_number(y))
		return libusb_get_bus_number(x) - libusb_get_bus_number(y);

	return libusb_get_device_address(x) - libusb_get_device_address(y);
}

/* Parse hex VID[/PID], also accepts the VID:PID form that lsusb prints */
static int parse_id(char *arg, int *vid, int *pid)
{
	unsigned long val;
	char *end;

	val = strtoul(arg, &end, 16);
	if (end == arg || val == 0 || val > 0xffff)
		return -1;
	*vid = val;

	if (*end == 0)
		return 0;
	if (*end != '/' && *end != ':')
		return -1;

	arg = end + 1;
	val = strtoul(arg, &end, 16);
	if (end == arg || *end != 0 || val > 0xffff)
		return -1;
	*pid = val;

	return 0;
}

/*
 * Bus and address of a USB device node.  They are encoded in the minor
 * number, so this works for a symlink to the node as well.
 */
static int parse_path(const char *path, int *bus, int *addr)
{
	struct stat st;

	if (stat(path, &st))
		return -1;
	if (!S_ISCHR(st.st_mode) || major(st.st_rdev) != USB_DEVICE_MAJOR)
		return -1;

	*bus  = minor(st.st_rdev) / 128 + 1;
	*addr = minor(st.st_rdev) % 128 + 1;

	return 0;
}

int main(int argc, char **argv)
{
	static const struct option long_options[] = {
		{ "find",    required_argument, NULL, 'd' },
		{ "device",  required_argument, NULL, 'D' },
		{ "port",    required_argument, NULL, 'p' },
		{ "serial",  required_argument, NULL, 's' },
		{ "color",   no_argument,       NULL, 'C' },
		{ "no-color", no_argument,      NULL, 'M' },
		{ "debug",   no_argument,       NULL, 'x' },
		{ "verbose", no_argument,       NULL, 'v' },
		{ "help",    no_argument,       NULL, 'h' },
		{ "version", no_argument,       NULL, 'V' },
		{ NULL, 0, NULL, 0 }
	};
	int (*op)(libusb_device *dev) = NULL;
	struct match match = { 0 };
	libusb_context *ctx;
	libusb_device **list;
	char *cmd = "tree";
	int verbose = 0;
	int result = 0;
	int debug = 0;
	int found = 0;
	int given;
	ssize_t i, num;
	size_t n;
	char *path;
	int show, tree;
	int c;

	while ((c = getopt_long(argc, argv, "Cd:D:hMp:s:vVx", long_options, NULL)) != -1) {
		switch (c) {
		case 'd':
			if (parse_id(optarg, &match.vid, &match.pid))
				errx(1, "%s: not a valid VID[/PID].", optarg);
			break;

		case 'D':
			if (parse_path(optarg, &match.bus, &match.addr))
				errx(1, "%s: not a USB device node.", optarg);
			break;

		case 'C':
			color = 1;
			break;

		case 'M':
			color = 0;
			break;

		case 'h':
			return usage(0);

		case 'p':
			match.port = optarg;
			break;

		case 's':
			match.serial = optarg;
			break;

		case 'v':
			verbose = 1;
			break;

		case 'V':
			puts("usbctl " VERSION);
			return 0;

		case 'x':
			debug++;
			break;

		default:
			return usage(1);
		}
	}

	if (optind < argc)
		cmd = argv[optind++];
	if (optind < argc)
		return usage(1);

	show = !strcasecmp(cmd, "show") || !strcasecmp(cmd, "display");
	for (n = 0; n < sizeof(commands) / sizeof(commands[0]); n++) {
		if (!strcasecmp(cmd, commands[n].name))
			op = commands[n].op;
	}
	tree = !strcasecmp(cmd, "tree");
	if (tree) {
		setlocale(LC_CTYPE, "");
		if (!strcmp(nl_langinfo(CODESET), "UTF-8")) {
			twig[0] = "├─ ";
			twig[1] = "└─ ";
			twig[2] = "│  ";
		}
		if (color < 0)
			color = isatty(STDOUT_FILENO) && !getenv("NO_COLOR");
	}
	if (!show && !tree && !op && strcasecmp(cmd, "monitor"))
		errx(1, "%s: no such command, try --help.", cmd);

	/*
	 * $DEVICE is how hotplug scripts were told which device to act
	 * on.  The name is generic enough to be in the environment for
	 * other reasons, so only trust it when it is a USB device node.
	 */
	given = match.bus || match.vid || match.port || match.serial;
	path = getenv("DEVICE");
	if (!given && path && !parse_path(path, &match.bus, &match.addr))
		given = 1;

	if (!given && op)
		errx(1, "%s needs a device, use -d, -D, -p, -s or $DEVICE.", cmd);

	c = libusb_init(&ctx);
	if (c)
		errx(1, "Failed initializing libusb: %s", libusb_strerror(c));

	/* Once for informational messages, twice for everything */
	if (debug)
		libusb_set_option(ctx, LIBUSB_OPTION_LOG_LEVEL,
				  debug > 1 ? LIBUSB_LOG_LEVEL_DEBUG : LIBUSB_LOG_LEVEL_INFO);

	if (!show && !tree && !op)
		return monitor(ctx, &match);

	num = libusb_get_device_list(ctx, &list);
	if (num < 0)
		errx(1, "Failed listing USB devices: %s", libusb_strerror(num));
	qsort(list, num, sizeof(list[0]), tree ? compare_port : compare);

	for (i = 0; i < num; i++) {
		libusb_device *hub = libusb_get_parent(list[i]);

		if (tree) {
			/* Top of a branch, print_tree() does the rest of it */
			if (!matches_branch(list[i], &match) || (hub && matches_branch(hub, &match)))
				continue;
			found++;

			print_node(list[i]);
			print_tree(list, num, list[i], "");
			continue;
		}

		if (!matches(list[i], &match))
			continue;
		found++;

		if (show)
			print_device(list[i], verbose);
		else
			result |= op(list[i]);
	}

	if (!found) {
		warnx("No matching USB device.");
		result = 1;
	}

	libusb_free_device_list(list, 1);
	libusb_exit(ctx);

	return result;
}

/**
 * Local Variables:
 *  c-file-style: "linux"
 *  indent-tabs-mode: t
 * End:
 */
