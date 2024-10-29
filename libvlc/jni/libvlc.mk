LOCAL_PATH := $(call my-dir)

# VLC's buildsystem resulting binaries
# libvlc build with all its modules
include $(CLEAR_VARS)
LOCAL_MODULE    := libvlc
LOCAL_SRC_FILES := $(VLC_BUILD_DIR)/ndk/libvlc-modules.c \
				   $(VLC_BUILD_DIR)/ndk/libvlc-symbols.c
LOCAL_HAS_CPP := true
LOCAL_LDFLAGS := -L$(VLC_CONTRIB)/lib
LOCAL_LDLIBS := \
    $(VLC_MODULES) \
    $(VLC_BUILD_DIR)/lib/.libs/libvlc.a \
    $(VLC_BUILD_DIR)/src/.libs/libvlccore.a \
    $(VLC_BUILD_DIR)/compat/.libs/libcompat.a \
    $(VLC_CONTRIB_LDLIBS) \
    -ldl -lm -llog -lEGL -lGLESv2 \
    -Wl,-Bsymbolic
LOCAL_LDFLAGS += "-Wl,-z,max-page-size=16384"
include $(BUILD_SHARED_LIBRARY)
