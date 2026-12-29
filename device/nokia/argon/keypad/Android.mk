ifeq ($(TARGET_DEVICE),argon)
ifneq ($(strip $(ANDROID_DUMB_APPS_DIR)),)
ifneq ($(strip $(ANDROID_DUMB_APPS_APK_DIR)),)
include $(ANDROID_DUMB_APPS_DIR)/lineageos/Android.mk
endif
endif
endif
