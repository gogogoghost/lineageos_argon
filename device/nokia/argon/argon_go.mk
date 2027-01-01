# Stage 1 Android 8.1 Go build for Nokia 8110 4G (argon)
# Place Dalvik/ART 512MB overrides before go_defaults_512.mk so first-wins keeps them.
PRODUCT_PROPERTY_OVERRIDES += \
    dalvik.vm.heapgrowthlimit=64m \
    dalvik.vm.heapsize=128m \
    dalvik.vm.dex2oat-Xmx=128m \
    dalvik.vm.dex2oat-threads=2

$(call inherit-product, build/target/product/core_tiny.mk)
$(call inherit-product, build/target/product/go_defaults_512.mk)
$(call inherit-product, vendor/lineage/config/lineage_sdk_common.mk)

PRODUCT_NAME := argon_go
PRODUCT_DEVICE := argon
PRODUCT_BRAND := Nokia
PRODUCT_MANUFACTURER := HMD Global
PRODUCT_MODEL := Nokia 8110 4G

DEVICE_PACKAGE_OVERLAYS += device/nokia/argon/overlay

PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := ldpi

PRODUCT_SYSTEM_SERVER_JARS += \
    org.lineageos.platform \
    org.lineageos.hardware

# Reference shared feature-phone apps from android_dumb_apps without copying sources.
# When enabled, OrangeOS replaces SystemUI, TrebuchetGo, Settings, PackageInstaller, and Camera2.
ifneq ($(strip $(ANDROID_DUMB_APPS_APK_DIR)),)
include $(ANDROID_DUMB_APPS_DIR)/lineageos/dumb_apps.mk
else
PRODUCT_PACKAGES += SystemUI TrebuchetGo Settings PackageInstaller Camera2
endif

# Headless platform services/providers, telephony stack, and CJK font support.
PRODUCT_PACKAGES += \
    Provision \
    KeyChain \
    MediaProvider \
    DownloadProvider \
    Telecom \
    TeleService \
    TelephonyProvider \
    MmsService \
    CarrierConfig \
    QcrilIms \
    rild \
    libril \
    libxml2 \
    NotoSansCJK-Regular.ttc \
    NotoColorEmoji.ttf \
    webview \
    libwebviewchromium_loader \
    libwebviewchromium_plat_support \
    bootanimation \
    LineageSettingsProvider \
    libcompiler_rt \
    android.hardware.audio@2.0-impl \
    android.hardware.audio@2.0-service \
    android.hardware.audio.effect@2.0-impl \
    audio.primary.msm8909 \
    audio.a2dp.default \
    tinymix \
    tinyplay \
    tinycap \
    android.hardware.camera.provider@2.4-impl \
    android.hardware.camera.provider@2.4-service \
    android.hardware.vibrator@1.0-impl \
    android.hardware.vibrator@1.0-service \
    vibrator.default \
    android.hardware.graphics.allocator@2.0-impl \
    android.hardware.graphics.allocator@2.0-service \
    android.hardware.graphics.mapper@2.0-impl \
    android.hardware.configstore@1.0-service \
    android.hardware.keymaster@3.0-impl \
    android.hardware.keymaster@3.0-service \
    android.hardware.health@1.0-impl \
    android.hardware.health@1.0-service \
    android.hardware.light@2.0-impl \
    android.hardware.light@2.0-service \
    lights.argon \
    android.hardware.memtrack@1.0-impl \
    android.hardware.memtrack@1.0-service \
    memtrack.msm8909

# Camera HAL and sensor tuning from the Argon factory image.
ARGON_CAMERA_LIBRARIES := $(wildcard device/nokia/argon/prebuilt/camera/lib/*.so)
PRODUCT_COPY_FILES += $(foreach lib,$(ARGON_CAMERA_LIBRARIES), \
    $(lib):$(TARGET_COPY_OUT_VENDOR)/lib/$(notdir $(lib)))
PRODUCT_COPY_FILES += \
    device/nokia/argon/prebuilt/camera/bin/mm-qcamera-daemon:$(TARGET_COPY_OUT_VENDOR)/bin/mm-qcamera-daemon \
    device/nokia/argon/prebuilt/camera/lib/hw/camera.msm8909.so:$(TARGET_COPY_OUT_VENDOR)/lib/hw/camera.msm8909.so \
    frameworks/native/data/etc/android.hardware.camera.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.xml

# Modem remote storage daemon, QMI/RIL stack, and telephony configs from the Argon factory image.
ARGON_MODEM_LIBRARIES := libqmi_csi.so libqmi_common_so.so libqmi_encdec.so libsmemlog.so
PRODUCT_COPY_FILES += $(foreach lib,$(ARGON_MODEM_LIBRARIES), \
    device/nokia/argon/prebuilt/modem/$(lib):$(TARGET_COPY_OUT_VENDOR)/lib/$(lib))
PRODUCT_COPY_FILES += \
    device/nokia/argon/prebuilt/modem/rmt_storage:$(TARGET_COPY_OUT_VENDOR)/bin/rmt_storage

ARGON_RIL_LIBRARIES := $(wildcard device/nokia/argon/prebuilt/ril/lib/*.so)
PRODUCT_COPY_FILES += $(foreach lib,$(ARGON_RIL_LIBRARIES), \
    $(lib):$(TARGET_COPY_OUT_VENDOR)/lib/$(notdir $(lib)))
ARGON_IMS_LIBRARIES := $(wildcard device/nokia/argon/prebuilt/ims/lib/*.so)
PRODUCT_COPY_FILES += $(foreach lib,$(ARGON_IMS_LIBRARIES), \
    $(lib):$(TARGET_COPY_OUT_VENDOR)/lib/$(notdir $(lib)))
PRODUCT_COPY_FILES += \
    device/nokia/argon/prebuilt/ims/bin/imsqmidaemon:$(TARGET_COPY_OUT_VENDOR)/bin/imsqmidaemon \
    device/nokia/argon/prebuilt/ims/bin/imsdatadaemon:$(TARGET_COPY_OUT_VENDOR)/bin/imsdatadaemon \
    device/nokia/argon/prebuilt/ims/bin/ims_rtp_daemon:$(TARGET_COPY_OUT_VENDOR)/bin/ims_rtp_daemon \
    device/nokia/argon/prebuilt/ril/bin/irsc_util:$(TARGET_COPY_OUT_VENDOR)/bin/irsc_util \
    device/nokia/argon/prebuilt/ril/bin/qmuxd:$(TARGET_COPY_OUT_VENDOR)/bin/qmuxd \
    device/nokia/argon/prebuilt/ril/bin/netmgrd:$(TARGET_COPY_OUT_VENDOR)/bin/netmgrd \
    device/nokia/argon/prebuilt/ril/bin/qti:$(TARGET_COPY_OUT_VENDOR)/bin/qti \
    device/nokia/argon/prebuilt/ril/etc/sec_config:system/etc/sec_config \
    device/nokia/argon/prebuilt/ril/etc/qcril.db:$(TARGET_COPY_OUT_VENDOR)/qcril.db \
    device/nokia/argon/prebuilt/ril/etc/data/dsi_config.xml:system/etc/data/dsi_config.xml \
    device/nokia/argon/prebuilt/ril/etc/data/netmgr_config.xml:system/etc/data/netmgr_config.xml \
    device/nokia/argon/prebuilt/ril/etc/data/qmi_config.xml:system/etc/data/qmi_config.xml \
    device/nokia/argon/etc/apns-conf.xml:system/etc/apns-conf.xml \
    frameworks/native/data/etc/android.hardware.telephony.gsm.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.telephony.gsm.xml \
    frameworks/native/data/etc/android.hardware.telephony.cdma.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.telephony.cdma.xml

# Qualcomm hardware video decoding and the factory OpenMAX plugin.
ARGON_VIDEO_CODEC_LIBRARIES := libstagefrighthw.so libOmxCore.so libOmxVdec.so libc2dcolorconvert.so
PRODUCT_COPY_FILES += $(foreach lib,$(ARGON_VIDEO_CODEC_LIBRARIES), \
    device/nokia/argon/prebuilt/media/$(lib):$(TARGET_COPY_OUT_VENDOR)/lib/$(lib))

# AOSP software codecs for compatibility and audio.
PRODUCT_PACKAGES += \
    libstagefright_soft_aacdec \
    libstagefright_soft_aacenc \
    libstagefright_soft_amrdec \
    libstagefright_soft_amrnbenc \
    libstagefright_soft_amrwbenc \
    libstagefright_soft_avcdec \
    libstagefright_soft_avcenc \
    libstagefright_soft_flacdec \
    libstagefright_soft_flacenc \
    libstagefright_soft_g711dec \
    libstagefright_soft_gsmdec \
    libstagefright_soft_hevcdec \
    libstagefright_soft_mp3dec \
    libstagefright_soft_mpeg4dec \
    libstagefright_soft_mpeg4enc \
    libstagefright_soft_opusdec \
    libstagefright_soft_rawdec \
    libstagefright_soft_vorbisdec \
    libstagefright_soft_vpxdec \
    libstagefright_soft_vpxenc

PRODUCT_COPY_FILES += \
    device/nokia/argon/etc/media_codecs.xml:system/etc/media_codecs.xml \
    device/nokia/argon/etc/audio_policy.conf:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy.conf \
    device/nokia/argon/etc/mixer_paths.xml:$(TARGET_COPY_OUT_VENDOR)/etc/mixer_paths.xml \
    device/nokia/argon/etc/audio_platform_info.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_platform_info.xml \
    frameworks/av/media/libstagefright/data/media_codecs_google_audio.xml:system/etc/media_codecs_google_audio.xml \
    frameworks/av/media/libstagefright/data/media_codecs_google_telephony.xml:system/etc/media_codecs_google_telephony.xml \
    frameworks/av/media/libstagefright/data/media_codecs_google_video_le.xml:system/etc/media_codecs_google_video.xml \
    device/nokia/argon/rootdir/fstab.qcom:root/fstab.qcom \
    device/nokia/argon/rootdir/init.qcom.rc:root/init.qcom.rc \
    device/nokia/argon/rootdir/init.qcom.usb.rc:root/init.qcom.usb.rc \
    device/nokia/argon/rootdir/ueventd.qcom.rc:root/ueventd.qcom.rc \
    device/nokia/argon/bootanimation/bootanimation.zip:system/media/bootanimation.zip \
    device/nokia/argon/etc/public.libraries.txt:system/etc/public.libraries.txt \
    frameworks/native/data/etc/android.hardware.usb.accessory.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.accessory.xml \
    frameworks/base/data/keyboards/Generic.kl:system/usr/keylayout/Generic.kl \
    frameworks/base/data/keyboards/Generic.kcm:system/usr/keychars/Generic.kcm \
    frameworks/base/data/keyboards/Virtual.kcm:system/usr/keychars/Virtual.kcm \
    device/nokia/argon/keylayout/matrix_keypad.kl:system/usr/keylayout/matrix_keypad.kl \
    device/nokia/argon/keylayout/gpio-keys.kl:system/usr/keylayout/gpio-keys.kl \
    device/nokia/argon/keylayout/qpnp_pon.kl:system/usr/keylayout/qpnp_pon.kl \
    vendor/lineage/prebuilt/common/bin/backuptool.sh:install/bin/backuptool.sh \
    vendor/lineage/prebuilt/common/bin/backuptool.functions:install/bin/backuptool.functions

# Adreno EGL and the matching gralloc ABI from the Argon factory image.
ARGON_GRAPHICS := \
    lib/egl/eglsubAndroid.so \
    lib/egl/libEGL_adreno.so \
    lib/egl/libGLESv1_CM_adreno.so \
    lib/egl/libGLESv2_adreno.so \
    lib/hw/gralloc.msm8909.so \
    lib/libC2D2.so \
    lib/libadreno_utils.so \
    lib/libc2d30-a3xx.so \
    lib/libgsl.so \
    lib/libmemalloc.so \
    lib/libqdMetaData.so \
    lib/libqdutils.so \
    lib/libqservice.so \
    lib/libsc-a3xx.so

PRODUCT_COPY_FILES += $(foreach file,$(ARGON_GRAPHICS), \
    device/nokia/argon/prebuilt/graphics/$(file):$(TARGET_COPY_OUT_VENDOR)/$(file))

# Microcode and Venus PIL segments from the Argon stock image.
ARGON_FIRMWARE := \
    a300_pfp.fw \
    a300_pm4.fw \
    venus.mdt \
    venus.b00 \
    venus.b01 \
    venus.b02 \
    venus.b03 \
    venus.b04

PRODUCT_COPY_FILES += $(foreach fw,$(ARGON_FIRMWARE), \
    device/nokia/argon/prebuilt/firmware/$(fw):$(TARGET_COPY_OUT_VENDOR)/firmware/$(fw))

ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_DEFAULT_PROPERTY_OVERRIDES += \
    ro.adb.secure=0 \
    ro.secure=0 \
    ro.debuggable=1 \
    service.adb.root=1 \
    lineage.service.adb.root=1 \
    persist.sys.usb.config=adb
else
PRODUCT_DEFAULT_PROPERTY_OVERRIDES += \
    ro.adb.secure=1 \
    ro.secure=1 \
    ro.debuggable=0 \
    persist.sys.root_access=0 \
    persist.sys.usb.config=none
endif

PRODUCT_DEFAULT_PROPERTY_OVERRIDES += \
    rild.libpath=/vendor/lib/libril-qc-qmi-1.so \
    persist.radio.multisim.config=dsds \
    ro.telephony.default_network=20,20 \
    telephony.lteOnCdmaDevice=1 \
    ro.use_data_netmgrd=true \
    persist.data.mode=concurrent \
    persist.data.netmgrd.qos.enable=true \
    persist.radio.apm_sim_not_pwdn=1 \
    persist.radio.custom_ecc=1 \
    persist.radio.sib16_support=1 \
    persist.radio.add_power_save=1 \
    persist.ims.disabled=0 \
    persist.dbg.ims_volte_enable=1 \
    persist.dbg.volte_avail_ovr=1 \
    persist.radio.VOLTE_ENABLE=1 \
    persist.radio.VT_ENABLE=0 \
    persist.audio.fluence.voicecall=true \
    persist.audio.fluence.voicerec=false \
    ro.com.android.dataroaming=false \
    ro.telephony.call_ring.multiple=false \
    keyguard.no_require_sim=true

PRODUCT_PROPERTY_OVERRIDES += \
    ro.sf.lcd_density=120 \
    ro.hardware.egl=adreno \
    ro.orangeos.name=OrangeOS \
    ro.orangeos.version=0.1 \
    ro.keypad.form_factor=slider \
    ro.argon.gpu.direct_rendering=true \
    debug.hwui.use_buffer_age=false \
    debug.hwui.use_partial_updates=false \
    ro.hardware.gralloc=msm8909 \
    ro.hardware.memtrack=msm8909 \
    ro.hardware.camera=msm8909 \
    ro.hardware.lights=argon \
    ro.config.low_ram=true \
    ro.opengles.version=131072 \
    ro.zygote=zygote32 \
    ro.crypto.state=unsupported \
    config.disable_atlas=true \
    persist.enable_task_snapshots=false \
    ro.vendor.qti.sys.fw.bg_apps_limit=16 \
    ro.config.max_starting_bg=2 \
    dalvik.vm.heapstartsize=5m \
    dalvik.vm.heaptargetutilization=0.75 \
    dalvik.vm.heapminfree=512k \
    dalvik.vm.heapmaxfree=2m \
    rild.libpath=/vendor/lib/libril-qc-qmi-1.so \
    persist.radio.multisim.config=dsds \
    ro.telephony.default_network=20,20 \
    telephony.lteOnCdmaDevice=1 \
    ro.use_data_netmgrd=true \
    persist.data.mode=concurrent \
    persist.data.netmgrd.qos.enable=true \
    persist.radio.apm_sim_not_pwdn=1 \
    persist.radio.custom_ecc=1 \
    persist.radio.sib16_support=1 \
    persist.radio.add_power_save=1 \
    persist.ims.disabled=0 \
    persist.dbg.ims_volte_enable=1 \
    persist.dbg.volte_avail_ovr=1 \
    persist.radio.VOLTE_ENABLE=1 \
    persist.radio.VT_ENABLE=0 \
    persist.audio.fluence.voicecall=true \
    persist.audio.fluence.voicerec=false \
    ro.com.android.dataroaming=false \
    ro.telephony.call_ring.multiple=false \
    keyguard.no_require_sim=true

ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_PROPERTY_OVERRIDES += \
    persist.sys.usb.config=adb \
    ro.sys.usb.default.config=adb \
    ro.adb.secure=0 \
    ro.secure=0 \
    ro.debuggable=1 \
    service.adb.root=1
else
PRODUCT_PROPERTY_OVERRIDES += \
    ro.sys.usb.default.config=none
endif

ifneq ($(strip $(ARGON_LOS15_KERNEL_MODULE_DIR)),)
PRODUCT_PACKAGES += \
    wpa_supplicant \
    wpa_cli \
    libbt-vendor \
    android.hardware.bluetooth@1.0-impl \
    android.hardware.bluetooth@1.0-service
PRODUCT_PROPERTY_OVERRIDES += wifi.interface=wlan0
PRODUCT_COPY_FILES += \
    device/nokia/argon/rootdir/init.argon.wifi.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.argon.wifi.rc \
    device/nokia/argon/etc/wpa_supplicant.conf:system/etc/wifi/wpa_supplicant.conf \
    device/nokia/argon/etc/WCNSS_qcom_cfg.ini:$(TARGET_COPY_OUT_VENDOR)/firmware/wlan/prima/WCNSS_qcom_cfg.ini \
    frameworks/native/data/etc/android.hardware.wifi.xml:system/etc/permissions/android.hardware.wifi.xml \
    frameworks/native/data/etc/android.hardware.bluetooth.xml:system/etc/permissions/android.hardware.bluetooth.xml \
    frameworks/native/data/etc/android.hardware.bluetooth_le.xml:system/etc/permissions/android.hardware.bluetooth_le.xml
PRODUCT_COPY_FILES += $(ARGON_LOS15_KERNEL_MODULE_DIR)/wlan.ko:$(TARGET_COPY_OUT_VENDOR)/lib/modules/wlan.ko
endif
