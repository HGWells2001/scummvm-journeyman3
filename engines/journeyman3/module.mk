MODULE := engines/journeyman3

MODULE_OBJS := archive.o dialogue_test.o media.o panorama.o runtime.o script.o script_test.o metaengine.o

ifeq ($(ENABLE_JOURNEYMAN3), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

include $(srcdir)/rules.mk

DETECT_OBJS += $(MODULE)/detection.o
