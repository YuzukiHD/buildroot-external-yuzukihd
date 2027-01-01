#!/bin/sh
# SPDX-License-Identifier: GPL-2.0+
# Remove unused OpenCV G-API module (~2.7 MiB) so rootfs.squashfs fits
# comfortably inside the 16 MiB SPI NOR layout alongside libcedarc and ISP603.
set -e
TARGET_DIR="$1"
rm -f "$TARGET_DIR"/usr/lib/libopencv_gapi.so*
