T_SRC_DIRS	:= $(target_dir)
T_LIB		:= libMemAdapter
ifeq ($(CONFIG_COMPILE_STATIC_LIB), y)
else
T_LIB_FLAGS	:= $(TARGET_OUT_DIR)/libcdc_base.so
T_LIB_FLAGS	+= $(TARGET_OUT_DIR)/libVE.so
endif
T_BIN		:=
T_BIN_FLAGS	:=

obj-y += memoryAdapter.o
obj-y += ionMemory/ionAlloc.o

c_flags += $(CEDARC_INCLUDE)
c_flags += -I ./base/include
c_flags += -I ./ve/include
#c_flags += -Wall -Wextra -Werror -Wfatal-errors
