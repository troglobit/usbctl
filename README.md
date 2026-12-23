<img align="right" src="doc/logo.png" alt="usbctl logo" width="200">

usbctl
======

A user space tool to operate on USB devices: list them, query their
status, reset them, rebind their drivers, and power cycle their ports.

Much of this was compiled from sources such as libusb, usbutils and
usbview.  All licensed under the GNU GPL and LGPL.


Usage
-----

    usbctl [OPTION...] [COMMAND]

| Command   | Description                                          |
|-----------|------------------------------------------------------|
| `show`    | List devices, this is the default                    |
| `status`  | Show if a device is bus or self powered              |
| `reset`   | Reset a device, its drivers stay bound               |
| `reprobe` | Unbind a device from its drivers and bind it again   |
| `cycle`   | Power cycle the port a device is connected to        |

| Option                   | Description                                    |
|--------------------------|------------------------------------------------|
| `-d, --find=VID[/PID]`   | Operate on all devices matching vendor/product |
| `-D, --device=PATH`      | Operate on `/dev/bus/usb/BBB/DDD`              |
| `-p, --port=PORT`        | Operate on the device in this port, e.g. 3-1.4 |
| `-s, --serial=SERIAL`    | Operate on the device with this serial number  |
| `-v, --verbose`          | Also show serial number and descriptors        |
| `-x, --debug`            | Enable libusb debug messages, repeat for more  |
| `-h, --help`             | Show help text                                 |
| `-V, --version`          | Show program version                           |

The command is case insensitive and defaults to `show`, which lists all
devices unless one is selected.  All other commands need a
device: `-d`, `-D`, `-p`, `-s`, or the environment variable `DEVICE`.
When several are given, a device has to match all of them.

The vendor and product ID are hexadecimal, with or without a leading
`0x`.  The `VID:PID` form that `lsusb` prints works as well.

The port is the name the kernel uses for the device in sysfs: the bus,
a dash, and the port numbers on the way from the root hub, `3-1.4`.  It
is shown in the `Port:` field of the listing, and unlike the device node
it stays the same when the device is reset or plugged back in.  The
serial number tells two devices of the same model apart, `-v` shows it.

`DEVICE` is what the old hotplug scripts were given.  It is used when
no device is selected with an option, and only if it names a USB device
node.

List all devices:

    $ usbctl
    /dev/bus/usb/001/001 Port:usb1 Driver:hub ID:1D6B/0002/0700
    /dev/bus/usb/001/002 Port:1-3 ID:058F/9540/0120 Generic - EMV Smartcard Reader
    /dev/bus/usb/003/041 Port:3-1.1.3 Driver:ch341 ID:1A86/7523/0264

Reset all devices from one vendor, or a single device:

    $ sudo usbctl -d 1a86 reset
    $ sudo usbctl -D /dev/bus/usb/003/041 reset
    $ sudo usbctl -p 3-1.1.3 reset

`reset` and `status` need root, or write access to the device node.
`reprobe` and `cycle` need root.  Listing works as a regular
user, but manufacturer and product strings are only shown for devices
you can open for writing.

The three ways to kick a device that misbehaves, from gentle to rough:
`reset` it, `reprobe` its drivers, or `cycle` the power to its port.
The last one is like pulling the plug, provided the hub can switch power
per port.  Many hubs cannot, and then the device is only disconnected
and enumerated again.  `cycle` needs Linux 6.0 or later.


Building
--------

usbctl needs libusb 1.0, version 1.0.22 or later, and pkg-config to
find it.  On Debian, Ubuntu and Linux Mint systems:

    $ sudo apt install build-essential pkg-config libusb-1.0-0-dev
    $ make
    $ sudo make install

This installs to `/usr/local`, use `prefix=/usr` to change that.
`DESTDIR` is supported for packaging.

On Fedora the package is called `libusb1-devel`, on Arch Linux `libusb`.


License
-------

Licensed under the GNU General Public License, version 2 or later, at
your option.  See the file [LICENSE](LICENSE) for details.

Written by Joachim Wiberg <troglobit@gmail.com>
