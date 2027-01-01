############################################
## configurations: sdv-v316-tina
############################################
include $(MODULE_TOP)/config/config_common.mk

ifeq ($(USE_IOMMU), true)
LOCAL_CFLAGS += -DCONF_USE_IOMMU
endif

ifeq ($(USE_ION_SIZE_POOL_HEAP), true)
LOCAL_CFLAGS += -DCONF_USE_ION_SIZE_POOL_HEAP
endif

ifeq ($(USE_VENC_H264), true)
LOCAL_CFLAGS += -DCONF_ENABLE_VENC_H264
endif

ifeq ($(USE_VENC_H265), true)
LOCAL_CFLAGS += -DCONF_ENABLE_VENC_H265
endif

ifeq ($(USE_VENC_JPEG), true)
LOCAL_CFLAGS += -DCONF_ENABLE_VENC_JPEG
endif

ifeq ($(VENC_SUPPORT_EXT_PARAM),Y)
LOCAL_CFLAGS += -DVENC_SUPPORT_EXT_PARAM=1
else
LOCAL_CFLAGS += -DVENC_SUPPORT_EXT_PARAM=0
endif

ifeq ($(USE_VDEC_H264), true)
LOCAL_CFLAGS += -DCONFIG_ENABLE_DECODER_H264
endif

ifeq ($(USE_VDEC_H265), true)
LOCAL_CFLAGS += -DCONFIG_ENABLE_DECODER_H265
endif

ifeq ($(USE_VDEC_JPEG), true)
LOCAL_CFLAGS += -DCONFIG_ENABLE_DECODER_MJPEGPLUS
endif

ifeq ($(LIBCEDARCCFG_COMPILE_STATIC_LIB), Y)
LOCAL_CFLAGS += -DCONFIG_COMPILE_STATIC_LIB
endif

## 1. linux kernel version
ifneq (,$(findstring CONF_KERNEL_VERSION_5_4,$(KERNEL_VERSION)))
LOCAL_CFLAGS += -DCONF_KERNEL_VERSION_5_4
else
LOCAL_CFLAGS += -D$(KERNEL_VERSION)
endif

## 2. gpu
#LOCAL_CFLAGS += -DCONF_MALI_GPU
#LOCAL_CFLAGS += -DCONF_IMG_GPU

## 3. new display framework
#NEW_DISPLAY = yes

## 4. suporrt 4K 30fps recoder
#LOCAL_CFLAGS += -DCONF_SUPPORT_4K_30FPS_RECORDER

## 5. audio decoder soundtouch
#LOCAL_CFLAGS += -CONFIG_ADECODER_SUPPORT_SOUNDTOUCH

## 6. ve ipc
#LOCAL_CFLAGS += -DCONFIG_VE_IPC_ENABLE

## 7. for decoder to decrease vbv buffer size
LOCAL_CFLAGS += -DCONF_SIMPLE_PARSER_CASE
# compile static lib (for debug)
include $(MODULE_TOP)/config/config_static_compile.mk

CEDARC_CFLAGS := ${LOCAL_CFLAGS}
