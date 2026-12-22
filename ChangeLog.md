Change Log
==========

All notable changes to the project are documented in this file.


[v0.1][] - UNRELEASED
---------------------

First release.  The code is from 2005 and was brought back to life for
this release, so everything below is relative to what was in the tree
back then.

### Changes

- Build with a current toolchain
- Port to libusb 1.0, version 1.0.22 or later.  The old libusb 0.1 is no
  longer supported
- `SHOW` lists the kernel driver, read from sysfs, also when not root.
  The `Dev:` field is gone, the number is already in the device node
- Look for devices in `/dev/bus/usb`, usbfs in `/proc` is long gone
- `RESET` and `STATUS` no longer claim the device, so the kernel driver
  stays bound to it
- `RESET` and `STATUS` require a device: `-d`, `-D`, or `$DEVICE`.  They
  used to go through every USB device on the system
- `$DEVICE` is only used when it names a USB device node
- `-d` reads the IDs as hex and also accepts the `VID:PID` form
- `STATUS` shows if the device is bus or self powered, and if remote
  wakeup is enabled
- New option `-x, --debug` for the libusb debug messages that used to
  come with `-v`
- New options `-h, --help` and `-V, --version`, the argp specific `-?`
  and `--usage` are gone
- Non-zero exit status when no device matches or an operation fails
- Add `make install`, a man page, and a logo

### Fixes

- Segfault when `-D` did not match any device
- `STATUS` sent a vendor request that devices answered with a stall
- `RESET` and `STATUS` failed on devices without a kernel driver

[v0.1]: https://github.com/troglobit/usbctl/releases/tag/v0.1
