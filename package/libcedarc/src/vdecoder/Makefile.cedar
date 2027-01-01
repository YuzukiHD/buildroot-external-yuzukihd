T_SRC_DIRS	:= $(target_dir)
T_LIB		:= libvdecoder
ifeq ($(CONFIG_COMPILE_STATIC_LIB), y)
else
T_LIB_FLAGS	:= $(TARGET_OUT_DIR)/libcdc_base.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libVE.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libMemAdapter.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libvideoengine.so
endif
T_BIN		:=
T_BIN_FLAGS	:=

obj-y += pixel_format.o
obj-y += vdecoder.o

c_flags += $(CEDARC_INCLUDE)
c_flags += -I ./base/include
c_flags += -I ./ve/include
c_flags += -I ./vdecoder/include
c_flags += -I ./vdecoder/aftertreatment
c_flags += -I ./vdecoder/videoengine
#c_flags += -Wall -Wextra -Werror -Wfatal-errors
