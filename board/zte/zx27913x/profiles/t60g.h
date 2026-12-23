/* SPDX-License-Identifier: GPL-2.0+ */
/* Decoupled board profile for Ruijie T60G (zx279131-ruijie-t60g.dts) */
#ifndef _ZWRT_BOARD_PROFILE_T60G_H_
#define _ZWRT_BOARD_PROFILE_T60G_H_

#define BOARD_SLUG                "t60g"
#define BOARD_MODEL               "Ruijie T60G"
#define BOARD_SOC_NAME            "ZX279131"
#define BOARD_IS_GENERIC_PROBE    0
#define BOARD_IS_ZX279131         1
#if defined(CONFIG_ZWRT_PROBE_EDITION)
#define BOARD_BANNER_NAME         "t60g ZX279131 [PROBE-RO]"
#define BOARD_PROMPT              "T60G-PROBE> "
#else
#define BOARD_BANNER_NAME         "t60g ZX279131"
#define BOARD_PROMPT              "T60G-UBoot> "
#endif
#define BOARD_DTS_SOURCE          "zx279131-ruijie-t60g.dts"
/* T60G lab/LAN reachable Failsafe default (matches normal ZWRT LAN IP) */
#define BOARD_FAILSAFE_IP         "192.168.6.50"
#define BOARD_FAILSAFE_SERVER_IP  "192.168.6.100"
#define BOARD_LAYOUT_NAME         "zwrt-t60g-dts"
#define BOARD_IS_ZX279132         0
#define BOARD_MTD1_SIZE           0x00200000U
#define BOARD_STOCK_ENV_SIZE      0x00020000U
#define BOARD_NAND_PAGE_SIZE      2048U
#define BOARD_EXT_PHY_MDIO_BUS    0x0U
#define BOARD_EXT_PHY_ADDR        0xffU
#define BOARD_HAS_EXT_LAN1        0
#define BOARD_HAS_GE_PORT0        1
#define BOARD_GE_PORT0_LAN        1U
#define BOARD_SECMON_START        0x9ff70000UL
#define BOARD_SFC_CS_OFF          0x2cUL
#define BOARD_SFC_CS_MASK         0x20000000U
#define BOARD_HAS_ZX279201        0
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
#define BOARD_RESET_KEY_GPIO      (1)
#define BOARD_RESET_KEY_ACT_LOW   1
#define BOARD_FENCE_START         0x00200000U
#define BOARD_FENCE_START_STR     "0x00200000"
#define BOARD_FENCE_MIB           2U
#define BOARD_FENCE_MIB_STR       "2"
#define BOARD_DTS_FENCE_END       0x0ff00000U
#define BOARD_RO_HOLE_START       0x00000000U
#define BOARD_RO_HOLE_END         0x00000000U
#define BOARD_HAS_DTS_TAIL_BBT    0
#define BOARD_DEF_KERN_OFF        0x00200000U
#define BOARD_DEF_KERN_SIZE       0x01c00000U
#define BOARD_DEF_UBI_OFF         0x00200000U
#define BOARD_DEF_UBI_SIZE        0x00000000U
#define BOARD_BOOTMETA_OFF        0x01e00000U
#define BOARD_HAS_DEDICATED_BOOTMETA 0
#define BOARD_PAD_CFG_COUNT       0U
#define BOARD_PAD_CFG_ITEMS       { 0, 0 }
#define BOARD_SR_ROLE_BITS        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define BOARD_SR_NAMED_COUNT      0U
#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }
/* T60G PON LED is dual-color: red=GPIO52, green=GPIO17 (both active-low).
 * Keep red on by default so the generic Failsafe/idle LOS blink drives
 * green on top of red, producing red/orange alternating indication.
 */
#define BOARD_GPIO_LED_COUNT      2U
#define BOARD_GPIO_LED_ITEMS \
	{ "pon_red",   52U, 1U, 1U, 1 }, \
	{ "pon_green", 17U, 1U, 0U, 2 }
#define BOARD_KEY_COUNT           1U
#define BOARD_KEY_ITEMS           { "reset", 1U, 1U }
#define BOARD_USER_PART_COUNT     2U
#define BOARD_USER_PART_ITEMS     \
	{ "kernel", 0x00200000U, 0x01c00000U, 0U }, \
	{ "persist", 0x01e00000U, 0x00400000U, 0U }
#define BOARD_RO_PART_COUNT       13U
#define BOARD_RO_PART_ITEMS       \
	{ "u-boot", 0x00000000U, 0x00200000U, 0U }, \
	{ "kernel1", 0x02200000U, 0x02000000U, 0U }, \
	{ "others", 0x04200000U, 0x00600000U, 0U }, \
	{ "parameter tags", 0x04800000U, 0x00400000U, 0U }, \
	{ "usercfg", 0x04c00000U, 0x00800000U, 0U }, \
	{ "middleware", 0x05400000U, 0x00400000U, 0U }, \
	{ "wlan", 0x05800000U, 0x00400000U, 0U }, \
	{ "phoneapp", 0x05c00000U, 0x00200000U, 0U }, \
	{ "phoneapp1", 0x05e00000U, 0x00200000U, 0U }, \
	{ "osgi", 0x06000000U, 0x01e00000U, 0U }, \
	{ "osgi1", 0x07e00000U, 0x01e00000U, 0U }, \
	{ "plugin_data", 0x09c00000U, 0x06300000U, 0U }, \
	{ "GN25L95_datas", 0x0ff00000U, 0x00100000U, 0U }

#endif /* _ZWRT_BOARD_PROFILE_T60G_H_ */
