################################################################################
#
# syterkit
#
################################################################################

SYTERKIT_VERSION = 838ceaf12523c2de00bc465f357bbc194e1b0f11
SYTERKIT_SITE = $(call github,YuzukiHD,SyterKit,$(SYTERKIT_VERSION))
SYTERKIT_LICENSE = GPL-2.0+
SYTERKIT_LICENSE_FILES = LICENSE
SYTERKIT_DEPENDENCIES = \
	host-bison \
	host-flex \
	host-ncurses \
	host-pkgconf
ifeq ($(BR2_TARGET_SYTERKIT_USE_XUANTIE_TOOLCHAIN),y)
SYTERKIT_DEPENDENCIES += host-xuantie-riscv-toolchain
SYTERKIT_ADD_TOOLCHAIN_DEPENDENCY = NO
SYTERKIT_CROSS_COMPILE = $(HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_DIR)/bin/riscv64-unknown-elf-
else
SYTERKIT_CROSS_COMPILE = $(TARGET_CROSS)
endif
SYTERKIT_ADD_SKELETON_DEPENDENCY = NO
SYTERKIT_ADD_CCACHE_DEPENDENCY = NO
SYTERKIT_INSTALL_TARGET = NO
SYTERKIT_INSTALL_IMAGES = YES

SYTERKIT_DEFCONFIG = $(call qstrip,$(BR2_TARGET_SYTERKIT_DEFCONFIG))
SYTERKIT_IMAGE = $(call qstrip,$(BR2_TARGET_SYTERKIT_IMAGE))
SYTERKIT_APP = $(notdir $(patsubst %/,%,$(dir $(SYTERKIT_IMAGE))))
SYTERKIT_OUTPUT_DIR = $(@D)/buildroot-output
SYTERKIT_MAKE_OPTS = \
	O=$(SYTERKIT_OUTPUT_DIR) \
	CROSS_COMPILE=$(SYTERKIT_CROSS_COMPILE) \
	HOSTCC="$(HOSTCC_NOCCACHE)" \
	HOSTPKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)"

define SYTERKIT_CONFIGURE_CMDS
	$(HOST_MAKE_ENV) $(MAKE) -C $(@D) $(SYTERKIT_MAKE_OPTS) \
		$(SYTERKIT_DEFCONFIG)
	$(SED) 's/^CONFIG_RUST_FFI=y$$/# CONFIG_RUST_FFI is not set/' \
		$(SYTERKIT_OUTPUT_DIR)/.config
	$(HOST_MAKE_ENV) $(MAKE) -C $(@D) $(SYTERKIT_MAKE_OPTS) olddefconfig
endef

define SYTERKIT_BUILD_CMDS
	$(HOST_MAKE_ENV) $(MAKE) -C $(@D) $(SYTERKIT_MAKE_OPTS) \
		$(SYTERKIT_APP)
endef

define SYTERKIT_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0644 \
		$(SYTERKIT_OUTPUT_DIR)/$(SYTERKIT_IMAGE) \
		$(BINARIES_DIR)/$(notdir $(SYTERKIT_IMAGE))
endef

# SyterKit's board.dts carries the 32 MiB W958 (F101S4) dram_para table.
# Replace it with the 16 MiB APS128M (F101S3) table when that board is
# selected; the eFuse type detection still verifies the part at boot.
ifeq ($(BR2_BOARD_YUZUKINEKO_PSRAM_S3),y)
define SYTERKIT_APPLY_PSRAM_S3
	$(APPLY_PATCHES) $(@D) \
		$(BR2_EXTERNAL_YUZUKIHD_PATH)/board/yuzukihd/yuzukineko/patches \
		syterkit-psram-s3.patch
endef
SYTERKIT_POST_PATCH_HOOKS += SYTERKIT_APPLY_PSRAM_S3
endif

ifeq ($(BR2_TARGET_SYTERKIT)$(BR_BUILDING),yy)
ifeq ($(SYTERKIT_DEFCONFIG),)
$(error No SyterKit defconfig target specified, check BR2_TARGET_SYTERKIT_DEFCONFIG)
endif
ifeq ($(SYTERKIT_IMAGE),)
$(error No SyterKit binary path specified, check BR2_TARGET_SYTERKIT_IMAGE)
endif
endif

$(eval $(generic-package))
