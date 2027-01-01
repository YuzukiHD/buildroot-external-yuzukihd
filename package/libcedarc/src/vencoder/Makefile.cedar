T_SRC_DIRS	:= $(target_dir)
T_LIB		:= libvencoder
ifeq ($(CONFIG_COMPILE_STATIC_LIB), y)
else
T_LIB_FLAGS	:= $(TARGET_OUT_DIR)/libcdc_base.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libVE.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libMemAdapter.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libvenc_base.so
T_BIN_FLAGS	+= $(TARGET_OUT_DIR)/libvenc_common.so
endif
T_BIN		:=
T_BIN_FLAGS	:=

obj-y += vencoder.o

c_flags += $(CEDARC_INCLUDE)
c_flags += -I ./base/include
c_flags += -I ./ve/include
c_flags += -I ./vencoder/base/include
c_flags += -I ./vencoder/libcodec/include
#c_flags += -Wall -Wextra -Werror -Wfatal-errors
