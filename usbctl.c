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

#include <argp.h>
#include <stdio.h>
#include <errno.h>
#include <err.h>
#include <stdlib.h>
#include <string.h>
#include <usb.h>

#include "usbmisc.h"
#include "usbext.h"

const char *argp_program_version = "usbctl 0.1";
const char *argp_program_bug_address = "<troglobit@gmail.com>";

static char doc[] =
	"Show, query the status of, or reset USB devices.\n"
	"The command is case insensitive and defaults to SHOW.";

static char args_doc[] = "[SHOW|RESET|STATUS]";

/* initialise an argp_option struct with the options we except */
static struct argp_option options[] = {
	{"verbose", 'v', 0,           0, "Produce verbose output" },
	{"device",  'D', "PATH",      0, "Operate on this device, /dev/bus/usb/BBB/DDD, instead of $DEVICE" },
	{"find",    'd', "VID[/PID]", 0, "Operate on a list of devices matching VendorID/DeviceID"},
	{ 0 }
};

/* Used by `main' to communicate with `parse_opt'. */
struct arguments {
	char *cmd[1];
	int verbose;
	int vid, pid;
	char *path;
};

/* Parse a single option. */
static error_t parse_opt(int key, char *arg, struct argp_state *state)
{
	char *tmp;
	/* Get the INPUT argument from `argp_parse', which we
	   know is a pointer to our arguments structure. */
	struct arguments *args = state->input;

	switch (key) {
	case 'v':
		args->verbose++;
		usb_set_debug(args->verbose);
		break;

	case 'd':
		/* Alternative implementation, stolen from lsusb */
		tmp = strchr(arg, '/');
		if (tmp)
			*tmp++ = 0;
		args->vid = strtoul(arg, NULL, 0);
		if (tmp)
			args->pid = strtoul(tmp, NULL, 0);
		break;

	case 'D':
		args->path = arg;
		break;

	case ARGP_KEY_ARG:
		if (state->arg_num >= 1)
			/* Too many arguments. */
			argp_usage(state);

		args->cmd[state->arg_num] = arg;
		break;

	default:
		return ARGP_ERR_UNKNOWN;
	}

	return 0;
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
		if (!usb_get_driver_np(udev, INTERFACE_NUMBER(dev), driver, sizeof(driver)))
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
		errx(ENOMEM, "Yikes! No memory ... bailing out.");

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
		errx(ENODEV, "%s: no such USB device.", path);

	list_add_clone(&dev, match);

	return dev;
}

static void reset(struct usb_device *dev, struct usb_dev_handle *udev)
{
	printf("Resetting ... ");
	if (usb_reset(udev))
		perror("Failed");
	else
		printf("OK\n");
}

/* Standard GET_STATUS, every device answers it on ep0 */
static void status(struct usb_device *dev, struct usb_dev_handle *udev)
{
	unsigned char buf[2];
	int result;

	result = usb_control_msg(udev, USB_ENDPOINT_IN | USB_TYPE_STANDARD | USB_RECIP_DEVICE,
				 USB_REQ_GET_STATUS, 0, 0, (char *)buf, sizeof(buf), 5000);
	if (result != sizeof(buf)) {
		printf("usb_control_msg() returned %d (%s)\n", result, usb_strerror());
		return;
	}

	printf("%s/%s/%s Status:0x%02X%02X %s powered, remote wakeup %s\n", PATH_USBFS,
	       dev->bus->dirname, dev->filename, buf[1], buf[0],
	       (buf[0] & 1) ? "self" : "bus",
	       (buf[0] & 2) ? "enabled" : "disabled");
}

/* Run op on each device in list, with the device claimed */
static void claim_each(struct usb_device *list,
		       void (*op)(struct usb_device *, struct usb_dev_handle *))
{
	struct usb_dev_handle *udev;

	for (; list; list = list->next) {
		udev = usb_claim_device(list);
		if (!udev) {
			fprintf(stderr, "Failed claiming device: %s\n", usb_strerror());
			continue;
		}

		op(list, udev);
		usb_release_device(udev);
	}
}

static void list_free(struct usb_device *list)
{
	struct usb_device *next;

	for (; list; list = next) {
		next = list->next;
		free(list);
	}
}

int main(int argc, char **argv)
{
	struct usb_device *list, *dev;
	struct arguments arg;
	/* Our argp parser. */
	static struct argp argp = { options, parse_opt, args_doc, doc };

	/* Default values. */
	arg.verbose = 0;
	arg.vid     = 0;
	arg.pid     = 0;
	arg.path    = getenv("DEVICE");
	arg.cmd[0]  = "show";

	/* Parse our arguments; every option seen by `parse_opt' will
	   be reflected in `arguments'. */
	argp_parse(&argp, argc, argv, 0, 0, &arg);

	usb_init();
	usb_find_busses();
	usb_find_devices();

	if (arg.path)
		list = locate_device(arg.path);
	else
		list = find_devices(arg.vid, arg.pid);

	if (!strcasecmp(arg.cmd[0], "show") || !strcasecmp(arg.cmd[0], "display")) {
		for (dev = list; dev; dev = dev->next)
			print_device(dev, arg.verbose);
	} else if (!strcasecmp(arg.cmd[0], "status")) {
		claim_each(list, status);
	} else if (!strcasecmp(arg.cmd[0], "reset")) {
		claim_each(list, reset);
	} else {
		errx(EINVAL, "%s: no such command, try --help.", arg.cmd[0]);
	}

	list_free(list);

	return 0;
}

/**
 * Local Variables:
 *  c-file-style: "linux"
 *  indent-tabs-mode: t
 * End:
 */
