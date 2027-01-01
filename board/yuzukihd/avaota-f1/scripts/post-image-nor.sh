#!/bin/sh
# SPDX-License-Identifier: GPL-2.0+
#
# Assemble the standalone 16 MiB SPI NOR payload for Avaota F1 (V821)
# WITHOUT overwriting boot0 (0x000000..0x010000) so USB FEL debugging
# remains effortless.
#
# SPI NOR layout (64 KiB aligned):
#   0x000000 .. 0x010000  (  64 KiB)  RESERVED (boot0 / untouched!)
#   0x010000 .. 0x020000  (  64 KiB)  avaota-f1.dtb          (raw FDT)
#   0x020000 .. 0x050000  ( 192 KiB)  fw_dynamic.bin         (AF1B + raw)
#   0x050000 .. 0x110000  ( 768 KiB)  amp_rv0.bin.gz         (AF1G + gzip)
#   0x110000 .. 0x560000  (4416 KiB)  Image.gz               (AF1G + gzip)
#   0x560000 .. 0x660000  (1024 KiB)  initrd-nor.cpio.gz     (AF1B + cpio.gz)
#   0x660000 .. 0x1000000 (9856 KiB)  rootfs.squashfs        (XZ SquashFS)
#
# Outputs in BINARIES_DIR:
#   - initrd-nor.cpio.gz   (minimal busybox initrd mounting SquashFS@0x660000 + OverlayFS)
#   - nor_payload.bin      (starts at 0x010000; flash via: xfel spinor write 0x010000 nor_payload.bin)
#   - boot_nor_dram.bin    (43 KiB SyterKit DRAM launcher; run via: xfel exec 0x83400000)
#   - boot-nor-fel.sh      (one-command FEL boot helper)
set -e

BINARIES_DIR="$1"
TARGET_DIR="${TARGET_DIR:-$(dirname "$BINARIES_DIR")/target}"
BUILD_DIR="${BUILD_DIR:-$(dirname "$BINARIES_DIR")/build}"
HOST_DIR="${HOST_DIR:-$(dirname "$BINARIES_DIR")/host}"

DTB="$BINARIES_DIR/avaota-f1.dtb"
SBI="$BINARIES_DIR/fw_dynamic.bin"
RTOS="$BINARIES_DIR/amp_rv0.bin"
IMAGE="$BINARIES_DIR/Image"
ROOTFS="$BINARIES_DIR/rootfs.squashfs"

for f in "$DTB" "$SBI" "$RTOS" "$IMAGE" "$ROOTFS"; do
	if [ ! -f "$f" ]; then
		echo "post-image-nor.sh: missing input: $f" >&2
		exit 1
	fi
done

# 1. Build minimal initrd-nor.cpio.gz (mounts SquashFS@0x660000 + 16M tmpfs OverlayFS)
INITRD_STAGE="$BUILD_DIR/.initrd-nor-stage"
INITRD="$BINARIES_DIR/initrd-nor.cpio.gz"
rm -rf "$INITRD_STAGE"
mkdir -p "$INITRD_STAGE/bin" "$INITRD_STAGE/sbin" "$INITRD_STAGE/lib" \
	 "$INITRD_STAGE/dev" "$INITRD_STAGE/proc" "$INITRD_STAGE/sys" \
	 "$INITRD_STAGE/mnt/lower" "$INITRD_STAGE/mnt/overlay" \
	 "$INITRD_STAGE/mnt/newroot"
ln -s lib "$INITRD_STAGE/lib32"

cp -a "$TARGET_DIR/bin/busybox" "$INITRD_STAGE/bin/busybox"
# Musl ld-musl and libc.so are identical; use a symlink to halve initrd size.
if [ -f "$TARGET_DIR/lib/libc.so" ]; then
	cp -L "$TARGET_DIR/lib/libc.so" "$INITRD_STAGE/lib/libc.so"
	ln -sf libc.so "$INITRD_STAGE/lib/ld-musl-riscv32.so.1"
else
	cp -a "$TARGET_DIR"/lib/ld-*.so* "$TARGET_DIR"/lib/libc.so* "$INITRD_STAGE/lib/"
fi

for cmd in sh echo mount umount mkdir sleep cat ls dmesg grep head hexdump losetup mknod switch_root; do
	ln -sf busybox "$INITRD_STAGE/bin/$cmd"
done

cat > "$INITRD_STAGE/init" << 'EOF'
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
echo "[initrd-nor] waiting for /dev/mtdblock0..."
i=0
while [ ! -b /dev/mtdblock0 ] && [ $i -lt 50 ]; do
	sleep 1
	i=$((i + 1))
done
if [ -b /dev/mtdblock0 ]; then
	losetup -o 6684672 /dev/loop0 /dev/mtdblock0 || true
	if mount -t squashfs -o ro /dev/loop0 /mnt/lower; then
		mount -t tmpfs -o size=16M tmpfs /mnt/overlay
		mkdir -p /mnt/overlay/upper /mnt/overlay/work
		if mount -t overlay overlay \
			-o lowerdir=/mnt/lower,upperdir=/mnt/overlay/upper,workdir=/mnt/overlay/work \
			/mnt/newroot; then
			echo "[initrd-nor] mounted SPI NOR SquashFS@0x660000 + OverlayFS -> switch_root"
			mkdir -p /mnt/newroot/dev /mnt/newroot/proc /mnt/newroot/sys
			mount --move /dev /mnt/newroot/dev 2>/dev/null || umount /dev
			umount /sys /proc
			exec switch_root /mnt/newroot /sbin/init
		fi
	fi
fi
echo "[initrd-nor] mount failed, dropping to fallback shell"
cat /proc/mtd 2>/dev/null || true
exec /bin/sh
EOF
chmod 0755 "$INITRD_STAGE/init"
(cd "$INITRD_STAGE" && find . | cpio -o -H newc --quiet | gzip -9 > "$INITRD")

# 2. Build SyterKit boot_nor_dram.bin if a patched SyterKit build dir exists
SYTERKIT_SRC="$(ls -d "$BUILD_DIR"/syterkit-* 2>/dev/null | head -n 1 || true)"
if [ -n "$SYTERKIT_SRC" ] && [ -f "$SYTERKIT_SRC/boards/avaota-f1/configs/a27l2_nor_dram_defconfig" ]; then
	SYTERKIT_NOR_OUT="$SYTERKIT_SRC/buildroot-output-nor-dram"
	CROSS_BIN="$HOST_DIR/bin/riscv32-linux-musl-"
	if [ ! -x "${CROSS_BIN}gcc" ]; then
		CROSS_BIN="$(ls "$HOST_DIR"/bin/riscv32-*-gcc 2>/dev/null | head -n 1 | sed 's/gcc$//')"
	fi
	if [ -n "$CROSS_BIN" ]; then
		make -C "$SYTERKIT_SRC" O="$SYTERKIT_NOR_OUT" CROSS_COMPILE="$CROSS_BIN" \
			HOSTCC="${HOSTCC:-gcc}" avaota-f1_a27l2_nor_dram_defconfig >/dev/null
		sed -i 's/^CONFIG_RUST_FFI=y$/# CONFIG_RUST_FFI is not set/' "$SYTERKIT_NOR_OUT/.config"
		make -C "$SYTERKIT_SRC" O="$SYTERKIT_NOR_OUT" CROSS_COMPILE="$CROSS_BIN" \
			HOSTCC="${HOSTCC:-gcc}" olddefconfig >/dev/null
		make -C "$SYTERKIT_SRC" O="$SYTERKIT_NOR_OUT" CROSS_COMPILE="$CROSS_BIN" \
			HOSTCC="${HOSTCC:-gcc}" -j"$(nproc)" boot_nor >/dev/null
		install -D -m 0644 \
			"$SYTERKIT_NOR_OUT/build/avaota-f1/app_dram/boot_nor/boot_nor_dram.bin" \
			"$BINARIES_DIR/boot_nor_dram.bin"
	fi
fi

# 3. Assemble nor_payload.bin starting at SPI NOR offset 0x010000 (boot0 untouched!)
PAYLOAD="$BINARIES_DIR/nor_payload.bin"
python3 - "$BINARIES_DIR" "$DTB" "$SBI" "$RTOS" "$IMAGE" "$INITRD" "$ROOTFS" "$PAYLOAD" << 'PYEOF'
import gzip, os, struct, sys

bin_dir, dtb_p, sbi_p, rtos_p, img_p, initrd_p, rootfs_p, out_p = sys.argv[1:9]

BASE = 0x010000
NOR_END = 0x1000000
MAGIC_RAW = 0x42314641   # "AF1B"
MAGIC_GZIP = 0x47314641  # "AF1G"

def read_file(p):
    with open(p, "rb") as f:
        return f.read()

dtb = read_file(dtb_p)
sbi = read_file(sbi_p)
rtos = read_file(rtos_p)
img = read_file(img_p)
initrd = read_file(initrd_p)
rootfs = read_file(rootfs_p)

rtos_gz = gzip.compress(rtos, compresslevel=9, mtime=0)
img_gz = gzip.compress(img, compresslevel=9, mtime=0)

def wrap(magic, payload, uncomp_len):
    return struct.pack("<IIII", magic, len(payload), uncomp_len, 0) + payload

slots = [
    ("dtb",            0x010000, 0x010000, dtb),
    ("fw_dynamic.bin", 0x020000, 0x030000, wrap(MAGIC_RAW,  sbi,     len(sbi))),
    ("amp_rv0.bin.gz", 0x050000, 0x0c0000, wrap(MAGIC_GZIP, rtos_gz, len(rtos))),
    ("Image.gz",       0x110000, 0x450000, wrap(MAGIC_GZIP, img_gz,  len(img))),
    ("initrd-nor",     0x560000, 0x100000, wrap(MAGIC_RAW,  initrd,  len(initrd))),
    ("rootfs.sqfs",    0x660000, 0x9a0000, rootfs),
]

end_off = 0x660000 + len(rootfs)
# Align total payload up to 64 KiB erase block boundary (capped at 16 MiB)
aligned_end = min(NOR_END, (end_off + 0xffff) & ~0xffff)
buf = bytearray([0xff] * (aligned_end - BASE))

print(f"== {out_p} : Standalone SPI NOR payload (flash at 0x010000, boot0 @ 0x0 untouched) ==")
print(f"  {'REGION':<15} {'OFFSET':<10} {'USED':>10} {'LIMIT':>10} {'FREE':>10}")
for name, off, limit, data in slots:
    if len(data) > limit:
        sys.stderr.write(f"ERROR: {name} ({len(data)} B) exceeds slot limit {limit} B\n")
        sys.exit(1)
    rel = off - BASE
    buf[rel:rel + len(data)] = data
    print(f"  {name:<15} 0x{off:06x}   {len(data)/1024:7.1f} KiB {limit/1024:7.1f} KiB {(limit-len(data))/1024:7.1f} KiB")

with open(out_p, "wb") as f:
    f.write(buf)
print(f"== done: {out_p} ({len(buf)} bytes, {len(buf)/1024:.0f} KiB; flash at 0x010000..0x{aligned_end:06x}) ==")
PYEOF

# 4. Generate convenience FEL boot & flash helper scripts
cat > "$BINARIES_DIR/boot-nor-fel.sh" << 'EOF'
#!/bin/sh
# Boot Avaota F1 from SPI NOR payloads (0x010000..) without flashing boot0 @ 0x0.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
xfel version
xfel ddr
xfel write 0x83400000 "$DIR/boot_nor_dram.bin"
xfel exec 0x83400000
EOF
chmod 0755 "$BINARIES_DIR/boot-nor-fel.sh"

cat > "$BINARIES_DIR/flash-nor-payload.sh" << 'EOF'
#!/bin/sh
# Flash standalone SPI NOR payload at 0x010000 (NEVER touches boot0 @ 0x000000!).
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
xfel version
xfel spinor
xfel spinor write 0x010000 "$DIR/nor_payload.bin"
echo "Flashed nor_payload.bin @ 0x010000 (boot0 @ 0x0 untouched)."
echo "Run $DIR/boot-nor-fel.sh to boot directly from SPI NOR."
EOF
chmod 0755 "$BINARIES_DIR/flash-nor-payload.sh"
