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
| `-v, --verbose`          | Also show serial number and descriptors        |
| `-x, --debug`            | Enable libusb debug messages, repeat for more  |
| `-h, --help`             | Show help text                                 |
| `-V, --version`          | Show program version                           |

The command is case insensitive and defaults to `SHOW`, which lists all
devices unless one is selected.  `RESET` and `STATUS` always need a
device: `-d`, `-D`, or the environment variable `DEVICE`.

The vendor and product ID are hexadecimal, with or without a leading
`0x`.  The `VID:PID` form that `lsusb` prints works as well.

`DEVICE` is what the old hotplug scripts were given.  It is used when
neither `-d` nor `-D` is given, and only if it names a USB device node.

List all devices:

    $ usbctl
    /dev/bus/usb/001/001 Dev:0 ID:1D6B/0002/0700
    /dev/bus/usb/001/002 Dev:2 ID:058F/9540/0120 Generic - EMV Smartcard Reader

Reset all devices from one vendor, or a single device:

    $ sudo usbctl -d 0x058f reset
    $ sudo usbctl -D /dev/bus/usb/001/002 reset

`RESET` and `STATUS` need root, or write access to the device node.  The
kernel driver stays bound to the device.  Listing works as a regular
user, but manufacturer and product strings are only shown for devices
you can open for writing.


Building
--------

usbctl uses the old libusb 0.1 API, `<usb.h>`, not libusb 1.0.  On
Debian, Ubuntu and Linux Mint systems:

    $ sudo apt install build-essential libusb-dev
    $ make
    $ sudo make install

This installs to `/usr/local`, use `prefix=/usr` to change that.
`DESTDIR` is supported for packaging.

On Fedora the package is called `libusb-compat-0.1-devel`, on Arch Linux
`libusb-compat`.  These are wrappers around libusb 1.0 and have not been
tested with usbctl.


License
-------

Licensed under the GNU General Public License, version 2 or later, at
your option.  See the file [LICENSE](LICENSE) for details.

Written by Joachim Nilsson <jocke()vmlinux!org>
