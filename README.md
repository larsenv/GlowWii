# GlowWii

GlowWii is an app to illuminate your Wii disc drive light. Unlike other apps that have been made, this app supports using illumination patterns that Nintendo made (for example, the pattern for when you get a Wii message, which mimics the call of a bush warbler).

This app also supports illuminating a solid light with a brightness of your choice.

GlowWii doesn't work on Dolphin Emulator, Wii U, or Wii Mini because they don't have a disc drive light.

## Building

Clone with `git clone --recursive` (libwiiinput and libwiiupdate are submodules), or run `git submodule update --init`.

    make            # GlowWii.dol and GlowWii-xz.dol (dolxz-compressed)
    make dist       # dist/apps/GlowWii, ready to copy to the SD card

`make` also writes `GlowWii-xz.dol`, the same program packed into a self-extracting `.dol` a fraction of the size; `make dist` packages it as `boot.dol`. The first build downloads and builds [dolxz](https://github.com/FIX94/dolxz), which needs a host C compiler and liblzma (Debian/Ubuntu: `apt-get install liblzma-dev pkg-config`; macOS: `brew install xz`). `make NO_DOLXZ=1` skips this and uses the plain `.dol`.

GlowWii checks GitHub for a newer release at startup (B skips it) and can install it in place.

## Building with additional controllers

    ./scripts/build_controller_portlibs.sh
    make WITH_WIIDRC=1 WITH_WUPC=1 WITH_SICKSAXIS=1

This enables the Wii U GamePad, Wii U Pro Controller, and wired DualShock 3.
The GamePad still requires Wii U VC with a patched fw.img. GlowWii itself exits
on Wii U because that hardware has no Wii disc-drive light.
