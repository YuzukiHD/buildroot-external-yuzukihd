T_SRC_DIRS	:= $(target_dir)
T_LIB		:= libcdc_base
T_LIB_FLAGS	:= -pthread
T_BIN		:=
T_BIN_FLAGS	:=

# obj-y += CdcSysinfo.o
obj-y += UserKernelAdapter.o
obj-y += FifoMutex.o
obj-y += CdcMessageQueue.o
obj-y += CdcIonUtil.o
obj-y += cdcDictionary.o
obj-y += cdcIniparserapi.o
obj-y += cdcIniparser.o
obj-y += cdc_log.o
obj-y += CdcUtil.o

c_flags += $(CEDARC_INCLUDE)
c_flags += -I ./base/include
#c_flags += -Wall -Wextra -Werror -Wfatal-errors
