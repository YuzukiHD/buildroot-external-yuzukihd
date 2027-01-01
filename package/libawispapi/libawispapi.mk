################################################################################
#
# libawispapi
#
################################################################################

# Local copy of the V821 ISP library from the Tina V821 SDK.  The source
# tree carries the GC2083 sensor tuning headers and the prebuilt static
# ISP algorithm libraries (glibc and musl variants) from tina-v821.
LIBAWISPAPI_VERSION = 1.0
LIBAWISPAPI_SITE = $(BR2_EXTERNAL_YUZUKIHD_PATH)/package/libawispapi/src
LIBAWISPAPI_SITE_METHOD = local
LIBAWISPAPI_LICENSE = Allwinner proprietary
LIBAWISPAPI_INSTALL_STAGING = YES

ifeq ($(BR2_TOOLCHAIN_USES_GLIBC),y)
LIBAWISPAPI_LIBC = glibc
else
LIBAWISPAPI_LIBC = musl
endif

LIBAWISPAPI_MAKE_OPTS = \
	CC="$(TARGET_CC)" \
	AR="$(TARGET_AR)" \
	CXX="$(TARGET_CXX)" \
	CFLAGS="$(TARGET_CFLAGS) -O2 -fPIC -DUSE_STD_LOG" \
	LDFLAGS="$(TARGET_LDFLAGS)" \
	SENSOR_NAME=gc2083 \
	LIBISP_CFG_TOOLCHAIN_LIBC=$(LIBAWISPAPI_LIBC) \
	LIBISP_CFG_COMPILE_STATIC_LIB=Y \
	LIBISP_CFG_COMPILE_DYNAMIC_LIB=N \
	LIBISP_CFG_LIBISPAPI=Y \
	LIBISP_CFG_FASTBOOT=N \
	LIBISP_CFG_AWTUNNING_APP=N \
	LICHEE_PLATFORM_OS=tina

define LIBAWISPAPI_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(LIBAWISPAPI_MAKE_OPTS) \
		INSTALL_PREFIX=$(STAGING_DIR) libAWIspApi.so
endef

define LIBAWISPAPI_INSTALL_STAGING_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(LIBAWISPAPI_MAKE_OPTS) \
		INSTALL_PREFIX=$(STAGING_DIR) install
endef

define LIBAWISPAPI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/libAWIspApi.so \
		$(TARGET_DIR)/usr/lib/libAWIspApi.so
endef

$(eval $(generic-package))
