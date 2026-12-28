LOCAL_PATH := $(call my-dir)

ifeq ($(TARGET_DEVICE),argon)
# Keep factory radio calibration on the device's read-only persist partition.
argon_wlan_nv := $(TARGET_OUT_VENDOR)/firmware/wlan/prima/WCNSS_qcom_wlan_nv.bin
$(argon_wlan_nv): $(LOCAL_PATH)/Android.mk
	@mkdir -p $(dir $@)
	ln -sfn /persist/WCNSS_qcom_wlan_nv.bin $@

ALL_DEFAULT_INSTALLED_MODULES += $(argon_wlan_nv)

ifneq ($(TARGET_PREBUILT_KERNEL),)
.PHONY: INSTALLED_KERNEL_HEADERS
INSTALLED_KERNEL_HEADERS:
	@mkdir -p $(TARGET_OUT_INTERMEDIATES)/KERNEL_OBJ/usr
	$(MAKE) -C ../kernel-4.9 O=$(abspath $(TOPDIR)../out/argon-4.9) ARCH=$(TARGET_ARCH) headers_install INSTALL_HDR_PATH=$(abspath $(TARGET_OUT_INTERMEDIATES)/KERNEL_OBJ/usr)
endif

include $(call all-makefiles-under,$(LOCAL_PATH))
endif
