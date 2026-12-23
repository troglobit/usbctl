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
| `tree`    | List devices by how they are connected, the default  |
| `show`    | List devices with their device nodes, one per line   |
| `monitor` | Show devices as they are connected and removed       |
| `status`  | Show if a device is bus or self powered              |
| `reset`   | Reset a device, its drivers stay bound               |
| `reprobe` | Unbind a device from its drivers and bind it again   |
| `cycle`   | Power cycle the port a device is connected to        |
| `deauth`  | Take a device out of use, as if it was unplugged     |
| `auth`    | Put a device back in use                             |

| Option                   | Description                                    |
|--------------------------|------------------------------------------------|
| `-d, --find=VID[/PID]`   | Operate on all devices matching vendor/product |
| `-D, --device=PATH`      | Operate on `/dev/bus/usb/BBB/DDD`              |
| `-p, --port=PORT`        | Operate on the device in this port, e.g. 3-1.4 |
| `-s, --serial=SERIAL`    | Operate on the device with this serial number  |
| `-C, --color`            | Colors in the tree, also when not on a terminal|
| `-M, --no-color`         | No colors in the tree                          |
| `-v, --verbose`          | `show` also lists serial number and descriptors|
| `-x, --debug`            | Enable libusb debug messages, repeat for more  |
| `-h, --help`             | Show help text                                 |
| `-V, --version`          | Show program version                           |

The command is case insensitive and defaults to `tree`.  Both `tree` and
`show` list all devices unless one is selected.  With a device selected,
`tree` lists it and everything connected through it, and `monitor` only
reports those.  All other commands need a device: `-d`, `-D`, `-p`,
`-s`, or the environment variable `DEVICE`.  When several are given, a
device has to match all of them.

The vendor and product ID are hexadecimal, with or without a leading
`0x`.  The `VID:PID` form that `lsusb` prints works as well.

The port is the name the kernel uses for the device in sysfs: the bus,
a dash, and the port numbers on the way from the root hub, `3-1.4`.  It
is the first thing on each line of the tree, and unlike the device node
it stays the same when the device is reset or plugged back in.  The
serial number tells two devices of the same model apart, `show -v` lists
it.

`DEVICE` is what the old hotplug scripts were given.  It is used when
no device is selected with an option, and only if it names a USB device
node.

List all devices.  Each line has the port, vendor and product ID,
speed, name, and the driver in brackets:

    $ usbctl
    usb1 1d6b:0002 480M xHCI Host Controller [hub]
    └─ 1-3 058f:9540 12M Generic EMV Smartcard Reader
    usb3 1d6b:0002 480M xHCI Host Controller [hub]
    └─ 3-1 17ef:3080 480M VIA Labs, Inc. USB2.0 Hub [hub]
       ├─ 3-1.1.3 1a86:7523 12M USB Serial [ch341]
       └─ 3-1.4 0bda:5411 480M Generic 4-Port USB 2.0 Hub [hub]
          └─ 3-1.4.3 046d:0825 480M C270 HD WEBCAM [uvcvideo]

On a terminal the root hubs are in bold and other hubs in cyan.  There
are no colors when the output goes to a pipe or a file, unless asked for
with `-C`:

    $ usbctl -C | less -R

Turn the colors off with `-M`, or by setting `NO_COLOR` in the
environment.

The same devices with their device nodes, one per line:

    $ usbctl show
    /dev/bus/usb/001/001 Port:usb1 Driver:hub ID:1D6B/0002/0700 Linux 7.0.0 xhci-hcd - xHCI Host Controller
    /dev/bus/usb/001/002 Port:1-3 ID:058F/9540/0120 Generic - EMV Smartcard Reader
    /dev/bus/usb/003/041 Port:3-1.1.3 Driver:ch341 ID:1A86/7523/0264 - USB Serial

Show what is connected to a hub:

    $ usbctl -p 3-1.4
    3-1.4 0bda:5411 480M Generic 4-Port USB 2.0 Hub [hub]
    ├─ 3-1.4.2 04d9:0169 1.5M USB Keyboard [usbhid]
    ├─ 3-1.4.3 046d:0825 480M C270 HD WEBCAM [uvcvideo]
    └─ 3-1.4.4 046d:c52b 12M Logitech USB Receiver [usbhid]

Watch a device come back after a power cycle, stop with Ctrl-C:

    $ usbctl -p 3-1.1 monitor
    Remove /dev/bus/usb/003/053 Port:3-1.1.3 ID:1A86/7523/0264
    Add    /dev/bus/usb/003/054 Port:3-1.1.3 Driver:ch341 ID:1A86/7523/0264 - USB Serial

Reset all devices from one vendor, or a single device:

    $ sudo usbctl -d 1a86 reset
    $ sudo usbctl -D /dev/bus/usb/003/041 reset
    $ sudo usbctl -p 3-1.1.3 reset

`reset` and `status` need root, or write access to the device node.
`reprobe`, `cycle`, `deauth` and `auth` need root.  Listing works as a regular user.

The three ways to kick a device that misbehaves, from gentle to rough:
`reset` it, `reprobe` its drivers, or `cycle` the power to its port.
The last one is like pulling the plug, provided the hub can switch power
per port.  Many hubs cannot, and then the device is only disconnected
and enumerated again.  `cycle` needs Linux 6.0 or later.

`deauth` turns a device off without unplugging it: it stays on the bus
and in the listing, but loses its drivers until `auth` brings it back.
Its device node stays the same in between, so any of the options can be
used to select it again.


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
