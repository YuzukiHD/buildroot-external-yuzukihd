################################################################################
#
# camera-capture
#
################################################################################

CAMERA_CAPTURE_VERSION = 1.0
CAMERA_CAPTURE_SITE = $(BR2_EXTERNAL_YUZUKIHD_PATH)/package/camera-capture/src
CAMERA_CAPTURE_SITE_METHOD = local
CAMERA_CAPTURE_LICENSE = MIT
CAMERA_CAPTURE_DEPENDENCIES = opencv4 libawispapi libcedarc

define CAMERA_CAPTURE_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(TARGET_CXX) $(TARGET_CXXFLAGS) -O2 -Wall \
		-std=c++14 \
		-I$(STAGING_DIR)/usr/include \
		-I$(STAGING_DIR)/usr/include/opencv4 \
		-I$(STAGING_DIR)/usr/include/libisp/include \
		-I$(STAGING_DIR)/usr/include/libcedarc/include \
		-I$(STAGING_DIR)/usr/include/libcedarc/base/include \
		$(@D)/camera-capture.cpp \
		-L$(STAGING_DIR)/usr/lib \
		-Wl,-rpath-link,$(STAGING_DIR)/usr/lib \
		$(TARGET_LDFLAGS) \
		-lopencv_imgcodecs -lopencv_imgproc -lopencv_core \
		-lAWIspApi -lvencoder -lvenc_base -lvenc_common \
		-lMemAdapter -lVE -lcdc_base -ldl -lpthread -lm \
		-o $(@D)/camera-capture
endef

define CAMERA_CAPTURE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/camera-capture \
		$(TARGET_DIR)/usr/bin/camera-capture
endef

$(eval $(generic-package))
