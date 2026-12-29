#!/bin/sh
# SPDX-License-Identifier: GPL-2.0+
#
# Assemble the 16 MiB SPI NOR firmware image for YuzukiNeko.
#
# Region layout (fixed, mirrors the architecture-specific kernel MTD partition
# table and the SyterKit spinor-boot reader):
#	0x000000  bootloader  spinor-boot_spi.bin   (<= 64 KiB, loaded by BROM)
#	0x010000  device tree architecture/PSRAM-specific DTB (256 KiB)
#	0x050000  fw_jump     fw_jump.bin (OpenSBI, 512 KiB)
#	0x0d0000  Image       arch/riscv/boot/Image (kernel, 6 MiB)
#	0x6d0000  rootfs      rootfs.squashfs (written at its real size;
#	                      must fit in the 0x6d0000..0xf00000 region)
#	0xf00000  overlay     last 1 MiB, erased (0xFF), for a JFFS2 overlayfs
#	                      upper on the device
#
# Called by Buildroot as a post-image script:
#   post-image-nor.sh <images-dir> --arch <rv32|rv64i> [--psram <s3|s4>]
#
# --arch selects the BROM bootloader and the RV32/RV64I kernel flavour.
# --psram selects the PSRAM part; it defaults to s3 and picks the matching
# devicetree and output image name:
#   rv32   s3  spinor-boot_spi.bin        sun252i-f101-yuzukineko.dtb
#   rv32   s4  spinor-boot_spi.bin        sun252i-f101-yuzukineko-s4.dtb
#   rv64i  s3  spinor-boot-rv64i_spi.bin  sun252i-f101-yuzukineko-rv64i.dtb
#   rv64i  s4  spinor-boot-rv64i_spi.bin  sun252i-f101-yuzukineko-rv64i-s4.dtb
set -e

usage() {
	echo "usage: post-image-nor.sh <images-dir> --arch <rv32|rv64i> [--psram <s3|s4>]" >&2
	exit 1
}

if [ "$#" -lt 3 ]; then
	usage
fi

BINARIES_DIR="$1"
shift
ARCH=""
PSRAM="s3"

while [ "$#" -gt 0 ]; do
	case "$1" in
	--arch)
		[ "$#" -ge 2 ] || usage
		ARCH="$2"
		shift 2
		;;
	--psram)
		[ "$#" -ge 2 ] || usage
		PSRAM="$2"
		shift 2
		;;
	*)
		echo "post-image-nor.sh: unknown argument '$1'" >&2
		usage
		;;
	esac
done

case "$ARCH" in
	rv32)
		BOOT_NAME="spinor-boot_spi.bin"
		DTB_BASE="sun252i-f101-yuzukineko"
		ARCH_DESC="RV32 (C907 / ilp32)"
		;;
	rv64i)
		BOOT_NAME="spinor-boot-rv64i_spi.bin"
		DTB_BASE="sun252i-f101-yuzukineko-rv64i"
		ARCH_DESC="RV64I (lp64)"
		;;
	*)
		echo "post-image-nor.sh: unsupported architecture '$ARCH' (expected rv32 or rv64i)" >&2
		exit 1
		;;
esac

case "$PSRAM" in
	s3)
		DTB_NAME="$DTB_BASE.dtb"
		IMG_SUFFIX=""
		PSRAM_DESC="F101S3 16 MiB APS128M"
		;;
	s4)
		DTB_NAME="$DTB_BASE-s4.dtb"
		IMG_SUFFIX="-s4"
		PSRAM_DESC="F101S4 32 MiB W958"
		;;
	*)
		echo "post-image-nor.sh: unsupported PSRAM variant '$PSRAM' (expected s3 or s4)" >&2
		exit 1
		;;
esac

IMG="$BINARIES_DIR/yuzukineko${IMG_SUFFIX}-nor.img"
BOOT="$BINARIES_DIR/$BOOT_NAME"
DTB="$BINARIES_DIR/$DTB_NAME"
FW="$BINARIES_DIR/fw_jump.bin"
IMAGE="$BINARIES_DIR/Image"
ROOTFS="$BINARIES_DIR/rootfs.squashfs"

for f in "$BOOT" "$DTB" "$FW" "$IMAGE" "$ROOTFS"; do
	if [ ! -f "$f" ]; then
		echo "post-image-nor.sh: missing input: $f" >&2
		exit 1
	fi
done

# The last 1 MiB is reserved for the overlayfs (JFFS2) partition; the
# SquashFS rootfs must fit entirely in 0x6d0000..0xf00000.
OVERLAY_OFF=$((0xf00000))
OVERLAY_SIZE=$((0x1000000 - OVERLAY_OFF))   # 1 MiB
ROOTFS_END=$((OVERLAY_OFF))

# 16 MiB image, pre-filled with 0xFF (blank NOR) so gaps and the reserved
# overlay partition stay erased for JFFS2.
dd if=/dev/zero bs=1M count=16 status=none | tr '\000' '\377' >"$IMG"

# write_at <offset-hex> <file>: offset must be a multiple of 1 KiB.
write_at() {
	off="$1"
	file="$2"
	dd if="$file" of="$IMG" bs=1K seek=$((off / 1024)) conv=notrunc status=none
}

write_at 0x000000 "$BOOT"
write_at 0x010000 "$DTB"
write_at 0x050000 "$FW"
write_at 0x0d0000 "$IMAGE"
write_at 0x6d0000 "$ROOTFS"

# ---- report ----

kib() { # bytes -> KiB (rounded up)
	echo "$(((($1) + 1023) / 1024))"
}

rootfs_size=$(wc -c <"$ROOTFS")
if [ $((0x6d0000 + rootfs_size)) -gt "$ROOTFS_END" ]; then
	echo "post-image-nor.sh: rootfs ($rootfs_size B) overflows into overlay @ 0x$(printf '%x' "$OVERLAY_OFF")" >&2
	exit 1
fi

row() {
	printf '  %-10s  %-9s  %9s  %-7s  %s\n' "$1" "$2" "$3" "$4" "$5"
}

echo "== $IMG : 16 MiB SPI NOR image ($ARCH_DESC, $PSRAM_DESC) =="
row REGION OFFSET SIZE LIMIT CONTENT
row bootloader 0x000000 "$(kib "$(wc -c <"$BOOT")") KiB" "<64K" "$(basename "$BOOT")"
row dtb        0x010000 "$(kib "$(wc -c <"$DTB")") KiB" "<256K" "$(basename "$DTB")"
row fw_jump    0x050000 "$(kib "$(wc -c <"$FW")") KiB" "<512K" "$(basename "$FW")"
row Image      0x0d0000 "$(kib "$(wc -c <"$IMAGE")") KiB" "<6M" "$(basename "$IMAGE")"
row rootfs     0x6d0000 "$(kib "$rootfs_size") KiB" "<8.2M" "$(basename "$ROOTFS")"
row overlay    0xf00000 "$((OVERLAY_SIZE / 1024)) KiB" "=1M" "erased; JFFS2 overlayfs upper"
echo "== done: $IMG ($(kib "$(wc -c <"$IMG")") KiB on disk) =="
