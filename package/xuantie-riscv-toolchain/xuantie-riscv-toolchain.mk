################################################################################
#
# xuantie-riscv-toolchain
#
################################################################################

XUANTIE_RISCV_TOOLCHAIN_VERSION = V3.2.0-20250627
XUANTIE_RISCV_TOOLCHAIN_SITE = https://occ-oss-prod.oss-cn-hangzhou.aliyuncs.com/resource//1751370399722
XUANTIE_RISCV_TOOLCHAIN_SOURCE = Xuantie-900-gcc-elf-newlib-x86_64-$(XUANTIE_RISCV_TOOLCHAIN_VERSION).tar.gz
XUANTIE_RISCV_TOOLCHAIN_LICENSE = Unknown (prebuilt toolchain archive has no license manifest)

HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_DIR = $(HOST_DIR)/opt/xuantie-riscv-toolchain

define HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_CMDS
	rm -rf $(HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_DIR)
	mkdir -p $(HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_DIR)
	cp -rf $(@D)/bin $(@D)/include $(@D)/lib $(@D)/lib64 \
		$(@D)/libexec $(@D)/riscv64-unknown-elf $(@D)/share \
		$(HOST_XUANTIE_RISCV_TOOLCHAIN_INSTALL_DIR)/
endef

$(eval $(host-generic-package))
