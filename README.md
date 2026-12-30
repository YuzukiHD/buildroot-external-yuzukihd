# buildroot-external-yuzukihd

External tree for [Buildroot](https://buildroot.org) with custom packages
and board configurations for YuzukiHD boards.

All YuzukiHD board support and extra features live here **outside** the
upstream `buildroot` checkout, so the upstream tree stays pristine and can
be updated freely. `BR2_EXTERNAL` is the official Buildroot mechanism for
this; see the [Buildroot manual](https://buildroot.org/downloads/manual/manual.html#outside-br-custom).

## Layout

```
configs/    board defconfigs (make BR2_EXTERNAL=<this dir> <name>_defconfig)
board/      board support files: readme, rootfs overlays, post-build scripts
boot/       bootloaders built as part of the firmware image
package/    custom packages (each in package/<name>/)
external.desc / Config.in / external.mk   BR2_EXTERNAL plumbing
```

## Boards

### Avaota F1 (Allwinner V821 / sun300iw1p1)

- Defconfig:
  - `configs/yuzukihd_avaota-f1_defconfig` — Buildroot internal musl
    toolchain (riscv32 ilp32); builds `images/sdcard.img` (FAT boot
    partition with `opensbi.bin`, `Image`, `sunxi.dtb`, `amp_rv0.bin`
    plus the ext4 rootfs) and `images/boot_spi.bin` (SyterKit A27L2
    bootloader for SPI NOR offset 0).
- Boot chain: SPI NOR SyterKit (YuzukiHD/SyterKit) -> SD card FAT
  partition -> OpenSBI fw_dynamic (YuzukiHD/opensbi `sun300iw1`) ->
  Linux (Allwinner-Technology/linux `sun300iw1-v821` with the
  Allwinner-Technology/bsp sources from `package/allwinner-bsp`) rootfs
  on `/dev/mmcblk0p2`.
- WiFi: Linux `v821_smac` (cfg80211/nl80211) + E907 RTOS `amp_rv0.bin`
  built in SMAC mode (V821B Y25 PHY library) + matched C35/v22 SiP
  firmware from `package/v821-firmware`, plus `CONFIG_AW_TRNG=y` for
  early CRNG seeding, with wpa_supplicant / wpa_cli / hostapd / iw /
  wireless-regdb and `wifi-connect` on the target. See
  `board/yuzukihd/avaota-f1/readme.txt` for details.

### YuzukiNeko (Allwinner SUN252I-F101)

- Defconfigs:
  - `configs/yuzukihd_yuzukineko_ramdisk_defconfig` — Buildroot internal musl
    toolchain; builds the dev initramfs (`rootfs.cpio`)
  - `configs/yuzukihd_yuzukineko_xuantie_ramdisk_defconfig` — prebuilt
    **Xuantie** musl32 toolchain (downloaded by Buildroot from the URL in
    the defconfig); builds the dev initramfs
  - `configs/yuzukihd_yuzukineko_nor_defconfig` — internal musl toolchain;
    builds the **F101S3 NOR firmware** image
  - `configs/yuzukihd_yuzukineko_xuantie_nor_defconfig` — Xuantie toolchain;
    builds the **F101S3 NOR firmware** image
  - `configs/yuzukihd_yuzukineko_rv64i_ramdisk_defconfig` — internal musl
    toolchain; builds an RV64I dev initramfs (`rootfs.cpio`)
  - `configs/yuzukihd_yuzukineko_rv64i_nor_defconfig` — internal musl
    toolchain; builds the RV64I **F101S3 NOR firmware** image
  - `configs/yuzukihd_yuzukineko_s4_nor_defconfig` — internal musl toolchain;
    builds the **F101S4 NOR firmware** image
  - `configs/yuzukihd_yuzukineko_xuantie_s4_nor_defconfig` — Xuantie toolchain;
    builds the **F101S4 NOR firmware** image
  - `configs/yuzukihd_yuzukineko_rv64i_s4_nor_defconfig` — internal musl
    toolchain; builds the RV64I **F101S4 NOR firmware** image
- The PSRAM variant is selected by `board/yuzukihd/yuzukineko/Config.in`
  (menuconfig `BR2_BOARD_YUZUKINEKO_PSRAM_S3` / `..._S4`). F101S3 (V1.3/V1.4)
  carries 16 MiB of APS128M PSRAM and F101S4 (V1.5/V1.6) carries 32 MiB of
  W958 PSRAM. The choice sets:
  - the SyterKit PSRAM parameter table: SyterKit is pinned to a commit whose
    `boards/yuzukineko/board.dts` carries the W958 table; for F101S3 the
    package applies `board/yuzukihd/yuzukineko/patches/syterkit-psram-s3.patch`
    to replace it with the APS128M table;
  - the Linux devicetree memory size: S3 builds
    `sun252i-f101-yuzukineko{,-rv64i}.dtb` (16 MiB) and S4 builds
    `sun252i-f101-yuzukineko{,-rv64i}-s4.dtb` (32 MiB).
- Each NOR defconfig selects its SyterKit defconfig target and binary path
  (`BR2_TARGET_SYTERKIT_DEFCONFIG` and `BR2_TARGET_SYTERKIT_IMAGE`). It builds
  the selected bootloader (`spinor-boot_spi.bin` or
  `spinor-boot-rv64i_spi.bin`), OpenSBI `fw_jump.bin` (`YuzukiHD/opensbi`,
  `sun252i-f101` branch, generic platform + `sun252i-f101` defconfig), and
  the Linux `Image`/dtb
  (`YuzukiHD/linux-mainline`, `sun252i_f101_7.2`, defconfig
  `sun252i_f101_yuzukineko` or `sun252i_f101_rv64_yuzukineko`), then
  `board/yuzukihd/yuzukineko/scripts/post-image-nor.sh` assembles
  `images/yuzukineko-nor.img` (S3) or `images/yuzukineko-s4-nor.img` (S4),
  16 MiB each. Board support files live under
  `board/yuzukihd/yuzukineko/{scripts,overlay,patches}` (packaging scripts,
  patches and rootfs-overlay content merged into the rootfs).

  SyterKit supports ARM32 and RISC-V. It is pinned to a source commit for
  reproducibility. By default it uses the rootfs cross-compiler; the compiler
  must support the CPU selected by the SyterKit defconfig. The F101 NOR
  defconfigs built with Buildroot's internal musl toolchain select the x86_64
  Xuantie-900 ELF/Newlib V3.2.0 toolchain used by SyterKit CI for its
  C907-specific compiler flags. The Xuantie musl32 NOR defconfig reuses its
  rootfs toolchain. The binary path is relative to SyterKit's output directory;
  its parent directory is the SyterKit make target, and its basename is
  installed under `images/`.

  ```
  0x000000  bootloader    images/spinor-boot_spi.bin
                          (SyterKit, up to 64 KiB, loaded by BROM)
  0x010000  device tree   sun252i-f101-yuzukineko{,-rv64i}{,-s4}.dtb
                                                         (reserved 256 KiB)
  0x050000  fw_jump.bin   OpenSBI fw_jump               (reserved 512 KiB)
  0x0d0000  Image         Linux kernel                  (6 MiB)
  0x6d0000  rootfs        rootfs.squashfs (actual size, up to 0xf00000)
  0xf00000  overlay       last 1 MiB, erased (0xFF) for a JFFS2 overlayfs
                          upper on the device
  ```
  This layout is mirrored as MTD fixed partitions in the kernel device tree
  (`sun252i-f101-yuzukineko-common.dtsi`, `flash@0/partitions`).
- Board dir: `board/yuzukihd/yuzukineko/` (see `readme.txt`)

## Adding Custom Software

1. Add a bootloader below `boot/`, or a target/host package below `package/`.
2. Reference `Config.in` from the root `Config.in` of this tree.
3. Add its makefile glob to `external.mk` if its directory is not covered.
4. Enable it in a defconfig.

## Building

```sh
make -C <path-to-upstream-buildroot> O=<build-dir> \
    BR2_EXTERNAL=/path/to/buildroot-external-yuzukihd \
    yuzukihd_yuzukineko_nor_defconfig
make -C <path-to-upstream-buildroot> O=<build-dir>
```

Select the F101S4 board with `yuzukihd_yuzukineko_s4_nor_defconfig` (or the
`xuantie_s4` / `rv64i_s4` variant) or switch `BR2_BOARD_YUZUKINEKO_PSRAM_S4` in
`menuconfig`.
