# SPDX-License-Identifier: GPL-2.0-only
# Auto-included by target/linux/zte/image/Makefile (`image/boards/*.mk`).
# Attaches BOTH the production U-Boot (`u-boot-<dev>`) AND its paired 100%
# Flash-write-locked per-board PROBE-RO image (`u-boot-<dev>_probe`) to every
# supported ZTE device so unverified machines always ship with a safe TFTP probe!

ZTE_UBOOT_SUPPORTED_DEVICES := \
	zte_g7615av5 \
	zte_g7615v2 \
	zte_g7715v5 \
	zte_f7005mv3 \
	zte_f7005tv3 \
	zte_f7015mv3 \
	zte_f7015tv3 \
	zte_f7015uv3b \
	zte_f7615mv3 \
	zte_f7615mv30 \
	zte_f7615uv3b \
	zte_g7615

define ZteAttachUbootPkg
ifneq ($$(origin Device/$(1)),undefined)
Device/$(1) += $$(newline)  DEVICE_PACKAGES += u-boot-$(1) u-boot-$(1)_probe zwrt-bootctl$$(newline)
endif
endef

$(foreach dev,$(ZTE_UBOOT_SUPPORTED_DEVICES),$(eval $(call ZteAttachUbootPkg,$(dev))))
