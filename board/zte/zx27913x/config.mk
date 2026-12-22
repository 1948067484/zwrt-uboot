# SPDX-License-Identifier: GPL-2.0+
PLATFORM_CPPFLAGS += -fno-ipa-cp -fno-unwind-tables -fno-asynchronous-unwind-tables
LDFLAGS_FINAL += --fix-cortex-a53-843419=adr
