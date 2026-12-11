#!/bin/sh
# Installs the development packages SDL 3.4.22's configure needs on
# Ubuntu, as its docs/README-linux.md lists them (the 22.04+ line
# included), so the build CI makes is the one a Linux user gets: X11,
# Wayland, the audio servers, input and GPU libraries. Tools the runner
# image already has (compilers, git, CMake, Ninja) and the test runner
# gnome-desktop-testing are left out. SDL loads most of them at run time;
# they are needed to build it, not to link the player.
set -eu
"$(dirname "$0")/apt-update.sh"
sudo apt-get install -y --no-install-recommends \
  pkg-config libasound2-dev libpulse-dev libaudio-dev libfribidi-dev \
  libjack-dev libsndio-dev libx11-dev libxext-dev libxrandr-dev \
  libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libdrm-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev \
  libegl1-mesa-dev libdbus-1-dev libibus-1.0-dev libudev-dev libthai-dev \
  libusb-1.0-0-dev libpipewire-0.3-dev libwayland-dev libdecor-0-dev \
  liburing-dev
