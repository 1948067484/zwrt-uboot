# SPDX-License-Identifier: GPL-2.0-only
#
# Standalone ZWRT Userspace Package for Disassembly-Free U-Boot Web Recovery (`zwrt-boot`)
# Separated from `package/boot/uboot-zte` (`u-boot.mk`) so OpenWrt `BuildPackage` never
# triggers an empty-VARIANT `_defconfig` build in U-Boot.

include $(TOPDIR)/rules.mk

PKG_NAME:=zwrt-bootctl
PKG_VERSION:=1.1
PKG_RELEASE:=1

include $(INCLUDE_DIR)/package.mk

define Package/zwrt-bootctl
  SECTION:=utils
  CATEGORY:=Utilities
  DEPENDS:=@TARGET_zte
  TITLE:=ZWRT ZTE Disassembly-Free U-Boot Web Recovery Trigger (zwrt-boot)
  DEFAULT:=y if TARGET_zte
endef

define Package/zwrt-bootctl/description
  Arms CRC32-signed `ZWBM` `force_httpd=1` in dedicated `bootmeta` (ZX279132) or tail
  1 MiB of `kernel` (ZX279133, with live-kernel FIT/ZXBOOT `-ENOSPC` overlap refusal)
  so `zwrt-boot recovery && reboot` enters U-Boot Web Recovery without pins or UART.
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -Wall -Wextra -Werror $(TARGET_LDFLAGS) \
		-o "$(PKG_BUILD_DIR)/zwrt-bootctl" "$(PKG_BUILD_DIR)/zwrt_bootctl.c"
endef

define Package/zwrt-bootctl/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/zwrt-bootctl" $(1)/usr/sbin/zwrt-bootctl
	$(INSTALL_BIN) ./files/zwrt-boot $(1)/usr/sbin/zwrt-boot
endef

$(eval $(call BuildPackage,zwrt-bootctl))
