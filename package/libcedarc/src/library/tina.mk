# Makefile for libcedarc/library
CUR_PATH := .
USRINCLUDE:=$(STAGING_DIR)/usr/include
USRLIBDIR:=$(STAGING_DIR)/usr/lib
# STAGING_DIR is exported in rules.mk, so it can be used directly here.
# STAGING_DIR:=.../tina-v316/out/v316-perfnor/staging_dir/target

include $(CUR_PATH)/../config.mk
#set source files here.
SRCCS :=

#include directories
INCLUDE_DIRS :=

LOCAL_SHARED_LIBS :=

LOCAL_STATIC_LIBS :=


LOCAL_PREBULID_LIBS_PATH :=
ifeq ($(LIBCEDARCCFG_TOOLCHAIN_LIBC), musl)
	LOCAL_PREBUILD_LIBS_PATH += $(CUR_PATH)/musl
else ifeq ($(LIBCEDARCCFG_TOOLCHAIN_LIBC), glibc)
	LOCAL_PREBUILD_LIBS_PATH += $(CUR_PATH)/glibc
endif

#set dst file name: shared library, static library, execute bin.
LOCAL_TARGET_DYNAMIC :=
ifeq ($(LIBCEDARCCFG_COMPILE_DYNAMIC_LIB), Y)
	LOCAL_TARGET_DYNAMIC += \
        libVE
  ifeq ($(LIBCEDARCCFG_VENC),Y)

	LOCAL_TARGET_DYNAMIC += libvenc_common
        ifeq ($(USE_VENC_H264), true)
	     LOCAL_TARGET_DYNAMIC += libvenc_h264
        endif
        ifeq ($(USE_VENC_H265), true)
	     LOCAL_TARGET_DYNAMIC += libvenc_h265
        endif
        ifeq ($(USE_VENC_JPEG), true)
	     LOCAL_TARGET_DYNAMIC += libvenc_jpeg
        endif

  endif
  ifeq ($(LIBCEDARCCFG_VDEC),Y)
	LOCAL_TARGET_DYNAMIC += libvideoengine
        ifeq ($(USE_VDEC_H264), true)
	     LOCAL_TARGET_DYNAMIC += libawh264
        endif
        ifeq ($(USE_VDEC_H265), true)
	     LOCAL_TARGET_DYNAMIC += libawh265
        endif
        ifeq ($(USE_VDEC_JPEG), true)
	     LOCAL_TARGET_DYNAMIC += libawmjpegplus
        endif
  endif
endif

LOCAL_TARGET_STATIC :=
ifeq ($(LIBCEDARCCFG_COMPILE_STATIC_LIB), Y)
	LOCAL_TARGET_STATIC += \
        libVE

  ifeq ($(LIBCEDARCCFG_VENC),Y)
	LOCAL_TARGET_STATIC += libvenc_common
        ifeq ($(USE_VENC_H264), true)
	     LOCAL_TARGET_STATIC += libvenc_h264
        endif
        ifeq ($(USE_VENC_H265), true)
	     LOCAL_TARGET_STATIC += libvenc_h265
        endif
        ifeq ($(USE_VENC_JPEG), true)
	     LOCAL_TARGET_STATIC += libvenc_jpeg
        endif
  endif

  ifeq ($(LIBCEDARCCFG_VDEC),Y)
	LOCAL_TARGET_STATIC += libvideoengine
        ifeq ($(USE_VDEC_H264), true)
	     LOCAL_TARGET_STATIC += libawh264
        endif
        ifeq ($(USE_VDEC_H265), true)
	     LOCAL_TARGET_STATIC += libawh265
        endif
        ifeq ($(USE_VDEC_JPEG), true)
	     LOCAL_TARGET_STATIC += libawmjpegplus
        endif
  endif
endif

LOCAL_TARGET_BIN :=

#generate include directory flags for gcc.
inc_paths := $(foreach inc,$(filter-out -I%,$(INCLUDE_DIRS)),$(addprefix -I, $(inc))) $(filter -I%, $(INCLUDE_DIRS))
#Extra flags to give to the C compiler
LOCAL_CFLAGS := $(CFLAGS) $(CEDARC_CFLAGS) $(inc_paths) -fPIC -Wall
#Extra flags to give to the C++ compiler
LOCAL_CXXFLAGS := $(CXXFLAGS) $(CEDARC_CFLAGS) $(inc_paths) -fPIC -Wall
#Extra flags to give to the C preprocessor and programs that use it (the C and Fortran compilers).
LOCAL_CPPFLAGS := $(CPPFLAGS)
#target device arch: x86, arm
LOCAL_TARGET_ARCH := $(ARCH)
#Extra flags to give to compilers when they are supposed to invoke the linker,‘ld’.
LOCAL_LDFLAGS := $(LDFLAGS)

LOCAL_DYNAMIC_LDFLAGS := $(LOCAL_LDFLAGS) -shared \
    -L $(USRLIBDIR) \
    -Wl,-Bstatic \
    -Wl,--start-group $(foreach n, $(LOCAL_STATIC_LIBS), -l$(patsubst lib%,%,$(patsubst %.a,%,$(notdir $(n))))) -Wl,--end-group \
    -Wl,-Bdynamic \
    $(foreach y, $(LOCAL_SHARED_LIBS), -l$(patsubst lib%,%,$(patsubst %.so,%,$(notdir $(y)))))

#generate object files
OBJS := $(SRCCS:%=%.o) #OBJS=$(patsubst %,%.o,$(SRCCS))

#add dynamic lib name suffix and static lib name suffix.
target_dynamic := $(patsubst %, $(CUR_PATH)/out/%.so, $(patsubst %.so, %, $(LOCAL_TARGET_DYNAMIC)))
target_static := $(patsubst %, $(CUR_PATH)/out/%.a, $(patsubst %.a, %, $(LOCAL_TARGET_STATIC)))

#generate exe file.
.PHONY: all
all: $(target_dynamic) $(target_static)
	@echo ===================================
	@echo build libcedarc-library done
	@echo ===================================

$(target_dynamic) $(target_static): $(CUR_PATH)/out/%: $(LOCAL_PREBUILD_LIBS_PATH)/%
	-mkdir -p $(CUR_PATH)/out
	-cp -f $< $@
	@echo -----------------------
	@echo "finish target: $@"
	@echo -----------------------

#patten rules to generate local object files
%.cpp.o: %.cpp
	$(CXX) $(LOCAL_CXXFLAGS) $(LOCAL_CPPFLAGS) -c -o $@ $<
%.cc.o: %.cc
	$(CXX) $(LOCAL_CXXFLAGS) $(LOCAL_CPPFLAGS) -c -o $@ $<

%.c.o: %.c
	$(CC) $(LOCAL_CFLAGS) $(LOCAL_CPPFLAGS) -c -o $@ $<

# clean all
.PHONY: clean
clean:
	-rm -f $(OBJS) $(target_dynamic) $(target_static)
	-rm -rf $(CUR_PATH)/out
