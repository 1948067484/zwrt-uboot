// SPDX-License-Identifier: GPL-2.0+
/*
 * Ruijie T60G (ZTE ZX279131) Ethernet driver
 *
 * Ported from the ZX279131 PP/SW Linux driver: real MDIO/link management
 * on GPIO_MDIO0 (internal GEPHY 0x0a..0x0d) plus PP/SW BMU DMA TX/RX for
 * U-Boot ping/TFTP on the primary LAN path.
 */

#include <command.h>
#include <cpu_func.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <net.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/io.h>
#include "../../board/zte/zx27913x/zx27913x.h"

#define T60G_MDIO_BASE		0x14f01000UL
#define T60G_PP_BASE		0x18000000UL
#define T60G_SW_BASE		0x1a000000UL
#define T60G_GEPHY_FIRST	0x0aU
#define T60G_GEPHY_COUNT	4U

/* Local U-Boot DMA layout: keep clear of U-Boot relocation/load addresses. */
#define T60G_POOL_BASE		0x90000000UL
#define T60G_POOL_SIZE		0x01900000UL
#define T60G_RINGS_BASE		0x9e500000UL
#define T60G_RX_RING_BASE	T60G_RINGS_BASE
#define T60G_PON_TX_RING_BASE	(T60G_RINGS_BASE + 0x100000UL)
#define T60G_TX_RING_BASE	(T60G_RINGS_BASE + 0x108000UL)
#define T60G_TBL1_BASE		(T60G_RINGS_BASE + 0x110000UL)
#define T60G_TBL2_BASE		(T60G_RINGS_BASE + 0x118000UL)

#define T60G_RX_DESC_PER_Q	4096U
#define T60G_TX_DESC_COUNT	1024U
#define T60G_TX_DESC_SIZE	32U
#define T60G_MAX_FRAME		1536U
#define T60G_RX_COPY_SIZE	2048U
#define T60G_TX_MIN_FREE	0x190U

static bool g_mdio_ready;
static bool g_mdio_busy;
static u32 g_active_mask;

static inline u32 t60g_pp_rd(u32 off)
{
	return readl((void __iomem *)(T60G_PP_BASE + off));
}

static inline void t60g_pp_wr(u32 off, u32 val)
{
	writel(val, (void __iomem *)(T60G_PP_BASE + off));
}

static inline u32 t60g_sw_rd(u32 off)
{
	return readl((void __iomem *)(T60G_SW_BASE + off));
}

static inline void t60g_sw_wr(u32 off, u32 val)
{
	writel(val, (void __iomem *)(T60G_SW_BASE + off));
}

static inline void t60g_barrier(void)
{
	__asm__ volatile("dsb sy" ::: "memory");
}

static void t60g_dcache_flush(ulong addr, ulong len)
{
	ulong start = addr & ~0x3fUL;
	ulong end = (addr + len + 0x3fUL) & ~0x3fUL;

	if (end > start)
		flush_dcache_range(start, end);
}

static void t60g_dcache_inv(ulong addr, ulong len)
{
	ulong start = addr & ~0x3fUL;
	ulong end = (addr + len + 0x3fUL) & ~0x3fUL;

	if (end > start)
		invalidate_dcache_range(start, end);
}

static void t60g_mdio_pinmux(void)
{
	/* MDIO0 is p2-10/p2-11 on the shared ZX27913x pin map. */
	zx_pinctrl_mux_mdio0();
}

static void t60g_mdio_clock_enable(void)
{
	u32 v;

	/* Same TOPCRM MDIO enable bit as observed on ZX279133 stock U-Boot. */
	v = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38));
	writel(v | 0x00b00000U, (void __iomem *)(ZX_TOPCRM_BASE + 0x38));
}

static void t60g_mdio_init(void)
{
	if (g_mdio_ready)
		return;
	t60g_mdio_pinmux();
	t60g_mdio_clock_enable();
	g_mdio_ready = true;
}

static noinline int t60g_mdio_exec(u32 cmd)
{
	int t;

	if (!g_mdio_ready)
		t60g_mdio_init();
	g_mdio_busy = true;
	writel(0, (void __iomem *)(T60G_MDIO_BASE + 0x10));
	writel(cmd | 0x4000U, (void __iomem *)(T60G_MDIO_BASE + 0x14));
	for (t = 10000; t > 0; t--) {
		if (readl((void __iomem *)(T60G_MDIO_BASE + 0x10)) & BIT(0)) {
			writel(0, (void __iomem *)(T60G_MDIO_BASE + 0x10));
			writel(cmd, (void __iomem *)(T60G_MDIO_BASE + 0x14));
			g_mdio_busy = false;
			return 0;
		}
		udelay(1);
	}
	writel(0, (void __iomem *)(T60G_MDIO_BASE + 0x10));
	writel(cmd, (void __iomem *)(T60G_MDIO_BASE + 0x14));
	g_mdio_busy = false;
	return -ETIMEDOUT;
}

static noinline int t60g_mdio_read(u8 phy, u8 reg)
{
	u32 cmd = 0x1800U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	if (t60g_mdio_exec(cmd))
		return -ETIMEDOUT;
	return (int)(readl((void __iomem *)(T60G_MDIO_BASE + 0x08)) & 0xffffU);
}

static int t60g_mdio_write(u8 phy, u8 reg, u16 val)
{
	u32 cmd = 0x1400U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	if (!g_mdio_ready)
		t60g_mdio_init();
	writel(val, (void __iomem *)(T60G_MDIO_BASE + 0x04));
	return t60g_mdio_exec(cmd);
}

/* Exported diagnostic API used by zwrtprobe / recovery UI. */
noinline int zx_mdio_c22_diag_read(u8 phy, u8 reg)
{
	return t60g_mdio_read(phy, reg);
}

int zx_mdio_c22_write_ext(u8 phy, u8 reg, u16 val)
{
	return t60g_mdio_write(phy, reg, val);
}

/* T60G has no C45-only external PHY; keep API for diagnostics. */
noinline int zx_mdio_c45_read(u8 phy, u8 mmd, u16 reg)
{
	u32 ctrl;
	u32 saved;
	int val;

	if (!g_mdio_ready)
		t60g_mdio_init();
	saved = readl((void __iomem *)(T60G_MDIO_BASE + 0x14));
	ctrl = (saved & ~0x4fffU) | 0x3000U |
	       (((u32)phy & 0x1fU) << 5) | (mmd & 0x1fU);
	writel(reg, (void __iomem *)(T60G_MDIO_BASE + 0x0c));
	if (t60g_mdio_exec(ctrl))
		return -ETIMEDOUT;
	if (t60g_mdio_exec(ctrl | 0x0c00U))
		return -ETIMEDOUT;
	val = (int)(readl((void __iomem *)(T60G_MDIO_BASE + 0x08)) & 0xffffU);
	return val;
}

noinline int zx_mdio_c45_write(u8 phy, u8 mmd, u16 reg, u16 val)
{
	u32 ctrl;
	int ret;

	if (!g_mdio_ready)
		t60g_mdio_init();
	ctrl = (readl((void __iomem *)(T60G_MDIO_BASE + 0x14)) & ~0x4fffU) |
	       0x3000U | (((u32)phy & 0x1fU) << 5) | (mmd & 0x1fU);
	writel(val, (void __iomem *)(T60G_MDIO_BASE + 0x04));
	writel(reg, (void __iomem *)(T60G_MDIO_BASE + 0x0c));
	if (t60g_mdio_exec(ctrl))
		return -ETIMEDOUT;
	ret = t60g_mdio_exec(ctrl | 0x0400U);
	return ret;
}

noinline int zx_mdio_c45_modify(u8 phy, u8 mmd, u16 reg, u16 mask, u16 set)
{
	int cur = zx_mdio_c45_read(phy, mmd, reg);

	if (cur < 0)
		return cur;
	return zx_mdio_c45_write(phy, mmd, reg,
				 (u16)(((u16)cur & ~mask) | (set & mask)));
}

static u8 t60g_phy_link_duplex(u8 phy, bool *full)
{
	int v2;

	/* GEPHY vendor status: reg 0x1a bit6=link, bit7=full duplex,
	 * bits 8..9: 0=10M, 1=100M, 2=1000M. */
	v2 = t60g_mdio_read(phy, 0x1a);
	if (v2 < 0 || !(v2 & 0x40))
		return 0;
	if (full)
		*full = (v2 & 0x80) != 0;
	return 1;
}

u32 zx_eth_get_active_mask(void)
{
	u32 mask = 0;
	u32 i;

	for (i = 0; i < T60G_GEPHY_COUNT; i++) {
		if (t60g_phy_link_duplex((u8)(T60G_GEPHY_FIRST + i), NULL))
			mask |= BIT(i);
	}
	g_active_mask = mask;
	return mask;
}

bool zx_eth_any_phy_linked_fast(void)
{
	return zx_eth_get_active_mask() != 0;
}

void zx_eth_leds_init(void)
{
	t60g_mdio_init();
}

void zx_eth_leds_idle_poll(void)
{
	(void)zx_eth_get_active_mask();
}

struct t60g_eth_priv {
	u8 mac[6];
	bool started;
	bool hw_ready;
	u32 tx_prod;
	u32 tx_pending;
	u32 rxq_tail;
	u32 bmu_credit;
	u32 active_mask;
	u8 tx_port;
};

static struct t60g_eth_priv *g_eth_priv;
static u8 t60g_rx_copy[T60G_RX_COPY_SIZE] __aligned(64);
static bool g_rx_seen;
static bool g_recv_checked;

/* ---------------- PP/SW hardware helpers ---------------- */

static int t60g_wait_pp_bit1(u32 off, int loops)
{
	int i;

	for (i = 0; i < loops; i++) {
		if (t60g_pp_rd(off) & 1)
			return 0;
		udelay(1);
	}
	return -ETIMEDOUT;
}

static int t60g_wait_sw_bit1(u32 off, int loops)
{
	int i;

	for (i = 0; i < loops; i++) {
		if (t60g_sw_rd(off) & 1)
			return 0;
		udelay(1);
	}
	return -ETIMEDOUT;
}

static void t60g_pp_write_mac(const u8 *mac)
{
	u32 hi = ((u32)mac[0] << 8) | mac[1];
	u32 lo = ((u32)mac[2] << 24) | ((u32)mac[3] << 16) |
		 ((u32)mac[4] << 8) | mac[5];

	t60g_pp_wr(0x4, lo);
	t60g_pp_wr(0x8, (t60g_pp_rd(0x8) & 0xffff0000) | hi);
	t60g_sw_wr(0x140, lo);
	t60g_sw_wr(0x144, (t60g_sw_rd(0x144) & 0xffff0000) | hi);
}

static void t60g_usch_write_ram(int chan, int idx, u32 val)
{
	t60g_wait_pp_bit1(0x1c018, 2000);
	t60g_pp_wr(0x1c014, ((u32)chan << 22) | (u32)idx);
	t60g_pp_wr(0x1c01c, val);
}

static void t60g_sqmg_set_ram(int idx, int sel, u32 val)
{
	t60g_wait_sw_bit1(0x20018, 2000);
	t60g_sw_wr(0x20014, (u32)idx | ((u32)sel << 22));
	t60g_sw_wr(0x20020, 0);
	t60g_sw_wr(0x2001c, val);
	t60g_wait_sw_bit1(0x20018, 2000);
}

static void t60g_smac_reset(u32 mask)
{
	u32 v = t60g_sw_rd(0x2c0004);

	t60g_sw_wr(0x2c0004, v & ~mask);
	mdelay(1);
	t60g_sw_wr(0x2c0004, v | mask);
	mdelay(1);
}

static void t60g_smac_init_port(int port, u32 cfg)
{
	u32 base = (u32)(port + 1) << 18;
	u32 bit = 1u << port;
	u32 v;
	int i;

	if (!cfg)
		cfg = 0x706202;

	t60g_sw_wr(base, cfg);
	t60g_sw_wr(base + 0x8, 0x80000001);
	t60g_sw_wr(base + 0xe0, 0x00011200);
	t60g_sw_wr(base + 0xd00, t60g_sw_rd(base + 0xd00) | 0x2);
	t60g_sw_wr(base + 0xd30, t60g_sw_rd(base + 0xd30) | 0x20);

	v = t60g_sw_rd(0x283f0);
	if (cfg & 0x2000)
		v &= ~bit;
	else
		v |= bit;
	t60g_sw_wr(0x283f0, v);

	for (i = 0; i < 1000; i++) {
		if (t60g_sw_rd(0x28294 + (u32)port * 4) & 1)
			break;
		udelay(20);
	}
	if (i < 1000)
		t60g_sw_wr(0x28294 + (u32)port * 4 + 0x14, 1);
}

static int t60g_bmu_alloc_bp(u32 min_free)
{
	u32 avail, v;
	int i;

	avail = t60g_pp_rd(0x10080) & 0x3fff;
	if (avail <= min_free)
		return -ENOSPC;

	t60g_pp_wr(0x10014, 1);
	for (i = 0; i < 2000; i++) {
		if (!(t60g_pp_rd(0x10014) & 1))
			break;
		udelay(1);
	}
	if (i == 2000)
		return -ETIMEDOUT;

	v = t60g_pp_rd(0x1000c);
	t60g_pp_wr(0x10014, 0);
	if (!(v & 0x80000000u))
		return -ENOSPC;
	return (int)(v & 0xffff);
}

static void t60g_bmu_free_bp(u32 bp, u32 flag)
{
	struct t60g_eth_priv *priv = g_eth_priv;
	int i;

	if (!priv->bmu_credit) {
		for (i = 0; i < 2000; i++) {
			u32 v = t60g_pp_rd(0x100dc);

			priv->bmu_credit = (v >> 3) & 0x3f;
			if (priv->bmu_credit)
				break;
			udelay(1);
		}
	}
	if (priv->bmu_credit) {
		priv->bmu_credit--;
		t60g_pp_wr(0x10010, (bp & 0xffff) | ((flag & 0xff) << 16));
	}
}

static void t60g_pp_release_rx_desc(u32 qidx, u32 count, u32 kind)
{
	int i;

	for (i = 0; i < 2000; i++) {
		if (!(t60g_pp_rd(0xc064) & 1))
			break;
		udelay(1);
	}
	t60g_pp_wr(0xc068, (((u32)qidx >> 3) << 14) |
		   ((kind & 1) << 3) |
		   ((u32)qidx & 7) |
		   ((count & 0x3ff) << 4));
	t60g_pp_wr(0xc064, 1);
}

static int t60g_pp_cla_wait_ready(void)
{
	int i;

	for (i = 0; i < 1000; i++) {
		if (t60g_pp_rd(0x4338) & 1)
			return 0;
		udelay(1);
	}
	printf("t60g_eth: PP CLA cmd timeout (0x%08x)\n", t60g_pp_rd(0x4334));
	return -ETIMEDOUT;
}

static int t60g_pp_cla_write_words(u32 opc, u32 idx, const u32 *data, int nwords)
{
	int i, ret;

	ret = t60g_pp_cla_wait_ready();
	if (ret)
		return ret;
	t60g_pp_wr(0x4334, (opc << 21) | (idx & 0x1fffff));
	ret = t60g_pp_cla_wait_ready();
	if (ret)
		return ret;
	for (i = nwords - 1; i >= 1; i--)
		t60g_pp_wr(0x433c + 4 * i, data[i]);
	t60g_pp_wr(0x433c, data[0]);
	return t60g_pp_cla_wait_ready();
}

static int t60g_pp_cla_hash_map(u32 idx, u8 bank, u32 *opc, u32 *slot)
{
	if (idx >= 0x400) {
		if (idx > 0x407)
			return -EINVAL;
		*opc = 0x12;
		*slot = (idx - 0x400) + (bank ? 8 : 0);
		return 0;
	}
	if (!bank) {
		if (idx < 0x100) { *opc = 2; *slot = idx; }
		else if (idx < 0x200) { *opc = 3; *slot = idx - 0x100; }
		else if (idx < 0x280) { *opc = 4; *slot = idx - 0x200; }
		else if (idx < 0x300) { *opc = 5; *slot = idx - 0x280; }
		else if (idx < 0x340) { *opc = 0x14; *slot = idx - 0x300; }
		else if (idx < 0x380) { *opc = 0x15; *slot = idx - 0x340; }
		else if (idx < 0x3c0) { *opc = 0x16; *slot = idx - 0x380; }
		else { *opc = 0x17; *slot = idx - 0x3c0; }
	} else {
		if (idx < 0x100) { *opc = 0xa; *slot = idx; }
		else if (idx < 0x200) { *opc = 0xb; *slot = idx - 0x100; }
		else if (idx < 0x280) { *opc = 0xc; *slot = idx - 0x200; }
		else if (idx < 0x300) { *opc = 0xd; *slot = idx - 0x280; }
		else if (idx < 0x340) { *opc = 0x18; *slot = idx - 0x300; }
		else if (idx < 0x380) { *opc = 0x19; *slot = idx - 0x340; }
		else if (idx < 0x3c0) { *opc = 0x1a; *slot = idx - 0x380; }
		else { *opc = 0x1b; *slot = idx - 0x3c0; }
	}
	return 0;
}

static int t60g_pp_cla_hash_write(u8 bank, u32 idx, const u32 *data, int nwords)
{
	u32 opc, slot;
	int ret;

	ret = t60g_pp_cla_hash_map(idx, bank, &opc, &slot);
	if (ret)
		return ret;
	return t60g_pp_cla_write_words(opc, slot, data, nwords);
}

static int t60g_pp_opc_wait_ready(int sel)
{
	u32 off = sel ? 0x28018 : 0x20018;
	int i;

	for (i = 0; i < 1000; i++) {
		if (t60g_pp_rd(off) & 1)
			return 0;
		udelay(1);
	}
	printf("t60g_eth: PP OPC[%d] timeout\n", sel);
	return -ETIMEDOUT;
}

static int t60g_pp_opc_write_static(int sel, u32 w2, u32 w3,
				    u32 w4, u32 w5, u32 w6)
{
	u32 base = sel ? 0x28000 : 0x20000;
	int ret;

	ret = t60g_pp_opc_wait_ready(sel);
	if (ret)
		return ret;
	t60g_pp_wr(base + 0x14, (w3 & 0xfffff) | (w2 << 22));
	ret = t60g_pp_opc_wait_ready(sel);
	if (ret)
		return ret;
	t60g_pp_wr(base + 0x28, 0);
	t60g_pp_wr(base + 0x24, w6);
	t60g_pp_wr(base + 0x20, w5);
	t60g_pp_wr(base + 0x1c, w4);
	return t60g_pp_opc_wait_ready(sel);
}

static void t60g_pp_write_onu_mac_hw(int idx, const u8 *mac)
{
	u32 hi = ((u32)mac[0] << 8) | mac[1];
	u32 lo = ((u32)mac[2] << 24) | ((u32)mac[3] << 16) |
		 ((u32)mac[4] << 8) | mac[5];
	u32 off = (u32)idx * 8;

	if (idx <= 7) {
		t60g_pp_wr(off + 4, lo);
		t60g_pp_wr(off + 8, (t60g_pp_rd(off + 8) & 0xffff0000) | hi);
	} else {
		t60g_pp_wr(off + 0x460, lo);
		t60g_pp_wr(off + 0x464, (t60g_pp_rd(off + 0x464) & 0xffff0000) | hi);
	}
}

static int t60g_pp_program_cla_tables_static(void)
{
	static const u32 payload_t0[18] = {
		0x00002492, 0x80000000, 0x2100e0c0, 0x00000001,
		0x00000000, 0x00000000, 0xf0000000, 0xfffff00f,
		0xffffffff, 0x00000fff, 0x00000000, 0x00000000,
		0x00000000, 0x00000000, 0x00000000, 0x00000000,
		0x00000000, 0x00000000,
	};
	static const u32 payload_t1[18] = {
		0xdb6db6db, 0x60036db6, 0xe0c0a080, 0x61412100,
		0xe1c1a181, 0x62422201, 0x00000002, 0xfffffff0,
		0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
		0xffffffff, 0xffffffff, 0xffffffff, 0x00000fff,
		0x00000000, 0x00000000,
	};
	static const u32 payload_t2[18] = {
		0x0016a492, 0x80000000, 0x2100e0c0, 0x00002001,
		0x00000000, 0x00000000, 0xf0000000, 0xfffff00f,
		0xffffffff, 0xffffffff, 0x00000fff, 0x00000000,
		0x00000000, 0x00000000, 0x00000000, 0x00000000,
		0x00000000, 0x00000000,
	};
	static const u32 payload_t3[18] = {
		0xdb6db6db, 0x616b6db6, 0xe0c0a080, 0x61412100,
		0xe1c1a181, 0x62422201, 0x00002002, 0xfffffff0,
		0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
		0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
		0x00000fff, 0x00000000,
	};
	u32 zero18[18] = { 0 };
	u32 tmp[18];
	u32 i;
	int j, ret;

	for (i = 0; i < 0x400; i++) {
		ret = t60g_pp_cla_hash_write(0, i, zero18, 18);
		if (ret)
			return ret;
		ret = t60g_pp_cla_write_words(29, i, zero18, 1);
		if (ret)
			return ret;
		ret = t60g_pp_cla_write_words(30, i, zero18, 1);
		if (ret)
			return ret;
	}
	for (i = 0; i < 0x800; i++) {
		ret = t60g_pp_cla_write_words(28, i, zero18, 2);
		if (ret)
			return ret;
	}
	for (i = 0; i < 0x80; i++) {
		ret = t60g_pp_cla_write_words(1, i, zero18, 18);
		if (ret)
			return ret;
	}
	for (i = 15; i < 103; i += 8) {
		u32 base = i - 3;

		ret = t60g_pp_cla_write_words(1, base, payload_t0, 18);
		if (ret)
			return ret;
		memcpy(tmp, payload_t0, sizeof(tmp));
		tmp[17] = 0x800;
		ret = t60g_pp_cla_write_words(1, base + 1, tmp, 18);
		if (ret)
			return ret;
		memcpy(tmp, payload_t1, sizeof(tmp));
		tmp[17] = 0x400;
		ret = t60g_pp_cla_write_words(1, base + 2, tmp, 18);
		if (ret)
			return ret;
		memcpy(tmp, payload_t1, sizeof(tmp));
		tmp[17] = 0xc00;
		ret = t60g_pp_cla_write_words(1, base + 3, tmp, 18);
		if (ret)
			return ret;
	}
	ret = t60g_pp_cla_write_words(1, 0x58, payload_t2, 18);
	if (ret)
		return ret;
	memcpy(tmp, payload_t2, sizeof(tmp));
	tmp[17] = 0x800;
	ret = t60g_pp_cla_write_words(1, 0x59, tmp, 18);
	if (ret)
		return ret;
	ret = t60g_pp_cla_write_words(1, 0x62, payload_t3, 18);
	if (ret)
		return ret;
	memcpy(tmp, payload_t3, sizeof(tmp));
	tmp[17] = 0xc00;
	ret = t60g_pp_cla_write_words(1, 0x63, tmp, 18);
	if (ret)
		return ret;
	for (i = 0; i < 0x10; i++) {
		ret = t60g_pp_cla_write_words(0, i, zero18, 18);
		if (ret)
			return ret;
	}
	for (j = 0; j < 2; j++) {
		ret = t60g_pp_opc_write_static(j, 3, 0, 0, 0, 0);
		if (ret)
			return ret;
		ret = t60g_pp_opc_write_static(j, 0, 0, 0xf0000000, 0xff, 0);
		if (ret)
			return ret;
	}
	return 0;
}

static int t60g_pp_offload_static_init(void)
{
	u8 zero_mac[6] = { 0 };
	int i;

	for (i = 1; i < 16; i++)
		t60g_pp_write_onu_mac_hw(i, zero_mac);
	for (i = 0; i < 8; i++) {
		t60g_pp_wr(0xc0 + 4 * i, 0);
		t60g_pp_wr(0x280 + 4 * i, 0);
	}
	t60g_pp_wr(0x4488, 0x7fff7fff);
	t60g_pp_wr(0x4134, 0xe0000000);
	t60g_pp_wr(0x4058, 0xe4e4);
	t60g_pp_wr(0x40e4, 0);
	t60g_pp_wr(0x4174, 0);
	t60g_pp_wr(0x4178, 0);
	t60g_pp_wr(0x41d8, 0xf);
	t60g_pp_wr(0x408c, 1);
	return t60g_pp_program_cla_tables_static();
}

static int t60g_hw_init(void)
{
	u32 v;
	int i, j, bit, ret;

	printf("t60g_eth: PP/SW hw init...\n");

	/* Enable PP/SW/MDIO clocks in TOPCRM, then initialize PP/SW. */
	v = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x4c));
	writel(v | 0x7e00U, (void __iomem *)(ZX_TOPCRM_BASE + 0x4c));
	mdelay(12);

	/* Reset SW/PON block to clear stale PP RX/TX queue indices left by
	 * stock U-Boot's TFTP (matches Linux zx_hw_init reset sequence). */
	printf("t60g_eth: SW/PON reset...\n");
	t60g_sw_wr(0x2c0004, 0);
	writel(0, (void __iomem *)(0x17000000UL + 0x240004));
	mdelay(9);
	t60g_sw_wr(0x2c0004, 0xffffffff);
	writel(0xffffffff, (void __iomem *)(0x17000000UL + 0x240004));
	mdelay(5);
	printf("t60g_eth: SW/PON reset done\n");

	t60g_sw_wr(0x20080, 4);
	t60g_sw_wr(0x8, 0xffffffff);
	t60g_sw_wr(0xc, 0x1ff);
	t60g_pp_wr(0x128, 0x3e00);
	mdelay(21);

	t60g_pp_wr(0x104, 0xffffffff);
	t60g_pp_wr(0xa0, 0x8100);
	t60g_pp_wr(0xa4, 0x9100);
	t60g_pp_wr(0xa8, 0x88a8);
	t60g_pp_wr(0xac, 0x9200);
	t60g_pp_wr(0xb0, 0x8100);
	t60g_pp_wr(0xb4, 0x8100);
	t60g_pp_wr(0xb8, 0x8100);
	t60g_pp_wr(0xbc, 0x8100);

	for (i = 0; i < 0x108; i++) {
		t60g_wait_pp_bit1(0xc018, 5000);
		t60g_pp_wr(0xc014, (u32)i);
		t60g_pp_wr(0xc028, 0);
		t60g_pp_wr(0xc024, 0);
		t60g_pp_wr(0xc020, 0);
		t60g_pp_wr(0xc01c, i > 7 ? 0x003ff840 : 0x00600020);
	}
	for (i = 0; i < 0x108; i++) {
		t60g_wait_pp_bit1(0xc018, 5000);
		t60g_pp_wr(0xc014, (u32)i | 0x800000);
		t60g_pp_wr(0xc028, 0);
		t60g_pp_wr(0xc024, 0);
		t60g_pp_wr(0xc020, 0);
		t60g_pp_wr(0xc01c, 0x00400020);
	}
	for (i = 0; i < 0x100; i++) {
		t60g_wait_pp_bit1(0xc018, 5000);
		t60g_pp_wr(0xc014, (u32)i | 0x1000000);
		t60g_pp_wr(0xc028, 0x20);
		t60g_pp_wr(0xc024, 0x00100200);
		t60g_pp_wr(0xc020, 0x0100ff80);
		t60g_pp_wr(0xc01c, 0xff803fff);
	}
	for (i = 0; i < 9; i++) {
		t60g_wait_pp_bit1(0xc018, 5000);
		t60g_pp_wr(0xc014, (u32)i | 0x1800000);
		t60g_pp_wr(0xc028, 0);
		t60g_pp_wr(0xc024, 0);
		t60g_pp_wr(0xc020, 0);
		t60g_pp_wr(0xc01c, 0x00c00040);
	}

	t60g_pp_wr(0xc040, 0x3ff);
	t60g_pp_wr(0xc070, 0x1fff);
	t60g_pp_wr(0xc074, 0x1fff9fff);
	t60g_pp_wr(0xc004, 0x1e);
	t60g_pp_wr(0xc060, 7);
	t60g_pp_wr(0x4048, 0x37892);
	t60g_pp_wr(0x404c, 2);
	t60g_pp_wr(0x4050, 0);
	t60g_pp_wr(0x408c, 1);
	t60g_pp_wr(0x4134, 0xe0000000);
	t60g_pp_wr(0x4488, 0x7fff7fff);
	t60g_pp_wr(0x8044, 0xfac688);
	t60g_pp_wr(0x8040, 0xfac688);
	t60g_pp_wr(0x8048, 0x0ee6b280);
	t60g_pp_wr(0x8000, t60g_pp_rd(0x8000) | 1);
	t60g_pp_wr(0x14004, t60g_pp_rd(0x14004) & ~1u);
	t60g_pp_wr(0x1c028, 0x1869);
	t60g_pp_wr(0x1c024, 0x14);
	t60g_pp_wr(0x1c004, 0x05f5e100);

	for (j = 0; j < 0x20; j++) {
		t60g_pp_wr(0x1c380 + (u32)j * 4, 0xff);
		t60g_usch_write_ram(5, j, 0xfffff);
		t60g_usch_write_ram(6, j, 0xfffff);
		t60g_usch_write_ram(0, j, 0);
		t60g_usch_write_ram(7, j, 0);
	}
	for (j = 0; j < 0x80; j++)
		t60g_usch_write_ram(8, j, 0x100);
	for (j = 0; j < 0x100; j++) {
		t60g_usch_write_ram(1, j, 0x100);
		t60g_usch_write_ram(2, j, 0xfffff);
		t60g_usch_write_ram(3, j, 0xfffff);
	}

	t60g_pp_wr(0x1c000, 0x46);
	t60g_pp_wr(0x20000, (t60g_pp_rd(0x20000) & ~7u) | 4u);
	t60g_pp_wr(0x2004c, 6);
	t60g_pp_wr(0x200b4, 0x41);
	t60g_pp_wr(0x2c054, 1);
	t60g_pp_wr(0x2c058, 2);
	t60g_pp_wr(0x2c05c, 3);
	t60g_pp_wr(0x10000, 0);
	t60g_pp_wr(0x10004, 0x0104c040);
	t60g_pp_wr(0x10008, 0x0104c040);
	t60g_pp_wr(0x10058, 0x17f);
	t60g_pp_wr(0x1005c, 0xf);

	{
		u16 *t1 = (u16 *)(ulong)T60G_TBL1_BASE;
		u16 *t2 = (u16 *)(ulong)T60G_TBL2_BASE;

		for (i = 0; i < 0x3000; i++)
			t1[i] = (u16)(((u16)i << 8) | ((u16)i >> 8));
		for (i = 0; i < 0x200; i++)
			t2[i] = (u16)(((u16)i << 8) | ((u16)i >> 8));
		t60g_dcache_flush(T60G_TBL1_BASE, 0x6000);
		t60g_dcache_flush(T60G_TBL2_BASE, 0x400);
	}

	t60g_pp_wr(0xe8, (u32)T60G_TBL1_BASE);
	t60g_pp_wr(0xec, (u32)T60G_TBL2_BASE);
	t60g_pp_wr(0xf4, (u32)T60G_POOL_BASE);
	t60g_pp_wr(0xf8, (u32)(T60G_POOL_BASE + 0x1800000UL));
	t60g_pp_wr(0xfc, 0x08000800);
	t60g_pp_wr(0xf0, (u32)T60G_RX_RING_BASE);
	t60g_pp_wr(0x10048, 0x30000000);
	t60g_pp_wr(0x1004c, 0x02000000);
	t60g_pp_wr(0x10014, 0);

	t60g_pp_wr(0x18000, 0x003f6564);
	t60g_pp_wr(0x18004, 0x7f);
	t60g_pp_wr(0x18010, 0xffffffff);
	t60g_pp_wr(0x18028, 1);
	t60g_pp_wr(0x1802c, 1);
	t60g_pp_wr(0x18030, 0x4e20);
	t60g_pp_wr(0x18034, 0x80);
	t60g_pp_wr(0x18020, 0x40);
	t60g_pp_wr(0x18024, 0x40);
	t60g_pp_wr(0x1803c, 0x00400040);
	t60g_pp_wr(0x18050, (u32)T60G_PON_TX_RING_BASE);
	t60g_pp_wr(0x18060, (u32)T60G_TX_RING_BASE);

	if (g_eth_priv) {
		g_eth_priv->tx_prod = 0;
		g_eth_priv->tx_pending = 0;
	}

	memset((void *)(ulong)T60G_RX_RING_BASE, 0, 0x100000);
	memset((void *)(ulong)T60G_PON_TX_RING_BASE, 0, 0x8000);
	memset((void *)(ulong)T60G_TX_RING_BASE, 0, 0x8000);
	t60g_dcache_flush(T60G_RINGS_BASE, 0x300000);
	t60g_barrier();
	t60g_pp_wr(0x10000, 1);

	/* SW switch configuration (stock T60G programming). */
	t60g_sw_wr(0x14000, 0xffffffff);
	t60g_sw_wr(0x14004, 0xffffffff);
	t60g_sw_wr(0x14008, 0xffffffff);
	t60g_sw_wr(0x14008, 0x7d);
	t60g_sw_wr(0x14898, 0xfffffdff);
	t60g_sw_wr(0x1489c, 0xffffffff);
	t60g_sw_wr(0x148a0, 0x3fd);
	for (i = 0; i < 9; i++)
		t60g_sw_wr(0x140d0 + (u32)i * 4, 0);
	for (i = 0; i < 9; i++) {
		u32 base = 0x1411c + (u32)i * 0x10;

		t60g_sw_wr(base + 0, 0x55555555);
		t60g_sw_wr(base + 4, 0x55555555);
		t60g_sw_wr(base + 8, 0x55555515);
		t60g_sw_wr(base + 12, 0x10041545);
	}
	t60g_sw_wr(0x1477c, 0x55555555);
	t60g_sw_wr(0x14780, 0x55555555);
	t60g_sw_wr(0x14784, 0x55555515);
	t60g_sw_wr(0x14788, 0x10041505);

	t60g_sw_wr(0x1c004, 0x002003ff);
	t60g_sw_wr(0x1c340, 0x3d5ff7ff);
	t60g_sw_wr(0x1c344, 0x1e);
	t60g_sw_wr(0x1c380, 0x31f);
	t60g_sw_wr(0x1c63c, 0xaaaaaaaa);
	t60g_sw_wr(0x1c1c0, 0xff);
	t60g_sw_wr(0x1c1c4, 0x00055555);
	t60g_sw_wr(0x1c188, 0x000bf874);
	t60g_sw_wr(0x1c2c0, 0xfffffcfe);
	t60g_sw_wr(0x1c300, 0xffffff);
	t60g_sw_wr(0x1c304, 0xffffffff);
	t60g_sw_wr(0x1c050, 0xffffffff);
	t60g_sw_wr(0x1c014, 0x01000000);
	t60g_sw_wr(0x1c01c, 0x00078001);
	t60g_sw_wr(0x1c008, 0x00260000);
	t60g_sw_wr(0x1c3c0, 0x31e);
	t60g_sw_wr(0x1c3c4, 1);
	t60g_sw_wr(0x1c3c8, 1);
	t60g_sw_wr(0x1c3cc, 1);
	t60g_sw_wr(0x1c3d0, 1);
	t60g_sw_wr(0x1c3dc, 1);
	t60g_sw_wr(0x1c3e0, 1);
	t60g_sw_wr(0x1c3e4, 1);
	t60g_sw_wr(0x4000, 0x3000000c);
	t60g_sw_wr(0x4250, 0x30003000);
	t60g_sw_wr(0x4254, 0x30003000);
	for (i = 0; i < 7; i++)
		t60g_sw_wr(0x4200 + (u32)i * 4, 0x01ff05ff);
	t60g_sw_wr(0x18000, t60g_sw_rd(0x18000) | 0x21);
	t60g_sw_wr(0x1800c, 0x0ee6b280);
	t60g_sw_wr(0x2002c, t60g_sw_rd(0x2002c) & ~1u);
	t60g_sw_wr(0x20030, 0x60);
	t60g_sw_wr(0x20034, 1);
	t60g_sw_wr(0x20038, 1);
	t60g_sw_wr(0x2003c, 0);
	t60g_sw_wr(0x20040, 0x800);
	t60g_sw_wr(0x20044, 0x800);
	t60g_sw_wr(0x20048, 0);
	t60g_sw_wr(0x2004c, 0x80);
	t60g_sw_wr(0x20060, 0x80);
	t60g_sw_wr(0x20064, 0);
	t60g_sw_wr(0x20068, 0);
	t60g_sw_wr(0x2006c, 0xbb8);

	for (bit = 0; bit < 10; bit++) {
		bool en = (0x9e >> bit) & 1;

		for (i = 0; i < 8; i++) {
			int port = bit * 8 + i;
			u32 v2, v0;

			if (i == 0) {
				v2 = en ? 0x80 : (bit >= 8 ? 0x80 : 0);
				v0 = en ? 0xbb8 : (bit >= 8 ? 0x200 : 0);
			} else {
				v2 = en ? 0x80 : (bit >= 8 ? 0x80 : 0);
				v0 = v2;
			}
			t60g_sqmg_set_ram(port, 2, v2);
			t60g_sqmg_set_ram(port, 0, v0);
		}
	}

	t60g_sw_wr(0x20078, 0x7f);
	t60g_sw_wr(0xc000, 0x20000031);
	t60g_sw_wr(0x4, 0xffffffff);
	t60g_sw_wr(0x48, 0);
	t60g_sw_wr(0x230, 0x800);
	v = t60g_sw_rd(0x38034);
	t60g_sw_wr(0x38034, (v & 0x3u) | 4u);
	t60g_sw_wr(0x30020, 0);
	t60g_sw_wr(0x30080, 0);
	t60g_sw_wr(0x30084, 0);
	t60g_sw_wr(0x30000, 0xffffffff);
	t60g_sw_wr(0x30004, 0xffffffff);
	t60g_sw_wr(0x30008, 0x7f);
	t60g_sw_wr(0x283f0, 0);

	/* CPU-only trap path defaults matching zx_sw_l2_exit(). */
	{
		u32 val = t60g_sw_rd(0x1c004) & ~0x001ffc00U;

		t60g_sw_wr(0x230, 0x800);
		t60g_sw_wr(0x1c1c0, 0);
		t60g_barrier();
		for (i = 0; i < 4; i++)
			t60g_sw_wr(0x1c3c0 + 4 * (i + 1), 1);
		t60g_sw_wr(0x1c3c0, 0x31e);
		t60g_sw_wr(0x1c1c0, 0xff);
		t60g_sw_wr(0x1c004, val | 0x001ffc00U);
		mdelay(2);
		t60g_sw_wr(0x1c004, val);
		mdelay(1);
	}

	for (i = 0; i < 4; i++) {
		u32 off = 0x60 + (u32)i * 4;

		t60g_sw_wr(off, (t60g_sw_rd(off) & 0xfc7fffff) | 0x800000);
		t60g_smac_reset(1u << i);
		t60g_smac_init_port(i, 0x70e203);
		t60g_sw_wr((u32)(i + 1) << 18,
			   t60g_sw_rd((u32)(i + 1) << 18) & ~3u);
	}

	for (i = 0; i < 4; i++) {
		int phy = T60G_GEPHY_FIRST + i;
		int rv;

		t60g_mdio_write(phy, 0x10, 0xb640);
		t60g_mdio_write(phy, 0x11, 0x18);
		t60g_mdio_write(phy, 0x18, 5);
		t60g_mdio_read(phy, 0x19);
		rv = t60g_mdio_read(phy, 0);
		if (rv >= 0)
			t60g_mdio_write(phy, 0, ((u32)rv & 0xe5ff) | 0x1200);
	}

	ret = t60g_pp_offload_static_init();
	if (ret) {
		printf("t60g_eth: static CLA init failed (%d)\n", ret);
		return ret;
	}
	printf("t60g_eth: PP/SW hw init ok\n");
	return 0;
}

/* Program SW port MAC speed/duplex and enable linked GEPHYs. */
static void t60g_sync_links(struct t60g_eth_priv *priv, bool verbose)
{
	u32 mask = 0;
	u32 i;

	for (i = 0; i < T60G_GEPHY_COUNT; i++) {
		u8 phy = (u8)(T60G_GEPHY_FIRST + i);
		u32 off = (i + 1) << 18;
		int v2;
		u32 sreg, speed_code;
		bool full;

		(void)t60g_mdio_read(phy, 0x19);
		v2 = t60g_mdio_read(phy, 0x1a);
		if (v2 < 0 || !(v2 & 0x40)) {
			t60g_sw_wr(off, t60g_sw_rd(off) & ~3u);
			continue;
		}
		speed_code = ((u32)v2 >> 8) & 3;
		if (speed_code == 3)
			continue;

		sreg = t60g_sw_rd(off);
		if (speed_code == 2)
			sreg &= ~0x8000u;
		else {
			sreg &= ~0xc000u;
			if (speed_code == 1)
				sreg |= 0x8000u;
			else
				sreg |= 0xc000u;
		}
		full = (v2 & 0x80) != 0;
		if (full)
			sreg |= 0x2000u;
		else
			sreg &= ~0x2000u;

		if (((t60g_sw_rd(off) ^ sreg) & 0x2000u) != 0) {
			t60g_smac_reset(1u << i);
			t60g_smac_init_port((int)i, sreg);
		}
		t60g_sw_wr(off, sreg | 3u);
		mask |= BIT(i);
		if (verbose) {
			u32 speed = speed_code == 2 ? 1000 :
				    speed_code == 1 ? 100 : 10;

			printf("t60g_eth: lan%u link %uM %s\n", i + 1, speed,
			       full ? "full" : "half");
		}
	}
	priv->active_mask = mask;
	g_active_mask = mask;
	if (mask && !priv->tx_port) {
		u32 p = __ffs(mask);

		priv->tx_port = (u8)p;
	}
	if (mask && !(mask & BIT(priv->tx_port)))
		priv->tx_port = (u8)__ffs(mask);
}

void zx_eth_poll_link_changes(void)
{
	if (g_eth_priv && g_eth_priv->hw_ready) {
		t60g_sync_links(g_eth_priv, false);
	} else {
		(void)zx_eth_get_active_mask();
	}
}

void zx_eth_reset_phys(bool for_linux)
{
	u32 i;

	(void)for_linux;
	t60g_mdio_init();
	/* Soft-restart auto-negotiation on each internal GEPHY. */
	for (i = 0; i < T60G_GEPHY_COUNT; i++) {
		u8 phy = (u8)(T60G_GEPHY_FIRST + i);
		int bmcr = t60g_mdio_read(phy, 0);

		if (bmcr < 0)
			continue;
		t60g_mdio_write(phy, 0, (u16)((bmcr & ~0x1000) | 0x0200));
	}
}

void zx_eth_quiesce_for_linux(void)
{
	/* Stage-1 U-Boot quiesce is best-effort; Linux reprobes PP/SW. */
	if (g_eth_priv && g_eth_priv->hw_ready) {
		t60g_pp_wr(0x10000, 0);
		t60g_barrier();
	}
}

void zx_eth_dump_hw_diag(void)
{
	u32 i;

	printf("T60G GEPHY 0x0a..0x0d link status:\n");
	for (i = 0; i < T60G_GEPHY_COUNT; i++) {
		u8 phy = (u8)(T60G_GEPHY_FIRST + i);
		int id1 = t60g_mdio_read(phy, 2);
		int id2 = t60g_mdio_read(phy, 3);
		int st  = t60g_mdio_read(phy, 0x1a);

		printf("  p%u phy 0x%02x id=%04x:%04x reg1a=%04x%s\n",
		       i + 1U, phy, id1 & 0xffff, id2 & 0xffff, st & 0xffff,
		       (st >= 0 && (st & 0x40)) ? " LINK" : "");
	}
	if (g_eth_priv)
		printf("  PP/SW: hw_ready=%u mask=0x%x tx=%u rx_tail=%u\n",
		       g_eth_priv->hw_ready ? 1U : 0U,
		       g_eth_priv->active_mask, g_eth_priv->tx_pending,
		       g_eth_priv->rxq_tail);
}

/* ---------------- U-Boot eth_ops ---------------- */

static int t60g_eth_start(struct udevice *dev)
{
	struct t60g_eth_priv *priv = dev_get_priv(dev);
	int ret;

	t60g_mdio_init();
	if (!eth_env_get_enetaddr("ethaddr", priv->mac)) {
		priv->mac[0] = 0x00;
		priv->mac[1] = 0x41;
		priv->mac[2] = 0x71;
		priv->mac[3] = 0x00;
		priv->mac[4] = 0x00;
		priv->mac[5] = 0x50;
	}
	(void)eth_env_set_enetaddr("ethaddr", priv->mac);

	if (!priv->hw_ready) {
		ret = t60g_hw_init();
		if (ret)
			return ret;
		priv->hw_ready = true;
		t60g_pp_write_mac(priv->mac);
	}

	priv->started = true;
	for (ret = 0; ret < 150; ret++) {
		t60g_sync_links(priv, false);
		if (priv->active_mask)
			break;
		mdelay(100);
	}
	t60g_sync_links(priv, true);
	if (!priv->active_mask) {
		printf("t60g_eth: no PHY link\n");
		return -ENETDOWN;
	}
	printf("t60g_eth: active mask=0x%x tx_port=lan%u\n",
	       priv->active_mask, priv->tx_port + 1);
	return 0;
}

static void t60g_eth_stop(struct udevice *dev)
{
	struct t60g_eth_priv *priv = dev_get_priv(dev);

	priv->started = false;
}

static int t60g_eth_send(struct udevice *dev, void *packet, int length)
{
	struct t60g_eth_priv *priv = dev_get_priv(dev);
	const u8 *pkt = packet;
	u32 idx, maxlen, ctrl, c2;
	ulong buf, desc;
	int bp;

	if (!priv->hw_ready)
		return -ENODEV;
	if (length < 1 || length > T60G_MAX_FRAME)
		return -EINVAL;
	if (!priv->active_mask) {
		t60g_sync_links(priv, false);
		if (!priv->active_mask)
			return -ENETDOWN;
	}
	c2 = t60g_pp_rd(0x18068) & 0xffff;
	if (c2)
		priv->tx_pending = priv->tx_pending >= c2 ?
			priv->tx_pending - c2 : 0;
	if (priv->tx_pending > 0x1ff) {
		mdelay(1);
		c2 = t60g_pp_rd(0x18068) & 0xffff;
		if (c2)
			priv->tx_pending = priv->tx_pending >= c2 ?
				priv->tx_pending - c2 : 0;
		if (priv->tx_pending > 0x1ff)
			return -EBUSY;
	}

	bp = t60g_bmu_alloc_bp(T60G_TX_MIN_FREE);
	if (bp < 0 || bp > 0x2fff)
		return -ENOSPC;
	idx = (u32)bp;
	buf = T60G_POOL_BASE + ((ulong)idx << 11);
	memcpy((void *)(buf + 0x10), pkt, length);
	maxlen = length < 64 ? 64 : (u32)length;
	if (length < 64)
		memset((void *)(buf + 0x10 + length), 0, 64 - length);
	t60g_dcache_flush(buf, maxlen + 0x10);

	desc = T60G_TX_RING_BASE +
	       ((priv->tx_prod & (T60G_TX_DESC_COUNT - 1)) * T60G_TX_DESC_SIZE);
	writel(0x00008000U, (void __iomem *)desc);
	writel(0xa0000000U, (void __iomem *)(desc + 4));
	writel(idx << 16, (void __iomem *)(desc + 8));
	ctrl = (((u32)priv->tx_port + 1) << 2) |
	       ((maxlen & 0x3fff) << 15) | 0x20012001U;
	writel(ctrl, (void __iomem *)(desc + 12));
	writel(1, (void __iomem *)(desc + 16));
	writel(0, (void __iomem *)(desc + 20));
	writel(4, (void __iomem *)(desc + 24));
	writel(0, (void __iomem *)(desc + 28));
	t60g_dcache_flush(desc, T60G_TX_DESC_SIZE);
	t60g_barrier();
	priv->tx_prod++;
	priv->tx_pending++;
	t60g_pp_wr(0x18064, 1);
	if (priv->tx_prod == 1)
		printf("t60g_eth: tx#0 bp=%d idx=%u ctrl=%08x\n",
		       bp, idx, ctrl);
	return 0;
}

static int t60g_eth_recv(struct udevice *dev, int flags, uchar **packetp)
{
	struct t60g_eth_priv *priv = dev_get_priv(dev);
	u32 tries;

	(void)flags;
	if (!priv->hw_ready)
		return -ENODEV;

	for (tries = 0; tries < 32; tries++) {
		u32 tail = priv->rxq_tail & (T60G_RX_DESC_PER_Q - 1);
		ulong desc = T60G_RX_RING_BASE + (ulong)tail * 16UL;
		u32 w0, w1, w2, w3, bp, len, flag, idx, size_limit;
		ulong base;

		if (!(t60g_pp_rd(0x18100) & 0xffff))
			return -EAGAIN;

		t60g_dcache_inv(desc, 16);
		w0 = readl((void __iomem *)desc);
		w1 = readl((void __iomem *)(desc + 4));
		w2 = readl((void __iomem *)(desc + 8));
		w3 = readl((void __iomem *)(desc + 12));

		/* Observe: T60G hw sets w0 bit2 on completed RX descriptors. */
		if (!((w0 & 4) || (w2 & 2))) {
			u32 k;
			bool found = false;

			/*
			 * Firmware may leave the PP RX queue producer/consumer
			 * index at a stale (non-zero) position relative to our
			 * cleared ring. Locate the first valid descriptor and
			 * resync rxq_tail to it.
			 */
			for (k = 0; k < T60G_RX_DESC_PER_Q; k++) {
				ulong d = T60G_RX_RING_BASE + (ulong)k * 16UL;
				u32 a = readl((void __iomem *)d);
				u32 c = readl((void __iomem *)(d + 8));

				if ((a & 4) || (c & 2)) {
					tail = k;
					priv->rxq_tail = k;
					desc = d;
					t60g_dcache_inv(desc, 16);
					w0 = a;
					w1 = readl((void __iomem *)(desc + 4));
					w2 = c;
					w3 = readl((void __iomem *)(desc + 12));
					found = true;
					break;
				}
			}
			if (!found) {
				if (!g_recv_checked) {
					g_recv_checked = true;
					printf("t60g_eth: recv#0 tail=%u w0=%08x w2=%08x (no valid, q0=%08x)\n",
					       tail, w0, w2, t60g_pp_rd(0x18100));
				}
				return -EAGAIN;
			}
		}

		priv->rxq_tail = (tail + 1) & (T60G_RX_DESC_PER_Q - 1);
		bp = (w2 >> 2) & 0xffff;
		len = w2 >> 18;
		flag = (w3 >> 30) & 1;
		size_limit = flag ? 0x200 : 0x3000;
		if (size_limit <= bp) {
			t60g_pp_release_rx_desc(0, 1, 1);
			continue;
		}
		idx = bp + (flag ? 0x3000 : 0);
		base = T60G_POOL_BASE + ((ulong)idx << 11);
		if (!(w1 & 4) && !(w3 & 1) && len > 0 && len <= 0x7e0) {
			t60g_dcache_inv(base, len + 0x10);
			memcpy(t60g_rx_copy, (void *)(base + 0x10), len);
			t60g_bmu_free_bp(bp, flag);
			t60g_pp_release_rx_desc(0, 1, 1);
			if (!g_rx_seen) {
				g_rx_seen = true;
				printf("t60g_eth: rx#0 tail=%u len=%u w1=%08x w3=%08x\n",
				       tail, len, w1, w3);
			}
			*packetp = t60g_rx_copy;
			return (int)len;
		}
		t60g_bmu_free_bp(bp, flag);
		t60g_pp_release_rx_desc(0, 1, 1);
		(void)w0;
	}
	return -EAGAIN;
}

static int t60g_eth_free_pkt(struct udevice *dev, uchar *packet, int length)
{
	(void)dev;
	(void)packet;
	(void)length;
	return 0;
}

static int t60g_eth_probe(struct udevice *dev)
{
	struct t60g_eth_priv *priv = dev_get_priv(dev);

	memset(priv, 0, sizeof(*priv));
	g_eth_priv = priv;
	t60g_mdio_init();
	return 0;
}

static const struct eth_ops t60g_eth_ops = {
	.start = t60g_eth_start,
	.stop = t60g_eth_stop,
	.send = t60g_eth_send,
	.recv = t60g_eth_recv,
	.free_pkt = t60g_eth_free_pkt,
};

static const struct udevice_id t60g_eth_ids[] = {
	{ .compatible = "zte,zx279131-eth" },
	{ }
};

static int do_t60gnet(struct cmd_tbl *cmdtp, int flag, int argc,
		      char *const argv[])
{
	printf("PP: 10000=%08x 10014=%08x 10080=%08x 100dc=%08x\n",
	       t60g_pp_rd(0x10000), t60g_pp_rd(0x10014),
	       t60g_pp_rd(0x10080), t60g_pp_rd(0x100dc));
	printf("PP: 18058=%08x 18064=%08x 18068=%08x 18100=%08x\n",
	       t60g_pp_rd(0x18058), t60g_pp_rd(0x18064),
	       t60g_pp_rd(0x18068), t60g_pp_rd(0x18100));
	printf("PP: c064=%08x c068=%08x 4048=%08x 408c=%08x\n",
	       t60g_pp_rd(0xc064), t60g_pp_rd(0xc068),
	       t60g_pp_rd(0x4048), t60g_pp_rd(0x408c));
	printf("PP: e8=%08x ec=%08x f0=%08x f4=%08x f8=%08x fc=%08x\n",
	       t60g_pp_rd(0xe8), t60g_pp_rd(0xec), t60g_pp_rd(0xf0),
	       t60g_pp_rd(0xf4), t60g_pp_rd(0xf8), t60g_pp_rd(0xfc));
	printf("SW: 230=%08x 1c004=%08x 1c1c0=%08x 1c3c0=%08x\n",
	       t60g_sw_rd(0x230), t60g_sw_rd(0x1c004),
	       t60g_sw_rd(0x1c1c0), t60g_sw_rd(0x1c3c0));
	printf("SW: 1c3c4=%08x 1c3c8=%08x 1c3cc=%08x 1c3d0=%08x\n",
	       t60g_sw_rd(0x1c3c4), t60g_sw_rd(0x1c3c8),
	       t60g_sw_rd(0x1c3cc), t60g_sw_rd(0x1c3d0));
	if (g_eth_priv)
		printf("priv: hw=%u mask=%x txport=%u prod=%u pend=%u rxtail=%u\n",
		       g_eth_priv->hw_ready ? 1U : 0U,
		       g_eth_priv->active_mask, g_eth_priv->tx_port,
		       g_eth_priv->tx_prod, g_eth_priv->tx_pending,
		       g_eth_priv->rxq_tail);
	{
		u32 k, found = 0, q;

		printf("RXQ: ");
		for (q = 0; q < 8; q++)
			printf("q%u=%08x ", q, t60g_pp_rd(0x18100 + q * 4));
		printf("\n");
		t60g_dcache_inv(T60G_RINGS_BASE, 0x100000);
		for (k = 0; k < 65536; k++) {
			u32 *d = (u32 *)(T60G_RINGS_BASE + (ulong)k * 16);

			if (!(d[0] | d[1] | d[2] | d[3]))
				continue;
			printf("rxd[%u]: %08x %08x %08x %08x\n", k,
			       d[0], d[1], d[2], d[3]);
			if (++found >= 6)
				break;
		}
		if (!found)
			printf("RX: no non-zero descriptor in full 1M rings\n");
	}
	return 0;
}

U_BOOT_CMD(t60gnet, 1, 0, do_t60gnet,
	   "dump T60G PP/SW Ethernet state", "");

U_BOOT_DRIVER(zte_zx279131_eth) = {
	.name = "zte_zx279131_eth",
	.id = UCLASS_ETH,
	.of_match = t60g_eth_ids,
	.probe = t60g_eth_probe,
	.priv_auto = sizeof(struct t60g_eth_priv),
	.ops = &t60g_eth_ops,
};
