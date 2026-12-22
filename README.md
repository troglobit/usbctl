usbctl
======

<img align="right" src="doc/logo.png" alt="usbctl logo" width="200">

A user space tool to operate on USB devices: list them, query their
status, and reset them.

Much of this was compiled from sources such as libusb, usbutils and
usbview.  All licensed under the GNU GPL and LGPL.


Usage
-----

    usbctl [OPTION...] [SHOW|RESET|STATUS]

| Option                   | Description                                    |
|--------------------------|------------------------------------------------|
| `-d, --find=VID[/PID]`   | Operate on all devices matching vendor/product |
| `-D, --device=PATH`      | Operate on `/dev/bus/usb/BBB/DDD`              |
| `-v, --verbose`          | Verbose output, also dumps device descriptors  |
| `-h, --help`             | Show help text                                 |
| `-V, --version`          | Show program version                           |

The command is case insensitive and defaults to `SHOW`.  Without `-d`
or `-D`, and with no `DEVICE` set in the environment, `usbctl` operates
on every device it finds.

List all devices:

    $ usbctl
    /dev/bus/usb/001/001 Dev:0 ID:1D6B/0002/0700
    /dev/bus/usb/001/002 Dev:2 ID:058F/9540/0120 Generic - EMV Smartcard Reader

Reset all devices from one vendor, or a single device:

    $ sudo usbctl -d 0x058f reset
    $ sudo usbctl -D /dev/bus/usb/001/002 reset

`RESET` and `STATUS` detach the kernel driver and claim the device, so
they need root, or write access to the device node.  Listing works as a
regular user, but manufacturer and product strings are only shown for
devices you can open for writing.


Building
--------

usbctl uses the old libusb 0.1 API, `<usb.h>`, not libusb 1.0.  On
Debian, Ubuntu and Linux Mint systems:

    $ sudo apt install build-essential libusb-dev
    $ make

On Fedora the package is called `libusb-compat-0.1-devel`, on Arch Linux
`libusb-compat`.  These are wrappers around libusb 1.0 and have not been
tested with usbctl, see below.


Limitations
-----------

Reattaching the kernel driver is not in the libusb 0.1 API, so usbctl
reaches into the private device handle of libusb for the file descriptor
and does the ioctl itself.  This only works with the original libusb
0.1.12, which is what Debian's `libusb-dev` provides.


License
-------

Licensed under the GNU General Public License, version 2 or later, at
your option.  See the file [LICENSE](LICENSE) for details.

Written by Joachim Nilsson <jocke()vmlinux!org>
