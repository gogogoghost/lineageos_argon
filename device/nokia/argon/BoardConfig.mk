# Nokia 8110 4G (Argon) - MSM8905 / Snapdragon 205 (armv7-a-neon, 512MB RAM)
TARGET_ARCH := arm
TARGET_ARCH_VARIANT := armv7-a-neon
TARGET_CPU_VARIANT := cortex-a7
TARGET_CPU_ABI := armeabi-v7a
TARGET_CPU_ABI2 := armeabi

TARGET_BOARD_PLATFORM := msm8909
TARGET_BOOTLOADER_BOARD_NAME := Argon
TARGET_NO_BOOTLOADER := true
TARGET_NO_RADIOIMAGE := true

# The project build script supplies the 4.9 kernel with Argon's appended DTB.
ifneq ($(strip $(ARGON_LOS15_KERNEL_IMAGE)),)
TARGET_PREBUILT_KERNEL := $(ARGON_LOS15_KERNEL_IMAGE)
ARGON_RAMDISK_OFFSET := 0x02000000
else
TARGET_PREBUILT_KERNEL := device/nokia/argon/prebuilt/kernel-3.10-dtb
ARGON_RAMDISK_OFFSET := 0x01000000
endif
BOARD_KERNEL_IMAGE_NAME := zImage
TARGET_SCREEN_WIDTH := 240
TARGET_SCREEN_HEIGHT := 320
TARGET_RECOVERY_DENSITY := mdpi
TARGET_RECOVERY_FSTAB := device/nokia/argon/rootdir/recovery.fstab
BOARD_RECOVERY_NEEDS_FBIOPAN_DISPLAY := true
TARGET_RECOVERY_BACKLIGHT_PATH := /sys/class/leds/lcd-backlight
BOARD_KERNEL_BASE := 0x80000000
BOARD_KERNEL_PAGESIZE := 2048
BOARD_KERNEL_CMDLINE := console=ttyHSL0,115200,n8 androidboot.console=ttyHSL0 androidboot.hardware=qcom msm_rtb.filter=0x237 ehci-hcd.park=3 androidboot.bootdevice=7824900.sdhci lpm_levels.sleep_disabled=1 earlyprintk androidboot.selinux=permissive firmware_class.path=/vendor/firmware panic=5
BOARD_MKBOOTIMG_ARGS := --ramdisk_offset $(ARGON_RAMDISK_OFFSET) --tags_offset 0x00000100

# Exact partition sizes from Nokia 8110 4G GPT (512-byte sectors).
BOARD_BOOTIMAGE_PARTITION_SIZE := 26165248
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 26214400
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 838860800
BOARD_CACHEIMAGE_PARTITION_SIZE := 209715200
BOARD_USERDATAIMAGE_PARTITION_SIZE := 2634006016
BOARD_FLASH_BLOCK_SIZE := 131072
BOARD_CACHEIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_USERIMAGES_USE_EXT4 := true
TARGET_USES_MKE2FS := true

# Non-Treble single /system + /system/vendor layout.
PRODUCT_FULL_TREBLE_OVERRIDE := false
TARGET_COPY_OUT_VENDOR := system/vendor
BOARD_ROOT_EXTRA_FOLDERS += firmware persist
DEVICE_MANIFEST_FILE := device/nokia/argon/manifest.xml
BOARD_SEPOLICY_DIRS += device/nokia/argon/sepolicy

# Stage 1 graphics: HWC1 fbdev fallback + FBIOPAN_DISPLAY for gc9305 SPI panel.
TARGET_USES_HWC2 := false
TARGET_USE_PAN_DISPLAY := true

# SELinux (booted permissive via cmdline, policy version 30 matches 3.10.49).
POLICYVERS := 30

ifneq ($(strip $(ARGON_LOS15_KERNEL_MODULE_DIR)),)
BOARD_WLAN_DEVICE := qcwcn
BOARD_WPA_SUPPLICANT_DRIVER := NL80211
BOARD_WPA_SUPPLICANT_PRIVATE_LIB := lib_driver_cmd_$(BOARD_WLAN_DEVICE)
BOARD_HOSTAPD_DRIVER := NL80211
BOARD_HOSTAPD_PRIVATE_LIB := lib_driver_cmd_$(BOARD_WLAN_DEVICE)
WPA_SUPPLICANT_VERSION := VER_0_8_X
$(call project-set-path,wlan,hardware/qcom/wlan)
endif

# QCOM MSM8909 ALSA Audio HAL (audio-caf/msm8916)
BOARD_USES_ALSA_AUDIO := true
AUDIO_FEATURE_ENABLED_MULTI_VOICE_SESSIONS := true
$(call project-set-path,qcom-audio,hardware/qcom/audio-caf/msm8916)

# CAF RIL (3-arg RIL_onUnsolicitedResponse ABI matches stock libril-qc-qmi-1.so with dual rild instances)
TARGET_RIL_VARIANT := caf
