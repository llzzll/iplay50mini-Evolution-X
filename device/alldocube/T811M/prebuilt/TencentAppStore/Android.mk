# Keep the Tencent-signed APK byte-for-byte intact. Its JNI libraries are
# compressed, so bundled installs also need the ABI-specific files on disk.
LOCAL_PATH := $(call my-dir)
ifneq ($(wildcard $(LOCAL_PATH)/TencentAppStore.apk),)
include $(CLEAR_VARS)
LOCAL_MODULE := TencentAppStore
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_SUFFIX := $(COMMON_ANDROID_PACKAGE_SUFFIX)
LOCAL_PRODUCT_MODULE := true
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := TencentAppStore.apk
LOCAL_CERTIFICATE := PRESIGNED
LOCAL_REPLACE_PREBUILT_APK_INSTALLED := $(LOCAL_PATH)/$(LOCAL_SRC_FILES)
LOCAL_DEX_PREOPT := false
LOCAL_MULTILIB := 64
LOCAL_PREBUILT_JNI_LIBS_arm64 := $(patsubst $(LOCAL_PATH)/%,%,$(wildcard $(LOCAL_PATH)/jni/arm64/*.so))
ifeq ($(strip $(LOCAL_PREBUILT_JNI_LIBS_arm64)),)
$(error TencentAppStore missing arm64 JNI files)
endif
include $(BUILD_PREBUILT)
endif
