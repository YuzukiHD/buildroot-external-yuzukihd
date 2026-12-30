YuzukiHD Avaota F1 (Allwinner V821 / sun300iw1p1)
==================================================

This board is provided by the YuzukiHD Buildroot external tree
(buildroot-external-yuzukihd).

Hardware summary
----------------
  SoC      Allwinner V821 (sun300iw1p1): Andes A27L2 Linux core (RV32,
           rv32imafdc, MMU) + XuanTie E907 MCU running the Tina RTOS
  DRAM     64 MiB DDR2 @ 0x80000000
  Storage  16/32 MiB SPI NOR, TF card slot
  WiFi     V821B integrated 2.4 GHz SiP WiFi (XRADIO, hifbypass)

Boot chain
----------
  SPI NOR 0x000000  SyterKit (A27L2 boot app, boot_spi.bin, <= 64 KiB)
                    BROM on the E907 runs SyterKit's arch_boot head, which
                    powers up the A27L2 and hands over to SyterKit's boot
                    app running from SRAM. SyterKit then loads from the FAT
                    boot partition of the SD card:
                      opensbi.bin   OpenSBI fw_dynamic (YuzukiHD/opensbi
                                    sun300iw1)       -> 0x80fc0000
                      Image         Linux Image          -> 0x80400000
                      sunxi.dtb     device tree          -> 0x81fe0000
                      amp_rv0.bin   E907 RTOS ELF copy   -> 0x81244000
                    starts the E907 core with the RTOS segments loaded at
                    0x81000000 (same sequence as Allwinner U-Boot's
                    sunxi_e907_clock_reset/init: RV_CFG boot address +
                    RST_BUS_E907), then starts OpenSBI with a fw_dynamic_info
                    pointing at the kernel Image. OpenSBI enters Linux in
                    S-mode with a0 = hart id, a1 = DTB. The Linux sunxi
                    remoteproc driver sees the E907 running (RPROC_DETACHED)
                    and parses the ELF left in the DTS fw-region.
  SD card  p1 FAT   boot partition: opensbi.bin, Image, sunxi.dtb, amp_rv0.bin
           p2 ext4  Buildroot root filesystem (root=/dev/mmcblk0p2)

  Kernel command line (replaces any stale DTB bootargs in the patched
  SyterKit boot app):
    console=ttyS0,115200 loglevel=8 root=/dev/mmcblk0p2 rootwait rw init=/sbin/init

  Since SyterKit bypasses boot0, it also populates the 256-byte eFuse
  shadow at 0x80ffff00 from the SID controller (needed for the WiFi MAC
  address and PHY trims), enables supervisor CCTL for Linux, and leaves
  UART0 at 115200 baud derived from HOSC before jumping to OpenSBI.

Source components
-----------------
  Kernel   https://github.com/Allwinner-Technology/linux.git (branch
           sun300iw1-v821, pinned commit 9bc26d019...). The kernel config
           is scripts/avaota-f1_defconfig plus
           scripts/linux-avaota-f1.fragment.
  BSP      https://github.com/Allwinner-Technology/bsp.git (branch
           sun300iw1-v821, pinned commit 8bd39a11...), packaged by
           package/allwinner-bsp. The package links the BSP into the
           Linux source tree as bsp/, provides the BSP DTS includes
           from bsp/configs/linux-5.4-ansc, generates
           include/sunxi-autogen.h, and applies its build fix patch for
           the standalone kernel tree.
  DTS      dts/avaota-f1.dts enables the sun300wi-sip-wifi (hifbypass)
           node required by the SMAC WiFi driver and sets
           mmu-type = "riscv,sv32" on cpu0 (OpenSBI disables CPU nodes
           without an MMU type in its FDT fixup).
  Patches  patches/linux/0001..0002 fix vdso symbol generation and module
           relocations for the Buildroot binutils.
  OpenSBI  https://github.com/YuzukiHD/opensbi.git (branch sun300iw1,
           pinned commit a2e71791...), built with PLATFORM=generic,
           PLATFORM_DEFCONFIG=sun300iw1.defconfig and
           FW_TEXT_START=0x80fc0000. The sun300iw1 platform override
           initializes the Andes PLMT timer (0x48400000), PLICSW IPI
           controller (0x48800000), the sunxi-uart console and the A27L2
           L1 I/D caches (the SyterKit SRAM build only enables the
           I-cache; OpenSBI enabling the D-cache is required for normal
           Linux speed).
  SyterKit https://github.com/YuzukiHD/SyterKit (pinned commit
           838ceaf12...). Its boot app loads Image, DTB, OpenSBI fw_dynamic
           and amp_rv0.bin from the FAT boot partition, starts the E907
           and enters OpenSBI.
  Blobs    package/v821-firmware: SiP WiFi firmware (boot_v821b.bin,
           fw_mac_v821b.bin, sdd_v821b.bin -> /lib/firmware) and the E907
           RTOS image (amp_rv0.bin, on the SD boot partition and also in
           /lib/firmware) built in SMAC mode with the V821B Y25 PHY
           library. OpenSBI fw_dynamic is built from YuzukiHD/opensbi and
           installed as images/fw_dynamic.bin (renamed opensbi.bin in the
           boot partition). The matched V821B firmware is the C35/v22 image
           (XR_C35.03.01_46.10.22_00.00); the C36/v49 SDK firmware is for
           the WB2/Y47 PHY and does not receive on the V821B 2.4 GHz path.

WiFi
----
  The Linux v821_smac driver is built as a module (cfg80211/nl80211 based,
  MAC80211 is built into the module's umac). It talks to the E907 RTOS PHY
  service (xradio_rpmsg) over rpmsg and loads the SiP firmware with
  request_firmware() from /lib/firmware. SyterKit starts the E907 with
  amp_rv0.bin from the SD boot partition; the kernel remoteproc driver
  attaches to the running E907. /etc/init.d/S40wifi keeps retrying the
  module load until the RTOS rpmsg endpoint has been announced.

  The kernel config enables the sunxi hardware TRNG (CONFIG_AW_TRNG=y) so
  the CRNG is seeded in time for WPA/WPA2 4-way handshakes. Without it,
  hostapd/wpa_supplicant can reject the first handshake waiting for
  entropy.

  Userspace is the standard Linux wireless stack:
    wpa_supplicant, wpa_cli, wpa_passphrase, hostapd, iw, wireless-regdb

  /etc/init.d/S40wifi modprobes v821_smac, waits for wlan0 and starts
  wpa_supplicant (plus the wpa_cli DHCP action script) when
  /etc/wpa_supplicant.conf contains a network block.

  Quick start on the board (serial console ttyS0, 115200):

    # connect to a network
    wifi-connect "MySSID" "MyPassphrase"
    # or edit /etc/wpa_supplicant.conf and reboot

    wpa_cli -i wlan0 status
    iw dev wlan0 info
    iw dev wlan0 scan | grep SSID
    ifconfig wlan0
    ping 8.8.8.8

  AP mode is possible with hostapd (see /etc/hostapd.conf). The default
  hostapd config uses plain 802.11g (ieee80211n=0, wmm_enabled=0), which
  was verified with WPA2-PSK and full data traffic on this firmware/PHY
  combination; station mode works with 11n APs.

Building
--------
  make -C <path-to-upstream-buildroot> O=<build-dir> \
      BR2_EXTERNAL=/path/to/buildroot-external-yuzukihd \
      yuzukihd_avaota-f1_defconfig
  make -C <path-to-upstream-buildroot> O=<build-dir>

  Output images in <build-dir>/images/:
    sdcard.img      SD card image (boot.vfat + rootfs.ext4), write to TF card
    boot_spi.bin    SyterKit A27L2 boot app, write to SPI NOR offset 0x0

Flashing
--------
  SD card:
    dd if=output/images/sdcard.img of=/dev/sdX bs=4M conv=fsync

  SPI NOR bootloader (from FEL mode, with xfel built with V821 support):
    xfel spinor erase 0x0 <size>
    xfel spinor write 0x0 output/images/boot_spi.bin

  Note: the vendor tinа image uses SPI NOR for everything; this build boots
  the kernel/rootfs from the SD card through SyterKit, matching the
  boards/avaota-f1/app_sram/boot loader design.
