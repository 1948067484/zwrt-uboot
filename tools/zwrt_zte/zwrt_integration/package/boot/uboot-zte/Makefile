# SPDX-License-Identifier: GPL-2.0-only
#
# ZWRT Mainline U-Boot v2026.10 Multi-Board Package for ZTE ZX279133 & ZX279132 (26 Targets)
# Automatically builds BOTH the production U-Boot (`u-boot-zte_<slug>`) AND the paired
# 100% Flash-write-locked Per-Board PROBE-RO image (`u-boot-zte_<slug>_probe`) for every
# selected ZWRT ZTE device, plus generic unknown-PCB probes (`zte_zx279133_probe` / `132_probe`).

include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/kernel.mk

PKG_NAME:=uboot-zte
PKG_VERSION:=2026.10
PKG_RELEASE:=12

UBOOT_USE_INTREE_DTC:=1

include $(INCLUDE_DIR)/u-boot.mk
include $(INCLUDE_DIR)/package.mk

define U-Boot/Default
  BUILD_TARGET:=zte
  BUILD_SUBTARGET:=zx279133
  UBOOT_IMAGE:=u-boot.uimg
endef

define U-Boot/zte_g7615av5
  NAME:=ZTE ZXHN G7615AV5 (ZX279133 FTTR)
  UBOOT_CONFIG:=zte_g7615av5
  UBOOT_SHORT_SLUG:=g7615av5
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7615av5 ZX279133 zwrt
  BUILD_DEVICES:=zte_g7615av5
endef
define U-Boot/zte_g7615av5_probe
  NAME:=ZTE ZXHN G7615AV5 (ZX279133 FTTR) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615av5_probe
  UBOOT_SHORT_SLUG:=g7615av5-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7615av5 PROBE-RO zwrt
  BUILD_DEVICES:=zte_g7615av5
endef
define U-Boot/zte_g7615v2
  NAME:=ZTE ZXHN G7615V2 (ZX279133)
  UBOOT_CONFIG:=zte_g7615v2
  UBOOT_SHORT_SLUG:=g7615v2
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7615v2 ZX279133 zwrt
  BUILD_DEVICES:=zte_g7615v2
endef
define U-Boot/zte_g7615v2_probe
  NAME:=ZTE ZXHN G7615V2 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615v2_probe
  UBOOT_SHORT_SLUG:=g7615v2-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7615v2 PROBE-RO zwrt
  BUILD_DEVICES:=zte_g7615v2
endef
define U-Boot/zte_g7715v5
  NAME:=ZTE ZXHN G7715V5 (ZX279133 FTTR)
  UBOOT_CONFIG:=zte_g7715v5
  UBOOT_SHORT_SLUG:=g7715v5
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7715v5 ZX279133 zwrt
  BUILD_DEVICES:=zte_g7715v5
endef
define U-Boot/zte_g7715v5_probe
  NAME:=ZTE ZXHN G7715V5 (ZX279133 FTTR) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7715v5_probe
  UBOOT_SHORT_SLUG:=g7715v5-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=g7715v5 PROBE-RO zwrt
  BUILD_DEVICES:=zte_g7715v5
endef
define U-Boot/zte_f7005mv3
  NAME:=ZTE ZXHN F7005MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7005mv3
  UBOOT_SHORT_SLUG:=f7005mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7005mv3 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7005mv3
endef
define U-Boot/zte_f7005mv3_probe
  NAME:=ZTE ZXHN F7005MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7005mv3_probe
  UBOOT_SHORT_SLUG:=f7005mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7005mv3 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7005mv3
endef
define U-Boot/zte_f7005tv3
  NAME:=ZTE ZXHN F7005TV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7005tv3
  UBOOT_SHORT_SLUG:=f7005tv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7005tv3 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7005tv3
endef
define U-Boot/zte_f7005tv3_probe
  NAME:=ZTE ZXHN F7005TV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7005tv3_probe
  UBOOT_SHORT_SLUG:=f7005tv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7005tv3 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7005tv3
endef
define U-Boot/zte_f7015mv3
  NAME:=ZTE ZXHN F7015MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7015mv3
  UBOOT_SHORT_SLUG:=f7015mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015mv3 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7015mv3
endef
define U-Boot/zte_f7015mv3_probe
  NAME:=ZTE ZXHN F7015MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015mv3_probe
  UBOOT_SHORT_SLUG:=f7015mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015mv3 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7015mv3
endef
define U-Boot/zte_f7015tv3
  NAME:=ZTE ZXHN F7015TV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7015tv3
  UBOOT_SHORT_SLUG:=f7015tv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015tv3 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7015tv3
endef
define U-Boot/zte_f7015tv3_probe
  NAME:=ZTE ZXHN F7015TV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015tv3_probe
  UBOOT_SHORT_SLUG:=f7015tv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015tv3 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7015tv3
endef
define U-Boot/zte_f7015uv3b
  NAME:=ZTE ZXHN F7015UV3b (ZX279133)
  UBOOT_CONFIG:=zte_f7015uv3b
  UBOOT_SHORT_SLUG:=f7015uv3b
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015uv3b ZX279133 zwrt
  BUILD_DEVICES:=zte_f7015uv3b
endef
define U-Boot/zte_f7015uv3b_probe
  NAME:=ZTE ZXHN F7015UV3b (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015uv3b_probe
  UBOOT_SHORT_SLUG:=f7015uv3b-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7015uv3b PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7015uv3b
endef
define U-Boot/zte_f7615mv3
  NAME:=ZTE ZXHN F7615MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7615mv3
  UBOOT_SHORT_SLUG:=f7615mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615mv3 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7615mv3
endef
define U-Boot/zte_f7615mv3_probe
  NAME:=ZTE ZXHN F7615MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615mv3_probe
  UBOOT_SHORT_SLUG:=f7615mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615mv3 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7615mv3
endef
define U-Boot/zte_f7615mv30
  NAME:=ZTE ZXHN F7615MV30 (ZX279133)
  UBOOT_CONFIG:=zte_f7615mv30
  UBOOT_SHORT_SLUG:=f7615mv30
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615mv30 ZX279133 zwrt
  BUILD_DEVICES:=zte_f7615mv30
endef
define U-Boot/zte_f7615mv30_probe
  NAME:=ZTE ZXHN F7615MV30 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615mv30_probe
  UBOOT_SHORT_SLUG:=f7615mv30-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615mv30 PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7615mv30
endef
define U-Boot/zte_f7615uv3b
  NAME:=ZTE ZXHN F7615UV3b (ZX279133)
  UBOOT_CONFIG:=zte_f7615uv3b
  UBOOT_SHORT_SLUG:=f7615uv3b
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615uv3b ZX279133 zwrt
  BUILD_DEVICES:=zte_f7615uv3b
endef
define U-Boot/zte_f7615uv3b_probe
  NAME:=ZTE ZXHN F7615UV3b (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615uv3b_probe
  UBOOT_SHORT_SLUG:=f7615uv3b-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=f7615uv3b PROBE-RO zwrt
  BUILD_DEVICES:=zte_f7615uv3b
endef
define U-Boot/zte_g7615
  NAME:=ZTE ZXHN G7615 V1 / HX5-FM1Pro (ZX279132)
  UBOOT_CONFIG:=zte_g7615
  UBOOT_SHORT_SLUG:=g7615
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=g7615 ZX279132 zwrt
  BUILD_DEVICES:=zte_g7615
endef
define U-Boot/zte_g7615_probe
  NAME:=ZTE ZXHN G7615 V1 / HX5-FM1Pro (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615_probe
  UBOOT_SHORT_SLUG:=g7615-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=g7615 PROBE-RO zwrt
  BUILD_DEVICES:=zte_g7615
endef
define U-Boot/zte_zx279133_probe
  NAME:=ZTE ZX279133 Generic Unknown-PCB Read-Only Adaptation Probe
  UBOOT_CONFIG:=zte_zx279133_probe
  UBOOT_SHORT_SLUG:=zx279133-probe
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=zx279133 PROBE-RO zwrt
  DEFAULT:=y if UBOOT_ZTE_BUILD_PROBE_IMAGES
endef
define U-Boot/zte_zx279132_probe
  NAME:=ZTE ZX279132 Generic Unknown-PCB Read-Only Adaptation Probe
  UBOOT_CONFIG:=zte_zx279132_probe
  UBOOT_SHORT_SLUG:=zx279132-probe
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=zx279132 PROBE-RO zwrt
  DEFAULT:=y if UBOOT_ZTE_BUILD_PROBE_IMAGES
endef

UBOOT_TARGETS := \
	zte_g7615av5 \
	zte_g7615av5_probe \
	zte_g7615v2 \
	zte_g7615v2_probe \
	zte_g7715v5 \
	zte_g7715v5_probe \
	zte_f7005mv3 \
	zte_f7005mv3_probe \
	zte_f7005tv3 \
	zte_f7005tv3_probe \
	zte_f7015mv3 \
	zte_f7015mv3_probe \
	zte_f7015tv3 \
	zte_f7015tv3_probe \
	zte_f7015uv3b \
	zte_f7015uv3b_probe \
	zte_f7615mv3 \
	zte_f7615mv3_probe \
	zte_f7615mv30 \
	zte_f7615mv30_probe \
	zte_f7615uv3b \
	zte_f7615uv3b_probe \
	zte_g7615 \
	zte_g7615_probe \
	zte_zx279133_probe \
	zte_zx279132_probe

UBOOT_ZTE_DTS_DIR := $(TOPDIR)/target/linux/zte/files/arch/arm64/boot/dts/zte
UBOOT_ZTE_IP := $(if $(call qstrip,$(CONFIG_UBOOT_ZTE_DEFAULT_IP)),$(call qstrip,$(CONFIG_UBOOT_ZTE_DEFAULT_IP)),192.168.1.1)
UBOOT_ZTE_EXT_SRC := $(call qstrip,$(CONFIG_UBOOT_ZTE_LOCAL_SRC_DIR))
UBOOT_ZTE_STOCK_MTD1 := $(call qstrip,$(CONFIG_UBOOT_ZTE_STOCK_MTD1_PATH))

UBOOT_MAKE_FLAGS := $(filter-out LOCALVERSION=%,$(UBOOT_MAKE_FLAGS)) LOCALVERSION="-zwrt"

define Package/u-boot-zte_g7615av5/config
	source "$(SOURCE)/Config.in"
endef

define Build/Prepare
	rm -rf $(PKG_BUILD_DIR)
	mkdir -p $(PKG_BUILD_DIR)
	if [ -n "$(UBOOT_ZTE_EXT_SRC)" ] && [ -f "$(UBOOT_ZTE_EXT_SRC)/Makefile" ]; then \
		$(CP) $(UBOOT_ZTE_EXT_SRC)/. $(PKG_BUILD_DIR)/; \
	elif [ -f "./src/Makefile" ]; then \
		$(CP) ./src/. $(PKG_BUILD_DIR)/; \
	else \
		$(call Build/Prepare/Default); \
	fi
endef

define Build/Configure
	if [ -d "$(UBOOT_ZTE_DTS_DIR)" ]; then \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_dts_to_uboot.py" \
			--uboot-root "$(PKG_BUILD_DIR)" \
			--dts-dir "$(UBOOT_ZTE_DTS_DIR)"; \
	else \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_dts_to_uboot.py" \
			--uboot-root "$(PKG_BUILD_DIR)"; \
	fi
	+$(MAKE) $(PKG_JOBS) -C $(PKG_BUILD_DIR) \
		CROSS_COMPILE=$(TARGET_CROSS) \
		$(UBOOT_CONFIGURE_VARS) \
		$(UBOOT_CONFIG)_defconfig
endef

define Build/Compile
	+$(MAKE) $(PKG_JOBS) -C $(PKG_BUILD_DIR) \
		CROSS_COMPILE=$(TARGET_CROSS) \
		$(UBOOT_MAKE_FLAGS) \
		u-boot.bin
	"$(PKG_BUILD_DIR)/tools/mkimage" -A arm64 -O u-boot -T standalone -C none \
		-a 0x81000000 -e 0x81000000 \
		-n "$(UBOOT_MKIMAGE_NAME)" \
		-d "$(PKG_BUILD_DIR)/u-boot.bin" \
		"$(PKG_BUILD_DIR)/u-boot.uimg.raw"
	if [ "$(UBOOT_ZTE_IP)" != "192.168.1.1" ]; then \
		python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import stitch_zte_mtd1 as s; raw=open(sys.argv[2],"rb").read(); p=s.patch_uimage_ip(raw, sys.argv[3]); open(sys.argv[4],"wb").write(p[:len(raw)])' \
			"$(PKG_BUILD_DIR)/tools/zwrt_zte" \
			"$(PKG_BUILD_DIR)/u-boot.uimg.raw" \
			"$(UBOOT_ZTE_IP)" \
			"$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"; \
	else \
		$(CP) "$(PKG_BUILD_DIR)/u-boot.uimg.raw" "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"; \
	fi
	sz=$$$$(stat -c%s "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"); \
	if [ "$$$$sz" -gt 262144 ]; then \
		echo "FATAL ANTI-BRICK GATE: $(VARIANT) u-boot.uimg ($$$$sz B) exceeds 256 KiB (262144 B)!" >&2; \
		exit 1; \
	fi
	$(TARGET_CROSS)objdump -t "$(PKG_BUILD_DIR)/u-boot" > "$(PKG_BUILD_DIR)/u-boot.sym"
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -Wall -Wextra -Werror $(TARGET_LDFLAGS) 		-o "$(PKG_BUILD_DIR)/zwrt-bootctl" "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_bootctl.c"
endef

define Package/u-boot/install
	$(INSTALL_DIR) $(1) $(1)/uboot-tools
	$(INSTALL_DATA) "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)" "$(1)/$(IMG_PREFIX)-$(VARIANT)-u-boot.uimg"
	$(INSTALL_DATA) "$(PKG_BUILD_DIR)/u-boot.sym" "$(1)/$(IMG_PREFIX)-$(VARIANT)-u-boot.sym"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/stitch_zte_mtd1.py" "$(1)/uboot-tools/stitch_zte_mtd1.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/parse_zwrtprobe_log.py" "$(1)/uboot-tools/parse_zwrtprobe_log.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/install_via_telnet.py" "$(1)/uboot-tools/install_via_telnet.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/zwrt-bootctl" "$(1)/uboot-tools/zwrt-bootctl"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt-boot" "$(1)/uboot-tools/zwrt-boot"
	if [ -n "$(UBOOT_ZTE_STOCK_MTD1)" ] && [ -f "$(UBOOT_ZTE_STOCK_MTD1)" ] && [ "$(findstring probe,$(VARIANT))" = "" ]; then \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/stitch_zte_mtd1.py" \
			--stock "$(UBOOT_ZTE_STOCK_MTD1)" \
			--uimg "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)" \
			--ip "$(UBOOT_ZTE_IP)" \
			--out "$(1)/$(IMG_PREFIX)-$(VARIANT)-mtd1-stitched.bin"; \
	fi
endef

$(eval $(call BuildPackage/U-Boot))
