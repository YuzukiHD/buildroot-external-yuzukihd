YuzukiHD YuzukiNeko (Allwinner SUN252I-F101)
================================================

This board is provided by the YuzukiHD Buildroot external tree
(buildroot-external-yuzukihd).

Two dev/ramdisk defconfigs build the initramfs used for bring-up/debug:

  yuzukihd_yuzukineko_ramdisk_defconfig          - Buildroot internal musl
                                                   toolchain
  yuzukihd_yuzukineko_xuantie_ramdisk_defconfig  - prebuilt Xuantie musl32
                                                   toolchain, downloaded by
                                                   Buildroot (see the
                                                   BR2_TOOLCHAIN_EXTERNAL_URL
                                                   in it)

The resulting uncompressed initramfs is output/images/rootfs.cpio.

The board has two PSRAM variants, selected with the board Kconfig choice
BR2_BOARD_YUZUKINEKO_PSRAM_S3 / BR2_BOARD_YUZUKINEKO_PSRAM_S4 (default S3):

  variant  SoC     PSRAM              Linux DTB suffix   NOR image
  S3       F101S3  16 MiB APS128M    (none)             yuzukineko-nor.img
  S4       F101S4  32 MiB W958       -s4                yuzukineko-s4-nor.img

The choice patches SyterKit's boards/yuzukineko/board.dts to the matching
dram_para table (S3 is patched with patches/syterkit-psram-s3.patch; SyterKit
is pinned to a commit that carries the W958 table) and picks the Linux
devicetree with the matching memory size.

Six NOR-firmware defconfigs each select a SyterKit SPI bootloader, OpenSBI
fw_jump (YuzukiHD/opensbi sun252i-f101), the Linux Image/dtb
(YuzukiHD/linux-mainline sun252i_f101_7.2), and a SquashFS (xz) rootfs, then
assemble the flashable 16 MiB output/images/yuzukineko{,-s4}-nor.img:

  defconfig                                      --arch  --psram  bootloader
  yuzukihd_yuzukineko_nor_defconfig              rv32    s3       spinor-boot_spi.bin
  yuzukihd_yuzukineko_xuantie_nor_defconfig      rv32    s3       spinor-boot_spi.bin
  yuzukihd_yuzukineko_rv64i_nor_defconfig        rv64i   s3       spinor-boot-rv64i_spi.bin
  yuzukihd_yuzukineko_s4_nor_defconfig           rv32    s4       spinor-boot_spi.bin
  yuzukihd_yuzukineko_xuantie_s4_nor_defconfig   rv32    s4       spinor-boot_spi.bin
  yuzukihd_yuzukineko_rv64i_s4_nor_defconfig     rv64i   s4       spinor-boot-rv64i_spi.bin

  defconfig                                      Linux defconfig                  DTB
  yuzukihd_yuzukineko_nor_defconfig              sun252i_f101_yuzukineko          sun252i-f101-yuzukineko.dtb
  yuzukihd_yuzukineko_xuantie_nor_defconfig      sun252i_f101_yuzukineko          sun252i-f101-yuzukineko.dtb
  yuzukihd_yuzukineko_rv64i_nor_defconfig        sun252i_f101_rv64_yuzukineko     sun252i-f101-yuzukineko-rv64i.dtb
  yuzukihd_yuzukineko_s4_nor_defconfig           sun252i_f101_yuzukineko          sun252i-f101-yuzukineko-s4.dtb
  yuzukihd_yuzukineko_xuantie_s4_nor_defconfig   sun252i_f101_yuzukineko          sun252i-f101-yuzukineko-s4.dtb
  yuzukihd_yuzukineko_rv64i_s4_nor_defconfig     sun252i_f101_rv64_yuzukineko     sun252i-f101-yuzukineko-rv64i-s4.dtb

The internal-musl F101 NOR defconfigs use the x86_64 Xuantie-900 ELF/Newlib
toolchain. The Xuantie musl32 NOR defconfigs reuse their rootfs toolchain.
BR2_TARGET_SYTERKIT_DEFCONFIG names the SyterKit defconfig target;
BR2_TARGET_SYTERKIT_IMAGE is the binary path relative to SyterKit's output
directory. Its parent directory names the make target, and its basename is
installed in output/images. The NOR script expects the filenames below.
The post-image script takes an architecture and a PSRAM variant after the
images directory (the PSRAM variant defaults to s3):

  --arch rv32   selects output/images/spinor-boot_spi.bin
  --arch rv64i  selects output/images/spinor-boot-rv64i_spi.bin
  --psram s3    selects sun252i-f101-yuzukineko{,-rv64i}.dtb and writes
                output/images/yuzukineko-nor.img
  --psram s4    selects sun252i-f101-yuzukineko{,-rv64i}-s4.dtb and writes
                output/images/yuzukineko-s4-nor.img

Each NOR defconfig supplies the matching arguments through
BR2_ROOTFS_POST_IMAGE_SCRIPT_ARGS using the BR2_BOARD_YUZUKINEKO_PSRAM and
BR2_BOARD_YUZUKINEKO_DTS_NAME helper symbols from Config.in.

NOR layout produced by board/yuzukihd/yuzukineko/scripts/post-image-nor.sh:
  0x000000 bootloader  spinor-boot{,-rv64i}_spi.bin  (SyterKit, up to 64 KiB)
  0x010000 device tree sun252i-f101-yuzukineko*.dtb  (256 KiB)
  0x050000 fw_jump.bin OpenSBI fw_jump      (512 KiB)
  0x0d0000 Image       Linux kernel         (6 MiB)
  0x6d0000 rootfs      rootfs.squashfs      (actual size, up to 0xf00000)
  0xf00000 overlay     last 1 MiB, erased   (JFFS2 overlayfs upper)

The same layout is defined as MTD fixed partitions in the kernel DT
(arch/riscv/boot/dts/allwinner/sun252i-f101-yuzukineko-common.dtsi, flash@0).

Build (e.g. the Xuantie ramdisk dev image) from the upstream buildroot tree,
pointing BR2_EXTERNAL at this directory:

    make BR2_EXTERNAL=/path/to/buildroot-external-yuzukihd \
        yuzukihd_yuzukineko_xuantie_ramdisk_defconfig
    make

This configuration targets the F101 C907 CPU as rv32imafdc with the ilp32d
ABI. It provides a BusyBox root filesystem and a login prompt (getty) on the
board console UART1 / ttyS1 at 115200 baud. It intentionally builds no
kernel, firmware, or storage image; load rootfs.cpio as an initrd, or link
it into the board kernel as an initramfs.

The F101 kernel configuration must enable devtmpfs and mount it at boot. Use
the kernel command line console=ttyS1,115200.
