################################################################################
#
# v821-firmware
#
################################################################################

V821_FIRMWARE_VERSION = 1.0
V821_FIRMWARE_SITE = $(BR2_EXTERNAL_YUZUKIHD_PATH)/package/v821-firmware
V821_FIRMWARE_SITE_METHOD = local
V821_FIRMWARE_LICENSE = Proprietary (Allwinner prebuilt firmware blobs)
V821_FIRMWARE_INSTALL_TARGET = YES
V821_FIRMWARE_INSTALL_IMAGES = YES

# WiFi firmware loaded by the v821_smac driver via request_firmware(),
# and the E907 RTOS firmware loaded by the sunxi remoteproc driver
# (firmware-name = "amp_rv0.bin" in the kernel DTS).
define V821_FIRMWARE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/boot_v821b.bin $(TARGET_DIR)/lib/firmware/boot_v821b.bin
	$(INSTALL) -D -m 0644 $(@D)/fw_mac_v821b.bin $(TARGET_DIR)/lib/firmware/fw_mac_v821b.bin
	$(INSTALL) -D -m 0644 $(@D)/sdd_v821b.bin $(TARGET_DIR)/lib/firmware/sdd_v821b.bin
	$(INSTALL) -D -m 0644 $(@D)/amp_rv0.bin $(TARGET_DIR)/lib/firmware/amp_rv0.bin
endef

# The E907 RTOS image is loaded from the SD card boot partition by
# SyterKit. OpenSBI fw_dynamic is built by the opensbi Buildroot package.
define V821_FIRMWARE_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0644 $(@D)/amp_rv0.bin $(BINARIES_DIR)/amp_rv0.bin
endef

$(eval $(generic-package))
