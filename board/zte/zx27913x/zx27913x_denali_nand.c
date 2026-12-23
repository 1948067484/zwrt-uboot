// SPDX-License-Identifier: GPL-2.0+
/*
 * ZTE ZX279133 Bare-Metal Denali Parallel NAND PIO Driver (Auto-Aligned with SPI-NAND)
 *
 * Strictly preserves BL1/Stage-1 BCH ECC configuration (4-bit vs 8-bit per 512B)
 * via pre-touch hardware register snapshot + boot_ctrl@0x10e10170[21:20] strap fallback,
 * never guessing 8-bit ECC from 64B OOB size, and restores the snapped controller
 * state on Linux handoff so `zxic,zx-denali-nand` auto-aligns cleanly.
 */

#include <errno.h>
#include <stdio.h>
#include <asm/io.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include "zx27913x.h"

static inline u16 d_le16(const u8 *p)
{
	return (u16)p[0] | ((u16)p[1] << 8);
}

static inline u32 d_le32(const u8 *p)
{
	return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

#if !BOARD_IS_ZX279132

/* Denali register offsets (matching drivers/mtd/nand/raw/denali.h) */
#define DENALI_TRANSFER_SPARE_REG	0x010U
#define DENALI_RB_PIN_ENABLED		0x060U
#define DENALI_CHIP_ENABLE_DONT_CARE	0x0d0U
#define DENALI_ECC_ENABLE		0x0e0U
#define DENALI_GLOBAL_INT_ENABLE	0x0f0U
#define DENALI_PAGES_PER_BLOCK		0x150U
#define DENALI_DEVICE_MAIN_AREA_SIZE	0x170U
#define DENALI_DEVICE_SPARE_AREA_SIZE	0x180U
#define DENALI_TWO_ROW_ADDR_CYCLES	0x190U
#define DENALI_ECC_CORRECTION		0x1b0U
#define DENALI_SPARE_AREA_SKIP_BYTES	0x230U
#define DENALI_SPARE_AREA_MARKER	0x240U
#define DENALI_WRITE_PROTECT		0x280U
#define DENALI_FEATURES			0x3f0U
#define DENALI_INTR_STATUS(bank)	(0x410U + (bank) * 0x50U)
#define DENALI_INTR_EN(bank)		(0x420U + (bank) * 0x50U)
#define DENALI_ECC_COR_INFO(bank)	(0x650U + ((bank) / 2U) * 0x10U)
#define DENALI_ECC_COR_INFO_UNCOR	BIT(7)
#define DENALI_CFG_DATA_BLOCK_SIZE	0x6b0U
#define DENALI_CFG_LAST_DATA_BLOCK_SIZE	0x6c0U
#define DENALI_CFG_NUM_DATA_BLOCKS	0x6d0U
#define DENALI_DMA_ENABLE		0x700U

#define DENALI_FEATURES_INDEX_ADDR	BIT(11)

#define DENALI_INTR_ECC_UNCOR_ERR	BIT(0)
#define DENALI_INTR_PROGRAM_FAIL	BIT(4)
#define DENALI_INTR_ERASE_FAIL		BIT(5)
#define DENALI_INTR_PROGRAM_COMP	BIT(7)
#define DENALI_INTR_ERASE_COMP		BIT(8)
#define DENALI_INTR_INT_ACT		BIT(12)
#define DENALI_INTR_PAGE_XFER_INC	BIT(15)
#define DENALI_INTR_ERASED_PAGE		BIT(16)

#define DENALI_MAP01			(1U << 26)
#define DENALI_MAP10			(2U << 26)
#define DENALI_MAP11			(3U << 26)
#define DENALI_MAP11_CMD		(DENALI_MAP11 | 0U)
#define DENALI_MAP11_ADDR		(DENALI_MAP11 | 1U)
#define DENALI_MAP11_DATA		(DENALI_MAP11 | 2U)
#define DENALI_ERASE_OP			0x01U

#define NAND_CMD_READ0			0x00U
#define NAND_CMD_READSTART		0x30U
#define NAND_CMD_STATUS			0x70U
#define NAND_CMD_SEQIN			0x80U
#define NAND_CMD_PAGEPROG		0x10U
#define NAND_CMD_READID			0x90U
#define NAND_CMD_PARAM			0xecU

struct zx_denali_hw_snap {
	bool valid;
	bool index_addr;
	bool two_row_cycles;
	u32  ecc_en;
	u32  ecc_corr;
	u32  cfg_step;
	u32  cfg_last_step;
	u32  cfg_nblocks;
	u32  main_sz;
	u32  spare_sz;
	u32  ppb;
	u32  oob_skip;
	u32  oob_marker;
	u8   ecc_bits;
	u8   id5[5];
	const char *ecc_src;
};

static struct zx_denali_hw_snap g_denali;

static inline u32 d_rd(u32 reg)
{
	return readl((void __iomem *)(ZX_DENALI_REG_BASE + reg));
}

static inline void d_wr(u32 reg, u32 val)
{
	writel(val, (void __iomem *)(ZX_DENALI_REG_BASE + reg));
}

static inline u32 d_host_rd(u32 addr)
{
	if (g_denali.index_addr) {
		writel(addr, (void __iomem *)(ZX_DENALI_DATA_BASE + 0x00U));
		return readl((void __iomem *)(ZX_DENALI_DATA_BASE + 0x10U));
	}
	return readl((void __iomem *)(ZX_DENALI_DATA_BASE + addr));
}

static inline void d_host_wr(u32 addr, u32 val)
{
	if (g_denali.index_addr) {
		writel(addr, (void __iomem *)(ZX_DENALI_DATA_BASE + 0x00U));
		writel(val, (void __iomem *)(ZX_DENALI_DATA_BASE + 0x10U));
		return;
	}
	writel(val, (void __iomem *)(ZX_DENALI_DATA_BASE + addr));
}

static void d_irq_clear_all(void)
{
	u32 b;

	for (b = 0; b < 4U; b++)
		d_wr(DENALI_INTR_STATUS(b), 0xffffffffU);
}

static void d_irq_disable_all(void)
{
	u32 b;

	d_wr(DENALI_GLOBAL_INT_ENABLE, 0);
	for (b = 0; b < 4U; b++) {
		d_wr(DENALI_INTR_EN(b), 0);
		d_wr(DENALI_INTR_STATUS(b), 0xffffffffU);
	}
}

static u32 d_wait_irq(u32 mask, int timeout_us)
{
	u32 acc = 0;

	while (timeout_us-- > 0) {
		u32 st = d_rd(DENALI_INTR_STATUS(0));

		if (st) {
			d_wr(DENALI_INTR_STATUS(0), st);
			acc |= st;
			if (acc & mask)
				return acc;
		}
		udelay(1);
	}
	return acc;
}

static void d_restore_hw_cfg(void)
{
	d_wr(DENALI_DMA_ENABLE, 0);
	d_wr(DENALI_TRANSFER_SPARE_REG, 0);
	d_wr(DENALI_RB_PIN_ENABLED, 1U);
	d_wr(DENALI_CHIP_ENABLE_DONT_CARE, 1U);
	d_wr(DENALI_WRITE_PROTECT, 1);
	d_wr(DENALI_DEVICE_MAIN_AREA_SIZE, g_denali.main_sz);
	d_wr(DENALI_DEVICE_SPARE_AREA_SIZE, g_denali.spare_sz);
	d_wr(DENALI_PAGES_PER_BLOCK, g_denali.ppb);
	d_wr(DENALI_TWO_ROW_ADDR_CYCLES, g_denali.two_row_cycles ? 1U : 0U);
	d_wr(DENALI_SPARE_AREA_SKIP_BYTES, g_denali.oob_skip);
	d_wr(DENALI_SPARE_AREA_MARKER, g_denali.oob_marker);
	d_wr(DENALI_CFG_DATA_BLOCK_SIZE, g_denali.cfg_step);
	d_wr(DENALI_CFG_LAST_DATA_BLOCK_SIZE, g_denali.cfg_last_step);
	d_wr(DENALI_CFG_NUM_DATA_BLOCKS, g_denali.cfg_nblocks);
	d_wr(DENALI_ECC_CORRECTION, g_denali.ecc_corr);
	d_wr(DENALI_ECC_ENABLE, g_denali.ecc_en ? g_denali.ecc_en : 1U);
	/* Separate AXI port barrier before subsequent MAP01/MAP11 data-port traffic */
	(void)d_rd(DENALI_ECC_ENABLE);
	dsb();
}

static bool d_wait_rdy_map11(int timeout_us, bool *used_status_out)
{
	u32 st;

	if (used_status_out)
		*used_status_out = false;
	if (d_wait_irq(DENALI_INTR_INT_ACT, timeout_us) & DENALI_INTR_INT_ACT)
		return true;
	/* Fallback: poll NAND status bit 6 (RDY) in case INT_ACT already fired */
	if (used_status_out)
		*used_status_out = true;
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_STATUS);
	st = d_host_rd(DENALI_MAP11_DATA) & 0xffU;
	return !!(st & BIT(6));
}

static void d_send_addr_col_row(u32 col, u32 page)
{
	d_host_wr(DENALI_MAP11_ADDR, col & 0xffU);
	d_host_wr(DENALI_MAP11_ADDR, (col >> 8) & 0xffU);
	d_host_wr(DENALI_MAP11_ADDR, page & 0xffU);
	d_host_wr(DENALI_MAP11_ADDR, (page >> 8) & 0xffU);
	if (!g_denali.two_row_cycles)
		d_host_wr(DENALI_MAP11_ADDR, (page >> 16) & 0xffU);
}

static int d_read_oob_map11(u32 page, u32 col, u8 *buf, u32 len)
{
	bool used_status = false;
	u32 i;

	d_irq_clear_all();
	(void)d_rd(DENALI_INTR_STATUS(0));
	dsb();
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READ0);
	d_send_addr_col_row(col, page);
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READSTART);
	if (!d_wait_rdy_map11(20000, &used_status))
		return -ETIMEDOUT;
	/* ONLY re-issue CMD 0x00 if CMD 0x70 status fallback actually ran; sending
	 * CMD 0x00 right after READSTART puts Kioxia/Toshiba NAND into a pending
	 * address state and corrupts both OOB bytes and the following MAP01 read.
	 */
	if (used_status)
		d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READ0);
	for (i = 0; i < len; i++)
		buf[i] = (u8)(d_host_rd(DENALI_MAP11_DATA) & 0xffU);
	return 0;
}

static const char *d_lookup_mfr(u8 mfr)
{
	switch (mfr) {
	case 0x0b: return "XTX Parallel NAND";
	case 0xef: return "Winbond Parallel NAND";
	case 0xc8: return "GigaDevice Parallel NAND";
	case 0xc2: return "Macronix Parallel NAND";
	case 0x2c: return "Micron Parallel NAND";
	case 0x98: return "Kioxia/Toshiba Parallel NAND";
	case 0x92: return "ESMT Parallel NAND";
	case 0xec: return "Samsung Parallel NAND";
	case 0xad: return "SK Hynix Parallel NAND";
	case 0x01: return "Spansion Parallel NAND";
	default:   return "Denali Parallel NAND";
	}
}

static u32 d_decode_density_mib(u8 dev_id)
{
	switch (dev_id) {
	case 0xf1: case 0xa1: case 0xb1: case 0xc1:
		return 128U;
	case 0xda: case 0xaa: case 0xba: case 0xca:
		return 256U;
	case 0xdc: case 0xac: case 0xbc: case 0xcc:
		return 512U;
	default:
		return 256U;
	}
}

static bool d_probe_onfi_geom(u32 *size_mib_out, u32 *oob_out)
{
	bool used_status = false;
	u8 sig[4], param[128];
	u32 i, page_sz, ppb, blks_per_lun, luns;
	u16 oob_sz;
	u64 total_bytes;

	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READID);
	d_host_wr(DENALI_MAP11_ADDR, 0x20U);
	for (i = 0; i < 4U; i++)
		sig[i] = (u8)(d_host_rd(DENALI_MAP11_DATA) & 0xffU);
	if (memcmp(sig, "ONFI", 4))
		return false;

	d_irq_clear_all();
	(void)d_rd(DENALI_INTR_STATUS(0));
	dsb();
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_PARAM);
	d_host_wr(DENALI_MAP11_ADDR, 0x00U);
	if (!d_wait_rdy_map11(20000, &used_status))
		return false;
	if (used_status)
		d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READ0);
	for (i = 0; i < sizeof(param); i++)
		param[i] = (u8)(d_host_rd(DENALI_MAP11_DATA) & 0xffU);
	if (memcmp(param, "ONFI", 4))
		return false;

	page_sz      = d_le32(param + 80);
	oob_sz       = d_le16(param + 84);
	ppb          = d_le32(param + 92);
	blks_per_lun = d_le32(param + 96);
	luns         = param[100];
	if (page_sz != SPINAND_PAGE_SIZE || ppb != SPINAND_PAGES_PER_BLK ||
	    !blks_per_lun || !luns || luns > 8U)
		return false;

	total_bytes = (u64)page_sz * (u64)ppb * (u64)blks_per_lun * (u64)luns;
	if (total_bytes < (128ULL << 20) || total_bytes > (512ULL << 20))
		return false;
	if (size_mib_out)
		*size_mib_out = (u32)(total_bytes >> 20);
	if (oob_out && oob_sz >= 32U && oob_sz <= 1024U)
		*oob_out = oob_sz;
	return true;
}

int zx_denali_init(struct zx_spinand_info *info, u32 boot_ctrl)
{
	u32 raw_ecc_en, raw_ecc_corr, raw_step, raw_skip;
	u32 snap_str, snap_eth, features, i;
	u32 onfi_mib = 0, onfi_oob = 0;

	memset(&g_denali, 0, sizeof(g_denali));

	/*
	 * Snapshot Stage-1/BL1 Denali hardware registers BEFORE any modification.
	 * Never guess 8-bit ECC from 64B OOB; trust Stage-1 snapshot first,
	 * then boot_ctrl@0x10e10170[21:20] strap (0=4-bit, 1=8-bit).
	 */
	features               = d_rd(DENALI_FEATURES);
	g_denali.index_addr    = !!(features & DENALI_FEATURES_INDEX_ADDR);
	g_denali.ecc_en        = d_rd(DENALI_ECC_ENABLE);
	g_denali.ecc_corr      = d_rd(DENALI_ECC_CORRECTION);
	g_denali.cfg_step      = d_rd(DENALI_CFG_DATA_BLOCK_SIZE);
	g_denali.cfg_last_step = d_rd(DENALI_CFG_LAST_DATA_BLOCK_SIZE);
	g_denali.cfg_nblocks   = d_rd(DENALI_CFG_NUM_DATA_BLOCKS);
	g_denali.main_sz       = d_rd(DENALI_DEVICE_MAIN_AREA_SIZE) & 0xffffU;
	g_denali.spare_sz      = d_rd(DENALI_DEVICE_SPARE_AREA_SIZE) & 0xffffU;
	g_denali.ppb           = d_rd(DENALI_PAGES_PER_BLOCK) & 0xffffU;
	g_denali.two_row_cycles = !!(d_rd(DENALI_TWO_ROW_ADDR_CYCLES) & 1U);
	g_denali.oob_skip      = d_rd(DENALI_SPARE_AREA_SKIP_BYTES) & 0x3fU;
	g_denali.oob_marker    = d_rd(DENALI_SPARE_AREA_MARKER) & 0xffffU;
	raw_ecc_en   = g_denali.ecc_en;
	raw_ecc_corr = g_denali.ecc_corr;
	raw_step     = g_denali.cfg_step;
	raw_skip     = g_denali.oob_skip;

	snap_str = g_denali.ecc_corr & 0x1fU;
	snap_eth = (g_denali.ecc_corr >> 16) & 0xffffU;
	if ((g_denali.ecc_en & 1U) && (snap_str == 4U || snap_str == 8U)) {
		g_denali.ecc_bits = (u8)snap_str;
		g_denali.ecc_src  = (snap_eth == 1U && g_denali.cfg_step == 512U) ?
				    "hw-snap" : "hw-ecc";
	} else {
		u32 strap_ecc = (boot_ctrl >> 20) & 0x3U;

		g_denali.ecc_bits = (strap_ecc == 1U) ? 8U : 4U;
		g_denali.ecc_src  = "strap";
	}
	g_denali.ecc_en        = 1U;
	g_denali.ecc_corr      = (1U << 16) | g_denali.ecc_bits;
	g_denali.cfg_step      = 512U;
	g_denali.cfg_last_step = 512U;
	g_denali.cfg_nblocks   = SPINAND_PAGE_SIZE / 512U;

	if (g_denali.main_sz != SPINAND_PAGE_SIZE)
		g_denali.main_sz = SPINAND_PAGE_SIZE;
	if (g_denali.spare_sz < 32U || g_denali.spare_sz > 1024U)
		g_denali.spare_sz = 64U;
	if (g_denali.ppb != SPINAND_PAGES_PER_BLK)
		g_denali.ppb = SPINAND_PAGES_PER_BLK;
	if (!g_denali.oob_skip)
		g_denali.oob_skip = 2U;
	if (!g_denali.oob_marker)
		g_denali.oob_marker = 0xffffU;
	if (!g_denali.cfg_last_step)
		g_denali.cfg_last_step = g_denali.cfg_step;
	if (!g_denali.cfg_nblocks)
		g_denali.cfg_nblocks = SPINAND_PAGE_SIZE / 512U;

	d_irq_disable_all();
	d_restore_hw_cfg();

	/* Read 5-byte parallel NAND JEDEC ID via MAP11 */
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_READID);
	d_host_wr(DENALI_MAP11_ADDR, 0x00U);
	for (i = 0; i < 5U; i++)
		g_denali.id5[i] = (u8)(d_host_rd(DENALI_MAP11_DATA) & 0xffU);

	info->is_denali       = true;
	info->denali_ecc_bits = g_denali.ecc_bits;
	info->boot_ctrl       = boot_ctrl;
	info->spifc_ver       = features;
	info->spifc_timing    = g_denali.ecc_corr;
	info->id[0]           = g_denali.id5[0];
	info->id[1]           = g_denali.id5[1];
	info->id[2]           = g_denali.id5[2];
	info->model           = d_lookup_mfr(g_denali.id5[0]);
	info->planes          = 1U;
	info->ecc_mode        = g_denali.ecc_bits;
	info->flags           = 0U;

	if (d_probe_onfi_geom(&onfi_mib, &onfi_oob)) {
		info->size_mib = onfi_mib;
		/* Keep Stage-1 snapped OOB size if valid, else adopt ONFI OOB */
		info->oob_size = (g_denali.spare_sz >= 32U) ? g_denali.spare_sz : onfi_oob;
	} else {
		info->size_mib = d_decode_density_mib(g_denali.id5[1]);
		info->oob_size = g_denali.spare_sz;
	}

	g_denali.valid = true;
	d_restore_hw_cfg();
	d_irq_clear_all();
	printf("zwrt_nand: Denali strap=0x%08x idx=%u ecc=%u-bit/512B (%s raw=%x/%x/%u/%u) main=%u spare=%u id=%02x:%02x:%02x:%02x:%02x\n",
	       boot_ctrl, g_denali.index_addr ? 1U : 0U, g_denali.ecc_bits,
	       g_denali.ecc_src, raw_ecc_en, raw_ecc_corr, raw_step, raw_skip,
	       g_denali.main_sz, g_denali.spare_sz,
	       g_denali.id5[0], g_denali.id5[1], g_denali.id5[2],
	       g_denali.id5[3], g_denali.id5[4]);
	return 0;
}

void zx_denali_read_jedec4(u8 id_addr0[4], u8 id_dummy[4])
{
	memcpy(id_addr0, g_denali.id5, 4);
	memcpy(id_dummy, g_denali.id5 + 1, 4);
}

void zx_denali_quiesce_for_linux(void)
{
	if (!g_denali.valid)
		return;
	/* Restore exact Stage-1 ECC/geometry so Linux zxic,zx-denali-nand snapshots cleanly */
	d_restore_hw_cfg();
	d_irq_disable_all();
}

static bool d_check_erased_page(u32 page, u32 *page32)
{
	u32 max_flips = g_denali.ecc_bits ? g_denali.ecc_bits : 8U;
	u32 zero_bits = 0, i, oob_len;
	u8 oob[256];

	for (i = 0; i < SPINAND_PAGE_SIZE / 4U; i++) {
		if (page32[i] != 0xffffffffU) {
			zero_bits += (u32)__builtin_popcount(~page32[i]);
			if (zero_bits > max_flips)
				return false;
		}
	}
	oob_len = min_t(u32, g_denali.spare_sz, (u32)sizeof(oob));
	if (oob_len) {
		if (d_read_oob_map11(page, SPINAND_PAGE_SIZE, oob, oob_len) != 0)
			return false;
		for (i = 0; i < oob_len; i++) {
			if (oob[i] != 0xffU) {
				zero_bits += (u32)__builtin_popcount((u32)(~oob[i] & 0xffU));
				if (zero_bits > max_flips)
					return false;
			}
		}
	}
	memset(page32, 0xff, SPINAND_PAGE_SIZE);
	return true;
}

noinline int zx_denali_read_page_raw(u32 page, u8 *buf, u32 col, u32 len, u8 *ecc_level_out)
{
	u32 max_sz = SPINAND_PAGE_SIZE + g_denali.spare_sz;
	u8 ecc = 0;

	if (!g_denali.valid)
		return -ENODEV;
	if (col > max_sz || len > max_sz - col)
		return -EINVAL;
	if (!len) {
		if (ecc_level_out)
			*ecc_level_out = 0;
		return 0;
	}

	/* Pure OOB read (BBM / tail-BBT check): use direct MAP11 READ0/READSTART */
	if (col >= SPINAND_PAGE_SIZE) {
		if (ecc_level_out)
			*ecc_level_out = 0;
		return d_read_oob_map11(page, col, buf, len);
	}

	/* Main area read via MAP01 PIO with hardware BCH ECC enabled */
	{
		u32 page32[SPINAND_PAGE_SIZE / 4U];
		u32 addr = DENALI_MAP01 | page;
		u32 irq, i;
		u32 main_len = min_t(u32, len, SPINAND_PAGE_SIZE - col);

		d_wr(DENALI_ECC_ENABLE, 1U);
		d_wr(DENALI_TRANSFER_SPARE_REG, 0U);
		d_wr(DENALI_DMA_ENABLE, 0U);
		d_irq_clear_all();
		/* Denali register & data interfaces sit on separate AXI ports (denali.c:696) */
		(void)d_rd(DENALI_DMA_ENABLE);
		dsb();

		for (i = 0; i < ARRAY_SIZE(page32); i++)
			page32[i] = d_host_rd(addr);

		irq = d_wait_irq(DENALI_INTR_PAGE_XFER_INC, 100000);
		if (!(irq & DENALI_INTR_PAGE_XFER_INC))
			return -EIO;

		if (irq & DENALI_INTR_ERASED_PAGE) {
			memset(page32, 0xff, sizeof(page32));
			ecc = 0;
		} else if ((irq & DENALI_INTR_ECC_UNCOR_ERR) ||
			   (d_rd(DENALI_ECC_COR_INFO(0)) & DENALI_ECC_COR_INFO_UNCOR)) {
			/* ZX279133 Denali raises ECC_UNCOR_ERR on erased 0xFF pages without
			 * setting INTR_ERASED_PAGE; verify main+OOB like Linux denali_check_erased_page().
			 */
			ecc = d_check_erased_page(page, page32) ? 0 : 2;
		}
		memcpy(buf, ((const u8 *)page32) + col, main_len);

		if (len > main_len) {
			int ret = d_read_oob_map11(page, SPINAND_PAGE_SIZE,
						   buf + main_len, len - main_len);
			if (ret)
				return ret;
		}
	}

	if (ecc_level_out)
		*ecc_level_out = ecc;
	return 0;
}

noinline int zx_denali_write_page_raw(u32 page, const u8 *buf)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)page; (void)buf;
	return -EROFS;
#else
	u32 addr = DENALI_MAP01 | page;
	u32 irq, i;

	if (!g_denali.valid)
		return -ENODEV;
	if (!zx_nand_page_is_fenced_writable(page))
		return -EROFS;

	d_wr(DENALI_WRITE_PROTECT, 1U);
	d_wr(DENALI_ECC_ENABLE, 1U);
	d_wr(DENALI_TRANSFER_SPARE_REG, 0U);
	d_wr(DENALI_DMA_ENABLE, 0U);
	d_irq_clear_all();
	(void)d_rd(DENALI_DMA_ENABLE);
	dsb();

	for (i = 0; i < SPINAND_PAGE_SIZE / 4U; i++)
		d_host_wr(addr, d_le32(buf + i * 4U));

	irq = d_wait_irq(DENALI_INTR_PROGRAM_COMP | DENALI_INTR_PROGRAM_FAIL, 100000);
	if (!(irq & DENALI_INTR_PROGRAM_COMP) || (irq & DENALI_INTR_PROGRAM_FAIL))
		return -EIO;
	return 0;
#endif
}

noinline int zx_denali_erase_block_raw(u32 blk)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)blk;
	return -EROFS;
#else
	u32 page = blk * SPINAND_PAGES_PER_BLK;
	u32 irq;

	if (!g_denali.valid)
		return -ENODEV;
	if (!zx_nand_page_is_fenced_writable(page))
		return -EROFS;

	d_wr(DENALI_WRITE_PROTECT, 1U);
	d_wr(DENALI_DMA_ENABLE, 0U);
	d_irq_clear_all();
	(void)d_rd(DENALI_DMA_ENABLE);
	dsb();
	d_host_wr(DENALI_MAP10 | page, DENALI_ERASE_OP);

	irq = d_wait_irq(DENALI_INTR_ERASE_COMP | DENALI_INTR_ERASE_FAIL, 200000);
	if (!(irq & DENALI_INTR_ERASE_COMP) || (irq & DENALI_INTR_ERASE_FAIL))
		return -EIO;
	return 0;
#endif
}

int zx_denali_mark_block_bad(u32 blk)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)blk;
	return -EROFS;
#else
	u32 page = blk * SPINAND_PAGES_PER_BLK;
	u8 st;

	if (!g_denali.valid)
		return -ENODEV;
	if (!zx_nand_page_is_fenced_writable(page))
		return -EROFS;

	d_wr(DENALI_WRITE_PROTECT, 1U);
	d_irq_clear_all();
	(void)d_rd(DENALI_WRITE_PROTECT);
	dsb();
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_SEQIN);
	d_send_addr_col_row(SPINAND_PAGE_SIZE, page);
	d_host_wr(DENALI_MAP11_DATA, 0x00U);
	d_host_wr(DENALI_MAP11_DATA, 0x00U);
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_PAGEPROG);
	if (!d_wait_rdy_map11(50000, NULL))
		return -ETIMEDOUT;
	d_host_wr(DENALI_MAP11_CMD, NAND_CMD_STATUS);
	st = (u8)(d_host_rd(DENALI_MAP11_DATA) & 0xffU);
	return (st & BIT(0)) ? -EIO : 0;
#endif
}

#endif /* !BOARD_IS_ZX279132 */
