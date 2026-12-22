/* usbctl.c  --  Operate on USB devices from user space.
 *
 * Copyright (C) 2000-2003  Johannes Erdfelt <johannes@erdfelt.com>
 * Copyright (C) 2005       Joachim Nilsson <jocke()vmlinux!org>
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
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include <err.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <usb.h>

#include "usbmisc.h"

#define VERSION "0.1"

/* Character device major of USB device nodes, see devices.txt in the kernel */
#define USB_DEVICE_MAJOR 189

static int usage(int code)
{
	printf("Usage: usbctl [OPTION...] [SHOW|RESET|STATUS]\n"
	       "\n"
	       "Show, query the status of, or reset USB devices.\n"
	       "The command is case insensitive and defaults to SHOW.\n"
	       "RESET and STATUS need a device: -d, -D, or a device node in $DEVICE.\n"
	       "\n"
	       "  -d, --find=VID[/PID]  Operate on all devices matching VendorID/ProductID\n"
	       "  -D, --device=PATH     Operate on this device, " PATH_USBFS "/BBB/DDD\n"
	       "  -v, --verbose         Also show serial number and descriptors\n"
	       "  -x, --debug           Enable libusb debug messages, repeat for more\n"
	       "  -h, --help            Show this help text\n"
	       "  -V, --version         Show program version\n"
	       "\n"
	       "Bug report address: https://github.com/troglobit/usbctl/issues\n"
	       "Project home page:  https://github.com/troglobit/usbctl\n");

	return code;
}

static void print_endpoint(struct usb_endpoint_descriptor *endpoint)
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

static void print_altsetting(struct usb_interface_descriptor *interface)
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

static void print_interface(struct usb_interface *interface)
{
	int i;

	for (i = 0; i < interface->num_altsetting; i++)
		print_altsetting(&interface->altsetting[i]);
}

static void print_configuration(struct usb_config_descriptor *config)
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

static void print_device(struct usb_device *dev, int verbose)
{
	usb_dev_handle *udev;
	char description[256];
	char string[256];
	char driver[64];
	int ret, i;

	udev = usb_open(dev);
	if (udev) {
		i = snprintf(description, sizeof(description), "ID:%04X/%04X/%04X",
			     dev->descriptor.idVendor, dev->descriptor.idProduct,
			     dev->descriptor.bcdDevice);

		ret = usb_get_string_simple(udev, dev->descriptor.iManufacturer,
					    string, sizeof(string));
		if (ret > 0) {
			ret = snprintf(&description[i], sizeof(description) - i, " %s", string);
			i += ret;
		}

		ret = usb_get_string_simple(udev, dev->descriptor.iProduct,
					    string, sizeof(string));
		if (ret > 0) {
			ret = snprintf(&description[i], sizeof(description) - i, " - %s", string);
			i += ret;
		}

		string[0] = 0;
#ifdef LIBUSB_HAS_GET_DRIVER_NP
		if (dev->config &&
		    !usb_get_driver_np(udev, dev->config->interface->altsetting[0].bInterfaceNumber,
				       driver, sizeof(driver)))
			snprintf(string, sizeof(string), "Driver:%s ", driver);
#endif
		printf("%s/%s/%s Dev:%d %s%s\n", PATH_USBFS,
		       dev->bus->dirname, dev->filename,
		       dev->devnum, string, description);

		if (verbose && dev->descriptor.iSerialNumber) {
			ret = usb_get_string_simple(udev, dev->descriptor.iSerialNumber,
						    string, sizeof(string));
			if (ret > 0)
				printf("  Serial Number: %s\n", string);
		}

		usb_close(udev);
	}

	if (!verbose)
		return;

	if (!dev->config) {
		printf("  Couldn't retrieve descriptors\n");
		return;
	}

	for (i = 0; i < dev->descriptor.bNumConfigurations; i++)
		print_configuration(&dev->config[i]);
}

/* Clone dev and add it first in list */
static void list_add_clone(struct usb_device **list, struct usb_device *dev)
{
	struct usb_device *new = malloc(sizeof(*new));

	if (!new)
		err(1, "Failed allocating memory");

	*new = *dev;
	new->prev = NULL;
	new->next = *list;
	if (*list)
		(*list)->prev = new;
	*list = new;
}

/* A VID of zero matches all devices, a PID of zero all from that vendor */
static struct usb_device *find_devices(int vid, int pid)
{
	struct usb_bus *bus;
	struct usb_device *dev;
	struct usb_device *head = NULL;

	for (bus = usb_busses; bus; bus = bus->next) {
		for (dev = bus->devices; dev; dev = dev->next) {
			if (vid && dev->descriptor.idVendor != vid)
				continue;
			if (pid && dev->descriptor.idProduct != pid)
				continue;

			list_add_clone(&head, dev);
		}
	}

	return head;
}

static struct usb_device *locate_device(char *path)
{
	struct usb_device *dev = NULL;
	struct usb_device *match = get_usb_device(path);

	if (!match)
		errx(1, "%s: no such USB device.", path);

	list_add_clone(&dev, match);

	return dev;
}

static int reset(struct usb_device *dev, struct usb_dev_handle *udev)
{
	if (usb_reset(udev)) {
		warnx("%s/%s/%s: reset failed: %s", PATH_USBFS,
		      dev->bus->dirname, dev->filename, usb_strerror());
		return 1;
	}

	printf("%s/%s/%s Reset OK\n", PATH_USBFS, dev->bus->dirname, dev->filename);

	return 0;
}

/* Standard GET_STATUS, every device answers it on ep0 */
static int status(struct usb_device *dev, struct usb_dev_handle *udev)
{
	unsigned char buf[2];
	int result;

	result = usb_control_msg(udev, USB_ENDPOINT_IN | USB_TYPE_STANDARD | USB_RECIP_DEVICE,
				 USB_REQ_GET_STATUS, 0, 0, (char *)buf, sizeof(buf), 5000);
	if (result != sizeof(buf)) {
		warnx("%s/%s/%s: status failed: %s", PATH_USBFS,
		      dev->bus->dirname, dev->filename, usb_strerror());
		return 1;
	}

	printf("%s/%s/%s Status:0x%02X%02X %s powered, remote wakeup %s\n", PATH_USBFS,
	       dev->bus->dirname, dev->filename, buf[1], buf[0],
	       (buf[0] & 1) ? "self" : "bus",
	       (buf[0] & 2) ? "enabled" : "disabled");

	return 0;
}

/*
 * Run op on each device in list.  Neither a reset nor a control request
 * to the device itself needs an interface claimed, so the kernel drivers
 * can stay bound.
 */
static int open_each(struct usb_device *list,
		     int (*op)(struct usb_device *, struct usb_dev_handle *))
{
	struct usb_dev_handle *udev;
	int result = 0;

	for (; list; list = list->next) {
		udev = usb_open(list);
		if (!udev) {
			warnx("%s/%s/%s: %s", PATH_USBFS,
			      list->bus->dirname, list->filename, usb_strerror());
			result = 1;
			continue;
		}

		result |= op(list, udev);
		usb_close(udev);
	}

	return result;
}

static void list_free(struct usb_device *list)
{
	struct usb_device *next;

	for (; list; list = next) {
		next = list->next;
		free(list);
	}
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
 * $DEVICE is how hotplug scripts were told which device to act on.  The
 * name is generic enough to be in the environment for other reasons, so
 * only trust it when it names a USB device node.
 */
static char *env_device(void)
{
	char *path;
	struct stat st;

	path = getenv("DEVICE");
	if (!path || stat(path, &st))
		return NULL;
	if (!S_ISCHR(st.st_mode) || major(st.st_rdev) != USB_DEVICE_MAJOR)
		return NULL;

	return path;
}

int main(int argc, char **argv)
{
	static const struct option long_options[] = {
		{ "find",    required_argument, NULL, 'd' },
		{ "device",  required_argument, NULL, 'D' },
		{ "debug",   no_argument,       NULL, 'x' },
		{ "verbose", no_argument,       NULL, 'v' },
		{ "help",    no_argument,       NULL, 'h' },
		{ "version", no_argument,       NULL, 'V' },
		{ NULL, 0, NULL, 0 }
	};
	struct usb_device *list, *dev;
	char *path = NULL;
	char *cmd = "show";
	int vid = 0, pid = 0;
	int verbose = 0;
	int debug = 0;
	int result = 0;
	int show;
	int c;

	while ((c = getopt_long(argc, argv, "d:D:hvVx", long_options, NULL)) != -1) {
		switch (c) {
		case 'd':
			if (parse_id(optarg, &vid, &pid))
				errx(1, "%s: not a valid VID[/PID].", optarg);
			break;

		case 'D':
			path = optarg;
			break;

		case 'h':
			return usage(0);

		case 'v':
			verbose = 1;
			break;

		case 'x':
			usb_set_debug(++debug);
			break;

		case 'V':
			puts("usbctl " VERSION);
			return 0;

		default:
			return usage(1);
		}
	}

	if (optind < argc)
		cmd = argv[optind++];
	if (optind < argc)
		return usage(1);

	show = !strcasecmp(cmd, "show") || !strcasecmp(cmd, "display");
	if (!show && strcasecmp(cmd, "status") && strcasecmp(cmd, "reset"))
		errx(1, "%s: no such command, try --help.", cmd);

	if (path && vid)
		errx(1, "Use either -d or -D, not both.");
	if (!path && !vid)
		path = env_device();
	if (!path && !vid && !show)
		errx(1, "%s needs a device, use -d, -D or $DEVICE.", cmd);

	usb_init();
	usb_find_busses();
	usb_find_devices();

	if (path)
		list = locate_device(path);
	else
		list = find_devices(vid, pid);

	if (!list)
		errx(1, "No matching USB device.");

	if (show) {
		for (dev = list; dev; dev = dev->next)
			print_device(dev, verbose);
	} else if (!strcasecmp(cmd, "status")) {
		result = open_each(list, status);
	} else {
		result = open_each(list, reset);
	}

	list_free(list);

	return result;
}

/**
 * Local Variables:
 *  c-file-style: "linux"
 *  indent-tabs-mode: t
 * End:
 */
