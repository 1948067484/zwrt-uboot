/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * ZTE ZX279051 Multi-Gigabit (10/100/1000/2500BASE-T) C45/C22 PHY Support for U-Boot
 * Derived 1:1 from ZWRT 260-net-phy-zx279051.patch (Source C, drivers/net/phy/zx279051.c).
 */
#ifndef _ZX279051_PHY_H_
#define _ZX279051_PHY_H_

#define ZX279051_PHY_ID_VAL     0x84b9U
#define ZX279051_GE_STATUS_REG  26U
#define ZX279051_GE_LINK_BIT    BIT(6)

#define ZX279051_INIT_C22       0U
#define ZX279051_INIT_C45       1U

struct zx279051_init_write {
	u8  access;
	u8  devad;
	u16 reg;
	u16 val;
};

static const struct zx279051_init_write zx279051_fullmask_writes[] = {
	{ ZX279051_INIT_C22, 0x00, 0x0000, 0x0800 }, /*   1 */
	{ ZX279051_INIT_C45, 0x1f, 0x001a, 0x0019 }, /*   2 */
	{ ZX279051_INIT_C45, 0x1f, 0x8050, 0x007c }, /*   3 */
	{ ZX279051_INIT_C45, 0x1e, 0xb636, 0x00c1 }, /*   4 */
	{ ZX279051_INIT_C45, 0x1e, 0xb631, 0x0030 }, /*   5 */
	{ ZX279051_INIT_C45, 0x1e, 0xb636, 0x00d1 }, /*   6 */
	{ ZX279051_INIT_C45, 0x1e, 0xb633, 0x0010 }, /*   7 */
	{ ZX279051_INIT_C45, 0x1f, 0x8055, 0xcccd }, /*   8 */
	{ ZX279051_INIT_C45, 0x1f, 0x8054, 0x87f9 }, /*   9 */
	{ ZX279051_INIT_C45, 0x1f, 0x8053, 0x2b00 }, /*  10 */
	{ ZX279051_INIT_C45, 0x1f, 0x8051, 0x1294 }, /*  11 */
	{ ZX279051_INIT_C45, 0x1e, 0xb60f, 0x0000 }, /*  12 */
	{ ZX279051_INIT_C45, 0x1e, 0xb616, 0x0020 }, /*  13 */
	{ ZX279051_INIT_C45, 0x1e, 0xb60d, 0x003f }, /*  14 */
	{ ZX279051_INIT_C45, 0x1e, 0xb60e, 0x000f }, /*  15 */
	{ ZX279051_INIT_C45, 0x1e, 0xb610, 0x0007 }, /*  16 */
	{ ZX279051_INIT_C45, 0x1e, 0xb6d1, 0x0002 }, /*  17 */
	{ ZX279051_INIT_C45, 0x1e, 0xb6d0, 0x0003 }, /*  18 */
	{ ZX279051_INIT_C45, 0x1e, 0xb6ce, 0x0002 }, /*  19 */
	{ ZX279051_INIT_C45, 0x1e, 0xb6c9, 0x0007 }, /*  20 */
	{ ZX279051_INIT_C45, 0x1f, 0x0030, 0x0420 }, /*  21 */
	{ ZX279051_INIT_C45, 0x1f, 0x0031, 0x0188 }, /*  22 */
	{ ZX279051_INIT_C45, 0x1f, 0x8059, 0xe300 }, /*  23 */
	{ ZX279051_INIT_C45, 0x1e, 0xb644, 0x0001 }, /*  24 */
	{ ZX279051_INIT_C45, 0x1e, 0xb64c, 0x0001 }, /*  25 */
	{ ZX279051_INIT_C45, 0x1e, 0xb6cd, 0x0000 }, /*  26 */
	{ ZX279051_INIT_C45, 0x1e, 0xb407, 0x0032 }, /*  27 */
	{ ZX279051_INIT_C45, 0x1e, 0xb409, 0x0006 }, /*  28 */
	{ ZX279051_INIT_C45, 0x1e, 0xb408, 0x0006 }, /*  29 */
	{ ZX279051_INIT_C45, 0x1e, 0xb404, 0x0020 }, /*  30 */
	{ ZX279051_INIT_C45, 0x1e, 0x9c00, 0x003f }, /*  31 */
	{ ZX279051_INIT_C45, 0x1e, 0xb20e, 0x0000 }, /*  32 */
	{ ZX279051_INIT_C45, 0x1e, 0xb20a, 0x0000 }, /*  33 */
	{ ZX279051_INIT_C45, 0x1e, 0xba1b, 0x0000 }, /*  34 */
	{ ZX279051_INIT_C45, 0x07, 0x003e, 0x0000 }, /*  35 */
	{ ZX279051_INIT_C45, 0x07, 0x003c, 0x0000 }, /*  36 */
	{ ZX279051_INIT_C45, 0x07, 0x0020, 0x2081 }, /*  37 */
	{ ZX279051_INIT_C45, 0x07, 0x0018, 0x8000 }, /*  38 */
	{ ZX279051_INIT_C45, 0x07, 0x0010, 0x1de1 }, /*  39 */
	{ ZX279051_INIT_C22, 0x00, 0x0017, 0x2448 }, /*  40 */
	{ ZX279051_INIT_C22, 0x00, 0x0015, 0x0000 }, /*  41 */
	{ ZX279051_INIT_C45, 0x01, 0x8023, 0x012c }, /*  42 */
	{ ZX279051_INIT_C45, 0x01, 0x8003, 0x270f }, /*  43 */
	{ ZX279051_INIT_C45, 0x01, 0x800f, 0x0001 }, /*  44 */
	{ ZX279051_INIT_C45, 0x01, 0x8019, 0x1a0e }, /*  45 */
	{ ZX279051_INIT_C45, 0x1f, 0x80ae, 0x0145 }, /*  46 */
	{ ZX279051_INIT_C45, 0x01, 0x8029, 0x07d0 }, /*  47 */
	{ ZX279051_INIT_C45, 0x01, 0x801e, 0x00b4 }, /*  48 */
	{ ZX279051_INIT_C45, 0x01, 0x8025, 0xafc8 }, /*  49 */
	{ ZX279051_INIT_C45, 0x01, 0x8026, 0x0030 }, /*  50 */
	{ ZX279051_INIT_C45, 0x01, 0x802a, 0xafc8 }, /*  51 */
	{ ZX279051_INIT_C45, 0x01, 0x8024, 0x008c }, /*  52 */
	{ ZX279051_INIT_C45, 0x1f, 0x80b0, 0x0042 }, /*  53 */
	{ ZX279051_INIT_C45, 0x1f, 0x808c, 0x0049 }, /*  54 */
	{ ZX279051_INIT_C45, 0x1f, 0x80b1, 0x0040 }, /*  55 */
	{ ZX279051_INIT_C45, 0x1f, 0x80cc, 0x007f }, /*  56 */
	{ ZX279051_INIT_C45, 0x1e, 0xc002, 0x0000 }, /*  57 */
	{ ZX279051_INIT_C45, 0x1f, 0x8018, 0x0004 }, /*  58 */
	{ ZX279051_INIT_C45, 0x1f, 0x8007, 0x0001 }, /*  59 */
	{ ZX279051_INIT_C45, 0x1f, 0x8027, 0x0002 }, /*  60 */
	{ ZX279051_INIT_C45, 0x1f, 0x8028, 0x0002 }, /*  61 */
	{ ZX279051_INIT_C45, 0x1f, 0x802a, 0x0005 }, /*  62 */
	{ ZX279051_INIT_C45, 0x1f, 0x802b, 0x0005 }, /*  63 */
	{ ZX279051_INIT_C45, 0x1f, 0x802f, 0x0006 }, /*  64 */
	{ ZX279051_INIT_C45, 0x1f, 0x8030, 0x0008 }, /*  65 */
	{ ZX279051_INIT_C45, 0x1f, 0x8031, 0x0006 }, /*  66 */
	{ ZX279051_INIT_C45, 0x1f, 0x8032, 0x0006 }, /*  67 */
	{ ZX279051_INIT_C45, 0x1f, 0x8033, 0x0006 }, /*  68 */
	{ ZX279051_INIT_C45, 0x1f, 0x8034, 0x0008 }, /*  69 */
	{ ZX279051_INIT_C45, 0x1f, 0x8035, 0x0006 }, /*  70 */
	{ ZX279051_INIT_C45, 0x1f, 0x8036, 0x0006 }, /*  71 */
	{ ZX279051_INIT_C45, 0x1f, 0x8038, 0x0007 }, /*  72 */
	{ ZX279051_INIT_C45, 0x1f, 0x803a, 0x0008 }, /*  73 */
	{ ZX279051_INIT_C45, 0x1f, 0x8040, 0x00af }, /*  74 */
	{ ZX279051_INIT_C45, 0x1f, 0x8084, 0x00af }, /*  75 */
	{ ZX279051_INIT_C45, 0x1f, 0x808d, 0x0096 }, /*  76 */
	{ ZX279051_INIT_C45, 0x1f, 0x808e, 0x008c }, /*  77 */
	{ ZX279051_INIT_C45, 0x1f, 0x808f, 0x0082 }, /*  78 */
	{ ZX279051_INIT_C45, 0x1f, 0x8090, 0x0070 }, /*  79 */
	{ ZX279051_INIT_C45, 0x1f, 0x8091, 0x0064 }, /*  80 */
	{ ZX279051_INIT_C45, 0x1f, 0x8092, 0x0058 }, /*  81 */
	{ ZX279051_INIT_C45, 0x1f, 0x8093, 0x0052 }, /*  82 */
	{ ZX279051_INIT_C45, 0x1f, 0x8094, 0x004c }, /*  83 */
	{ ZX279051_INIT_C45, 0x1f, 0x8095, 0x0046 }, /*  84 */
	{ ZX279051_INIT_C45, 0x1f, 0x8096, 0x0040 }, /*  85 */
	{ ZX279051_INIT_C45, 0x1f, 0x8097, 0x003b }, /*  86 */
	{ ZX279051_INIT_C45, 0x1f, 0x8098, 0x0036 }, /*  87 */
	{ ZX279051_INIT_C45, 0x1f, 0x8099, 0x0032 }, /*  88 */
	{ ZX279051_INIT_C45, 0x1f, 0x809a, 0x002e }, /*  89 */
	{ ZX279051_INIT_C45, 0x1f, 0x809b, 0x002b }, /*  90 */
	{ ZX279051_INIT_C45, 0x1f, 0x809c, 0x0028 }, /*  91 */
	{ ZX279051_INIT_C45, 0x1f, 0x809d, 0x0024 }, /*  92 */
	{ ZX279051_INIT_C45, 0x1f, 0x809e, 0x0020 }, /*  93 */
	{ ZX279051_INIT_C45, 0x1f, 0x809f, 0x001c }, /*  94 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a0, 0x0019 }, /*  95 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a1, 0x0016 }, /*  96 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a2, 0x0013 }, /*  97 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a3, 0x0010 }, /*  98 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a4, 0x000d }, /*  99 */
	{ ZX279051_INIT_C45, 0x1f, 0x80a5, 0x000a }, /* 100 */
	{ ZX279051_INIT_C45, 0x03, 0x8042, 0x0004 }, /* 101 */
	{ ZX279051_INIT_C45, 0x03, 0x8046, 0x0002 }, /* 102 */
	{ ZX279051_INIT_C45, 0x1f, 0x0011, 0x00ec }, /* 103 */
	{ ZX279051_INIT_C45, 0x1f, 0x0012, 0x400c }, /* 104 */
	{ ZX279051_INIT_C45, 0x1f, 0x0013, 0x6002 }, /* 105 */
	{ ZX279051_INIT_C45, 0x1f, 0x0014, 0x0000 }, /* 106 */
	{ ZX279051_INIT_C45, 0x1f, 0x0015, 0x0001 }, /* 107 */
	{ ZX279051_INIT_C45, 0x1f, 0xd032, 0x0000 }, /* 108 */
	{ ZX279051_INIT_C45, 0x1f, 0xd034, 0x0000 }, /* 109 */
	{ ZX279051_INIT_C45, 0x1f, 0xd036, 0x0000 }, /* 110 */
	{ ZX279051_INIT_C45, 0x1f, 0x0029, 0x0001 }, /* 111 */
	{ ZX279051_INIT_C45, 0x1f, 0x001c, 0x0000 }, /* 112 */
	{ ZX279051_INIT_C45, 0x1f, 0x0011, 0x0054 }, /* 113 */
	{ ZX279051_INIT_C45, 0x1f, 0x0012, 0x0000 }, /* 114 */
	{ ZX279051_INIT_C45, 0x1f, 0x0013, 0x0400 }, /* 115 */
	{ ZX279051_INIT_C45, 0x1f, 0x0014, 0x0000 }, /* 116 */
	{ ZX279051_INIT_C45, 0x1f, 0x0015, 0x0001 }, /* 117 */
};

static const u32 zx279051_serdes_1g_words[49] = {
	0x00000004U, 0x000040a0U, 0x00008003U, 0x0c900000U,
	0x00000004U, 0x00150000U, 0x00000000U, 0x00000220U,
	0x80000000U, 0x00050000U, 0x00000010U, 0x00000421U,
	0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U,
	0x05a8d100U, 0x00000000U, 0x0104db2aU, 0x60002200U,
	0x00000603U, 0x00000400U, 0x00000080U, 0x00000000U,
	0x200554a8U, 0x3de49092U, 0x01000000U, 0xc0003700U,
	0xa9004000U, 0x10108000U, 0x000000daU, 0xf20000c8U,
	0x10371037U, 0x01000200U, 0x00020001U, 0x10000000U,
	0x0000201cU, 0x00000000U, 0x000000ffU, 0x55555500U,
	0x55555555U, 0x00555555U, 0x22000818U, 0x0000201cU,
	0x0000000cU, 0x01000000U, 0x00000080U, 0x00010000U,
	0x00000000U,
};

static noinline int zx279051_apb_write(u8 addr, u32 apb_addr, u32 value)
{
	if (zx_mdio_c45_write(addr, 0x1f, 18, (u16)(apb_addr >> 16)) ||
	    zx_mdio_c45_write(addr, 0x1f, 17, (u16)(apb_addr & 0xffffU)) ||
	    zx_mdio_c45_write(addr, 0x1f, 20, (u16)(value >> 16)) ||
	    zx_mdio_c45_write(addr, 0x1f, 19, (u16)(value & 0xffffU)))
		return -EIO;
	return zx_mdio_c45_write(addr, 0x1f, 21, 1);
}

static noinline int zx279051_apb_read(u8 addr, u32 apb_addr, u32 *val_out)
{
	int hi, lo;

	if (zx_mdio_c45_write(addr, 0x1f, 18, (u16)(apb_addr >> 16)) ||
	    zx_mdio_c45_write(addr, 0x1f, 17, (u16)(apb_addr & 0xffffU)) ||
	    zx_mdio_c45_write(addr, 0x1f, 21, 0))
		return -EIO;
	hi = zx_mdio_c45_read(addr, 0x1f, 23);
	lo = zx_mdio_c45_read(addr, 0x1f, 22);
	if (hi < 0 || lo < 0)
		return -EIO;
	*val_out = (((u32)hi & 0xffffU) << 16) | ((u32)lo & 0xffffU);
	return 0;
}

static bool zx279051_detect(u8 addr)
{
	int id_a = zx_mdio_c45_read(addr, 7, 0x0002);
	int id_b = zx_mdio_c45_read(addr, 7, 0x0002);

	return id_a == (int)ZX279051_PHY_ID_VAL && id_b == (int)ZX279051_PHY_ID_VAL;
}

static noinline int zx279051_init_hw(u8 addr)
{
	unsigned int i;
	int st, temp, cfc, an_adv, pma;

	/* If firmware/ROM already resolved live copper link, preserve without 370 ms reset */
	st = zx_mdio_c22_diag_read(addr, ZX279051_GE_STATUS_REG);
	if (st >= 0 && (st & ZX279051_GE_LINK_BIT))
		return 0;

	for (i = 0; i < ARRAY_SIZE(zx279051_fullmask_writes); i++) {
		const struct zx279051_init_write *w = &zx279051_fullmask_writes[i];
		int rc = (w->access == ZX279051_INIT_C22) ?
			 zx_mdio_c22_write_ext(addr, (u8)w->reg, w->val) :
			 zx_mdio_c45_write(addr, w->devad, w->reg, w->val);
		if (rc)
			return rc;
	}
	zx_wdt_pet_all();
	mdelay(200);
	zx_mdio_c22_write_ext(addr, 0x00, 0x0000);
	mdelay(100);
	zx_mdio_c22_write_ext(addr, 0x00, 0x0800);
	mdelay(20);
	zx_wdt_pet_all();

	/* Temperature calibration (zx279051_fullmask_temperature_adjust) */
	zx_mdio_c45_write(addr, 0x1e, 0xb62a, 0);
	zx_mdio_c22_write_ext(addr, 0x00, 0);
	zx_mdio_c45_write(addr, 0x1e, 0xb60f, 1);
	zx_mdio_c45_write(addr, 0x1e, 0xb62a, 1);
	mdelay(30);
	if (zx_mdio_c45_read(addr, 0x1e, 0xb626) == 5) {
		temp = zx_mdio_c45_read(addr, 0x1f, 0x002e);
		cfc  = zx_mdio_c45_read(addr, 0x1f, 0x805a);
		if (temp >= 0 && cfc >= 0) {
			unsigned int cfv = ((unsigned int)cfc >> 3) & 0x7fU;
			if (temp <= 0x6699)
				cfv += 6U;
			else if (temp <= 0x6f0a)
				cfv += 3U;
			else if (temp > 0x7350 && cfv > 0U)
				cfv -= 1U;
			zx_mdio_c45_write(addr, 0x1e, 0xb616, (u16)cfv);
			zx_mdio_c45_write(addr, 0x1e, 0xb60f, 0);
		}
	}

	an_adv = zx_mdio_c45_read(addr, 0x07, 0x0010);
	if (an_adv >= 0)
		zx_mdio_c45_write(addr, 0x07, 0x0010, (u16)(an_adv | 0x0c00U));
	zx_mdio_c22_write_ext(addr, 0x00, 0x0800);
	zx_mdio_c22_write_ext(addr, 21, 12);
	mdelay(20);
	/* Wake PHY (clear BMCR_PDOWN) and advertise 10/100/1000/2500 full autoneg */
	zx_mdio_c22_write_ext(addr, 0x00, 0x0100);
	pma = zx_mdio_c45_read(addr, 0x01, 0x0000);
	if (pma >= 0)
		zx_mdio_c45_write(addr, 0x01, 0x0000, (u16)((pma & ~0x3ffcU) | 0x2058U));
	zx_mdio_c45_write(addr, 0x07, 0x0020, 0x2081U);
	zx_mdio_c22_write_ext(addr, 0x09, 0x0300U);
	zx_mdio_c45_write(addr, 0x07, 0x0010, 0x1de1U);
	zx_mdio_c45_write(addr, 0x07, 0x0000, 0x3200U);
	return 0;
}

static int zx279051_wait_serdes_stable(u8 addr)
{
	unsigned int i;
	u32 val = 0;

	for (i = 0; i < 20U; i++) {
		if (zx279051_apb_read(addr, 204U, &val))
			return -EIO;
		if (val & BIT(2))
			return 0;
		udelay(4300);
	}
	return -ETIMEDOUT;
}

static noinline int zx279051_host_bringup(u8 addr, u8 speed_code)
{
	bool is_2p5g = (speed_code == 6U);
	unsigned int i;

	if (zx279051_apb_write(addr, 84U, 1024U))
		return -EIO;
	for (i = 0; i < 49U; i++) {
		u32 w = zx279051_serdes_1g_words[i];
		if (is_2p5g) {
			switch (i * 4U) {
			case 0x08: w = 0x00008009U; break;
			case 0x0c: w = 0x1f500000U; break;
			case 0x14: w = 0x00194000U; break;
			case 0x48: w = 0x0404db2aU; break;
			case 0x4c: w = 0x80002200U; break;
			case 0x50: w = 0x00000604U; break;
			case 0x9c: w = 0x33333300U; break;
			case 0xa0: w = 0x33333333U; break;
			case 0xa4: w = 0x00333333U; break;
			default: break;
			}
		}
		if (zx279051_apb_write(addr, i * 4U, w))
			return -EIO;
	}
	if (zx279051_apb_write(addr, 84U, 1025U))
		return -EIO;

	if (zx279051_wait_serdes_stable(addr)) {
		zx279051_apb_write(addr, 0x400c0000U, 0x0c40U);
		udelay(4300);
		zx279051_apb_write(addr, 0x400c0000U, 0x0440U);
		if (zx279051_wait_serdes_stable(addr))
			return -ETIMEDOUT;
	}

	zx_mdio_c45_write(addr, 0x01, 0x801e, is_2p5g ? 0U : 180U);
	zx_mdio_c45_write(addr, 0x1f, 0x80cc, is_2p5g ? 70U : 127U);
	return 0;
}

#endif /* _ZX279051_PHY_H_ */
