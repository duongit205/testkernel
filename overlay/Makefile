// overlay/Makefile — theos
ARCHS = arm64 arm64e
# roothide: PHẢI build bằng roothide theos, hoặc chuyển .deb qua RootHide Patcher.
#   export THEOS=~/theos-rh && make package FINALPACKAGE=1 THEOS_PACKAGE_SCHEME=rootless
TARGET = iphone:clang:16.5:15.0
INSTALL_TARGET_PROCESSES = SpringBoard

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = FFKernelOverlay
FFKernelOverlay_FILES = Tweak.xm
FFKernelOverlay_CFLAGS = -fobjc-arc -I../shared
FFKernelOverlay_FRAMEWORKS = UIKit QuartzCore

include $(THEOS_MAKE_PATH)/tweak.mk
