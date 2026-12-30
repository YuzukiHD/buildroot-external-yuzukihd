# V821 firmware blobs

Prebuilt firmware files for the Allwinner V821 (sun300iw1p1) / Avaota F1.

| File | Installed as | Source |
| --- | --- | --- |
| `boot_v821b.bin` | `/lib/firmware/boot_v821b.bin` | Allwinner V821 open SDK rootfs (`device/config/rootfs_tar/rootfs_v821_perf2b_openwrt.tar.gz`, `/lib/firmware/`); identical to tina-v861 `v821b_wlan/boot_v821b.bin` |
| `fw_mac_v821b.bin` | `/lib/firmware/fw_mac_v821b.bin` | tina-v861 `platform/allwinner/wireless/firmware/v821b_wlan/fw_mac_v821b.bin` (label `XR_C35.03.01_46.10.22_00.00`, v22, May 2026) |
| `sdd_v821b.bin` | `/lib/firmware/sdd_v821b.bin` | Allwinner V821 open SDK rootfs (`/lib/firmware/`) |
| `amp_rv0.bin` | `/lib/firmware/amp_rv0.bin` | Built from `Allwinner-Technology/rtos` (branch `sun300iw1-v821`), project `v821_e907_perf2b`, with `CONFIG_DRIVERS_V821_USE_SIP_WIFI=y`, `# CONFIG_INIT_NET_STACK is not set` and `CONFIG_XRADIO_WLAN_PHY_LIB_LINK_V821B=y` (SMAC mode, V821B PHY library Y25) |

The three `*_v821b.bin` files are requested by the `v821_smac` Linux
driver via `request_firmware()` and are specific to the V821B silicon
(V821L2-WXX). The firmware must match the V821B PHY library (Y25): use
the C35/v22 `fw_mac_v821b.bin` above. The newer C36/v49 firmware shipped
in some SDK rootfs images belongs to the V821WB2 PHY (Y47) and fails to
calibrate the V821B 2.4 GHz RF path.

The `amp_rv0.bin` ELF runs on the E907 MCU, loaded by SyterKit before
Linux starts; the Linux `sunxi_rproc` driver attaches to it
(`firmware-name = "amp_rv0.bin"`). It provides the WiFi PHY/RPMSG service
for the SMAC driver as well as the Amp/PM services.

OpenSBI is no longer a prebuilt blob here: Buildroot builds
`fw_dynamic.bin` from `YuzukiHD/opensbi` (branch `sun300iw1`), which is
packed into the boot partition as `opensbi.bin`.

To rebuild `amp_rv0.bin` from source:

```sh
# inside a synced Allwinner V821 open SDK (repo init -m v821/default.xml)
cd rtos/lichee/rtos/projects/v821_e907/perf2b
sed -i 's/^# CONFIG_DRIVERS_V821_USE_SIP_WIFI is not set/CONFIG_DRIVERS_V821_USE_SIP_WIFI=y/' defconfig
sed -i 's/^CONFIG_INIT_NET_STACK=y/# CONFIG_INIT_NET_STACK is not set/' defconfig
cd -
LICHEE_TOP_DIR=$PWD bash rtos/tools/scripts/build_rtos.sh \
    $PWD/rtos v821_e907_perf2b $PWD/out/amp_rv0.bin
```
