LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libbt-vendor
LOCAL_VENDOR_MODULE := true
LOCAL_SRC_FILES := bt_smd.c
LOCAL_C_INCLUDES := hardware/interfaces/bluetooth/1.0/default
LOCAL_CFLAGS := -Wall -Wextra -Werror
include $(BUILD_SHARED_LIBRARY)
