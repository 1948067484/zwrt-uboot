/* SPDX-License-Identifier: GPL-2.0+ */
/* Decoupled board profile for ZTE ZXHN G7611V2 (zx279133-zte-g7611v2.dts) */
#ifndef _ZWRT_BOARD_PROFILE_G7611V2_H_
#define _ZWRT_BOARD_PROFILE_G7611V2_H_

#define BOARD_SLUG                "g7611v2"
#define BOARD_MODEL               "ZTE ZXHN G7611V2"
#define BOARD_SOC_NAME            "ZX279133"
#define BOARD_IS_GENERIC_PROBE    0
#if defined(CONFIG_ZWRT_PROBE_EDITION)
#define BOARD_BANNER_NAME         "g7611v2 ZX279133 [PROBE-RO]"
#define BOARD_PROMPT              "G7611V2-PROBE> "
#else
#define BOARD_BANNER_NAME         "g7611v2 ZX279133"
#define BOARD_PROMPT              "G7611V2-UBoot> "
#endif
#define BOARD_DTS_SOURCE          "zx279133-zte-g7611v2.dts"
#define BOARD_LAYOUT_NAME         "zwrt-g7611v2-dts"
#define BOARD_IS_ZX279132         0
#define BOARD_MTD1_SIZE           0x00300000U
#define BOARD_STOCK_ENV_SIZE      0x00020000U
#define BOARD_NAND_PAGE_SIZE      2048U
#define BOARD_EXT_PHY_MDIO_BUS    0xffU
#define BOARD_EXT_PHY_ADDR        0xffU
#define BOARD_HAS_EXT_LAN1        0
#define BOARD_HAS_GE_PORT0        1
#define BOARD_GE_PORT0_LAN        1U
#define BOARD_SECMON_START        0x9ff70000UL
#define BOARD_SFC_CS_OFF          0x2cUL
#define BOARD_SFC_CS_MASK         0x20000000U
#define BOARD_HAS_ZX279201        1
#define BOARD_SSP0_CFG_DEFAULT    0x78U
#define BOARD_SSP0_HAS_P1_1       0
#define BOARD_PRIMARY_XMAC        0U
#define BOARD_PRIMARY_HW_PORT     5U
#define BOARD_SERDES_LANE         0U
#define BOARD_WOE_EXT_32B         0
#define BOARD_GE_PORT1_LAN        2U
#define BOARD_GE_PORT2_LAN        3U
#define BOARD_GE_PORT3_LAN        4U
#define BOARD_PHY_RST_GPIO        (-1)
#define BOARD_PHY_RST_ACTIVE_LOW  1
#define BOARD_PHY_RST_REL_ONLY    1
#define BOARD_LED_IS_SR           0
#define BOARD_SR_DATA_GPIO        23U
#define BOARD_SR_CLK_GPIO         26U
#define BOARD_SR_LATCH_GPIO       27U
#define BOARD_SR_NUM_LEDS         16U
#define BOARD_SR_HAS_MAP          0
#define BOARD_RESET_KEY_GPIO      (-1)
#define BOARD_RESET_KEY_ACT_LOW   1
#define BOARD_FENCE_START         0x01700000U
#define BOARD_FENCE_START_STR     "0x01700000"
#define BOARD_FENCE_MIB           23U
#define BOARD_FENCE_MIB_STR       "23"
#define BOARD_DTS_FENCE_END       0x04700000U
#define BOARD_RO_HOLE_START       0x00000000U
#define BOARD_RO_HOLE_END         0x00000000U
#define BOARD_HAS_DTS_TAIL_BBT    1
#define BOARD_DEF_KERN_OFF        0x01700000U
#define BOARD_DEF_KERN_SIZE       0x03000000U
#define BOARD_DEF_UBI_OFF         0x01700000U
#define BOARD_DEF_UBI_SIZE        0x03000000U
#define BOARD_BOOTMETA_OFF        0x04600000U
#define BOARD_HAS_DEDICATED_BOOTMETA 0
#define BOARD_PAD_CFG_COUNT       1U
#define BOARD_PAD_CFG_ITEMS       { 0x6cU, 0x228a2890U }
#define BOARD_SR_ROLE_BITS        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define BOARD_SR_NAMED_COUNT      0U
#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }
#define BOARD_GPIO_LED_COUNT      10U
#define BOARD_GPIO_LED_ITEMS      { "power", 22U, 1U, 1U, 0 }, { "internet", 28U, 1U, 0U, 3 }, { "los", 27U, 1U, 0U, 2 }, { "wlan", 29U, 1U, 0U, 4 }, { "usb", 13U, 1U, 0U, 6 }, { "phone", 26U, 1U, 0U, 7 }, { "lan1", 66U, 1U, 0U, 9 }, { "lan2", 67U, 1U, 0U, 10 }, { "lan3", 68U, 1U, 0U, 11 }, { "lan4", 69U, 1U, 0U, 12 }
#define BOARD_KEY_COUNT           0U
#define BOARD_KEY_ITEMS           { "", 0, 1 }
#define BOARD_USER_PART_COUNT     1U
#define BOARD_USER_PART_ITEMS     { "kernel", 0x01700000U, 0x03000000U, 0U }
#define BOARD_RO_PART_COUNT       11U
#define BOARD_RO_PART_ITEMS       { "u-boot", 0x00000000U, 0x00300000U, 0U }, { "others", 0x00300000U, 0x00200000U, 0U }, { "parameter tags", 0x00500000U, 0x00200000U, 0U }, { "wlan", 0x00700000U, 0x00200000U, 0U }, { "usercfg", 0x00900000U, 0x00800000U, 0U }, { "middle", 0x01100000U, 0x00600000U, 0U }, { "kernel2", 0x04700000U, 0x03000000U, 0U }, { "osgi1", 0x07700000U, 0x02c00000U, 0U }, { "osgi2", 0x0a300000U, 0x02c00000U, 0U }, { "plugin_data", 0x0cf00000U, 0x03000000U, 0U }, { "bbt_reserved", 0x0ff00000U, 0x00100000U, 0U }

#endif /* _ZWRT_BOARD_PROFILE_G7611V2_H_ */
