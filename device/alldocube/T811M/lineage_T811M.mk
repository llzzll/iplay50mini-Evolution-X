#
# Copyright (C) 2025 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

# Inherit from those products. Most specific first.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base_telephony.mk)

# Evolution X tablet. The minimal Google services are staged separately.
WITH_GMS := false
$(call inherit-product, vendor/lineage/config/common_full_tablet.mk)

# Inherit from T811M device
$(call inherit-product, device/alldocube/T811M/device.mk)

PRODUCT_DEVICE := T811M
PRODUCT_NAME := lineage_T811M
PRODUCT_BRAND := Alldocube
PRODUCT_MODEL := iPlay 50 mini Pro
PRODUCT_MANUFACTURER := alldocube

PRODUCT_GMS_CLIENTID_BASE := android-skythtek

