################################################################################
#
# libcedarc
#
################################################################################

# Allwinner V821 (sun300iw1) CedarC hardware video/JPEG codec library from the
# Tina V821 SDK. Carries prebuilt VE/codec libraries (musl and glibc variants)
# alongside the open-source base, memory adapter, and vencoder/vdecoder wrappers.
LIBCEDARC_VERSION = 1.0
LIBCEDARC_SITE = $(BR2_EXTERNAL_YUZUKIHD_PATH)/package/libcedarc/src
LIBCEDARC_SITE_METHOD = local
LIBCEDARC_LICENSE = Allwinner proprietary
LIBCEDARC_INSTALL_STAGING = YES

ifeq ($(BR2_TOOLCHAIN_USES_GLIBC),y)
LIBCEDARC_LIBC = glibc
else
LIBCEDARC_LIBC = musl
endif

LIBCEDARC_MAKE_ENV = \
	$(TARGET_MAKE_ENV) \
	LICHEE_IC=v821 \
	KERNEL_VERSION=CONF_KERNEL_VERSION_5_4_ANSC \
	LIBCEDARCCFG_TOOLCHAIN_LIBC=$(LIBCEDARC_LIBC) \
	LIBCEDARCCFG_COMPILE_DYNAMIC_LIB=Y \
	LIBCEDARCCFG_COMPILE_STATIC_LIB=N \
	LIBCEDARCCFG_VENC=Y \
	USE_VENC_H264=true \
	USE_VENC_H265=false \
	USE_VENC_JPEG=true \
	VENC_SUPPORT_EXT_PARAM=N \
	LIBCEDARCCFG_VDEC=Y \
	USE_VDEC_H264=false \
	USE_VDEC_H265=false \
	USE_VDEC_JPEG=true \
	USE_IOMMU=false \
	USE_ION_SIZE_POOL_HEAP=true \
	COMPILE_PATTERN_DEMO=N \
	COMPILE_VENCODE_DEMO=N \
	STAGING_DIR=$(STAGING_DIR)

LIBCEDARC_MAKE_OPTS = \
	ARCH="$(ARCH)" \
	CC="$(TARGET_CC)" \
	CXX="$(TARGET_CXX)" \
	AR="$(TARGET_AR)" \
	CFLAGS="$(TARGET_CFLAGS) -O2 -fPIC" \
	CXXFLAGS="$(TARGET_CXXFLAGS) -O2 -fPIC" \
	LDFLAGS="$(TARGET_LDFLAGS)"

define LIBCEDARC_BUILD_CMDS
	$(LIBCEDARC_MAKE_ENV) $(MAKE1) -C $(@D) -f tina.mk $(LIBCEDARC_MAKE_OPTS) all
endef

define LIBCEDARC_INSTALL_STAGING_CMDS
	$(INSTALL) -d $(STAGING_DIR)/usr/include/libcedarc/base/include
	cp -a $(@D)/InstallDev/usr/include/libcedarc/* $(STAGING_DIR)/usr/include/libcedarc/
	cp -a $(@D)/InstallDev/usr/lib/*.so $(STAGING_DIR)/usr/lib/
endef

define LIBCEDARC_INSTALL_TARGET_CMDS
	$(INSTALL) -d $(TARGET_DIR)/usr/lib $(TARGET_DIR)/etc
	cp -a $(@D)/install/usr/lib/*.so $(TARGET_DIR)/usr/lib/
	$(INSTALL) -m 0644 $(@D)/install/etc/cedarc.conf $(TARGET_DIR)/etc/cedarc.conf
endef

$(eval $(generic-package))
