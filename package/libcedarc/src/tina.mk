############################################################################################
# 			libcedarc for tina(OpenWrt) Linux
#
#	compile libcedarc of tina(OpenWrt).
#
# Version: v1.0
# Date   : 2024-5-17
# Author : PDC-PD5
############################################################################################
export PACKAGE_TOP := $(shell pwd)
CUR_PATH := .
CUR_INSTALLDEV_DIR := $(CUR_PATH)/InstallDev
CUR_INSTALL_DIR := $(CUR_PATH)/install

CP:=cp -p

.PHONY: all clean Compile InstallDev install

all: Compile InstallDev install
	@echo ==================================================
	@echo build libcedarc done!
	@echo ==================================================

Compile:
	@echo ==================================================
	@echo compile libcedarc
	@echo ==================================================
#libcedarc debug: ve, vencoder/libcodec/build.mk, vdecoder/videoengine, vdecoder/videoengine/h264, vdecoder/videoengine/h265, vdecoder/videoengine/mjpeg
#libcedarc release: library.
	make -C base                    -f tina.mk  all
##  	make -C ve                      -f tina.mk  all
	make -C library                 -f tina.mk  all
	make -C memory                  -f tina.mk  all
ifeq ($(LIBCEDARCCFG_VENC),Y)
	make -C vencoder/base            -f tina.mk  all
##  	make -C vencoder/libcodec/common -f tina.mk  all
##    ifeq ($(USE_VENC_H264),true)
##  	make -C vencoder/libcodec/h264   -f tina.mk  all
##    endif
##    ifeq ($(USE_VENC_H265),true)
##  	make -C vencoder/libcodec/h265   -f tina.mk  all
##    endif
##    ifeq ($(USE_VENC_JPEG),true)
##  	make -C vencoder/libcodec/jpeg   -f tina.mk  all
##    endif
	make -C vencoder                 -f tina.mk  all
endif
ifeq ($(LIBCEDARCCFG_VDEC),Y)
##  	make -C vdecoder/videoengine            -f tina.mk  all
	make -C vdecoder                        -f tina.mk  all
##    ifeq ($(USE_VDEC_H264),true)
##  	make -C vdecoder/videoengine/h264       -f tina.mk  all
##    endif
##    ifeq ($(USE_VDEC_H265),true)
##  	make -C vdecoder/videoengine/h265       -f tina.mk  all
##    endif
##    ifeq ($(USE_VDEC_JPEG),true)
##  	make -C vdecoder/videoengine/mjpegplus      -f tina.mk  all
##    endif
endif
ifeq ($(COMPILE_PATTERN_DEMO),Y)
	make -C demo/patternDemo      -f tina.mk  all
endif
ifeq ($(COMPILE_VENCODE_DEMO),Y)
	make -C demo/vencoderDemo      -f tina.mk  all
endif
	@echo compile libcedarc done!

InstallDev:
	@echo "install dev of libcedarc"
	mkdir -p $(CUR_INSTALLDEV_DIR)/usr/lib
	mkdir -p $(CUR_INSTALLDEV_DIR)/usr/include/libcedarc
	mkdir -p $(CUR_INSTALLDEV_DIR)/usr/include/libcedarc/base/include
	$(CP) -r $(CUR_PATH)/include $(CUR_INSTALLDEV_DIR)/usr/include/libcedarc
	$(CP) -r $(CUR_PATH)/base/include/UserKernelAdapter.h $(CUR_INSTALLDEV_DIR)/usr/include/libcedarc/base/include
	find $(CUR_PATH)/base \( -name "libcdc_base.a" -o -name "libcdc_base.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;
	if [ -d $(CUR_PATH)/library/out ]; then \
		find $(CUR_PATH)/library/out \( -name "*.a" -o -name "*.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;; \
	fi
	find $(CUR_PATH)/memory \( -name "libMemAdapter.a" -o -name "libMemAdapter.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;
	find $(CUR_PATH)/vencoder/base \( -name "libvenc_base.a" -o -name "libvenc_base.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;
	find $(CUR_PATH)/vencoder -maxdepth 1 \( -name "libvencoder.a" -o -name "libvencoder.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;
	find $(CUR_PATH)/vdecoder -maxdepth 1 \( -name "libvdecoder.a" -o -name "libvdecoder.so" \) -exec $(CP) {} $(CUR_INSTALLDEV_DIR)/usr/lib \;
	@echo "install dev of libcedarc done!"

install:
	@echo "install of libcedarc"
	mkdir -p $(CUR_INSTALL_DIR)/usr/lib
	find $(CUR_PATH)/base -name "libcdc_base.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;
	if [ -d $(CUR_PATH)/ve ]; then \
		find $(CUR_PATH)/ve -name "libVE.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;; \
	fi
	if [ -d $(CUR_PATH)/library/out ]; then \
		find $(CUR_PATH)/library/out -name "*.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;; \
	fi
	find $(CUR_PATH)/memory -name "libMemAdapter.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;
	find $(CUR_PATH)/vencoder/base -name "libvenc_base.so"  -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;
	find $(CUR_PATH)/vencoder -maxdepth 1 -name "libvencoder.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;
	find $(CUR_PATH)/vdecoder -maxdepth 1 -name "libvdecoder.so" -exec $(CP) {} $(CUR_INSTALL_DIR)/usr/lib \;
	mkdir -p $(CUR_INSTALL_DIR)/etc
	if [ -d $(CUR_PATH)/config ]; then \
		find $(CUR_PATH)/config -name "cedarc.conf" -exec $(CP) {} $(CUR_INSTALL_DIR)/etc \;; \
	fi
	@echo "install of libcedarc done!"

clean:
	@echo ==================================================
	@echo clean libcedarc
	@echo ==================================================
#libcedarc debug: ve, vencoder/libcodec/build.mk, vdecoder/videoengine, vdecoder/videoengine/h264, vdecoder/videoengine/h265, vdecoder/videoengine/mjpeg
#libcedarc release: library.
	make -C base     -f tina.mk     clean
##  	make -C ve       -f tina.mk     clean
	make -C library -f tina.mk  clean
	make -C memory -f tina.mk   clean
	make -C vencoder/base -f tina.mk clean
##  	make -C vencoder/libcodec/common    -f tina.mk  clean
##  	make -C vencoder/libcodec/h264      -f tina.mk  clean
##  	make -C vencoder/libcodec/h265      -f tina.mk  clean
##  	make -C vencoder/libcodec/jpeg      -f tina.mk  clean
	make -C vencoder -f tina.mk clean
##  	make -C vdecoder/videoengine        -f tina.mk  clean
	make -C vdecoder -f tina.mk clean
##  	make -C vdecoder/videoengine/h264       -f tina.mk  clean
##  	make -C vdecoder/videoengine/h265       -f tina.mk  clean
##  	make -C vdecoder/videoengine/mjpegplus      -f tina.mk  clean
ifeq ($(COMPILE_PATTERN_DEMO),Y)
	make -C demo/patternDemo      -f tina.mk  clean
endif
ifeq ($(COMPILE_VENCODE_DEMO),Y)
	make -C demo/vencoderDemo      -f tina.mk  clean
endif
	rm -rf $(CUR_INSTALLDEV_DIR)
	rm -rf $(CUR_INSTALL_DIR)
	@echo clean libcedarc done!

