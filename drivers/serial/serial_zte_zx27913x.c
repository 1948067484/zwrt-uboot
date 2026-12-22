// SPDX-License-Identifier: GPL-2.0+
/*
 * ZTE ZX279133 / ZX279132 shifted-register PL011 UART @ 0x10d0d000:
 *   +0x04 = DR, +0x08 = ECR, +0x14 = FR (bit4 = RXFE, bit5 = TXFF, bit7 = TXFE, bit8 = BUSY)
 * Pumps non-blocking background Failsafe services (`zwrt_bg_idle_poll`) while
 * U-Boot's native foreground TTL CLI (`cli_readline`) waits for keystrokes.
 */

#include <dm.h>
#include <errno.h>
#include <serial.h>
#include <asm/global_data.h>
#include <asm/io.h>

DECLARE_GLOBAL_DATA_PTR;

#define ZTE_UART_DR         0x04
#define ZTE_UART_ECR        0x08
#define ZTE_UART_FR         0x14
#define ZTE_UART_FR_RXFE    BIT(4)
#define ZTE_UART_FR_TXFF    BIT(5)

struct zte_uart_plat {
	void __iomem *base;
};

bool g_zwrt_quiet_uart;
extern bool g_zwrt_cli_idle;

void __weak zx_eth_leds_idle_poll(void)
{
}

void __weak zwrt_bg_idle_poll(void)
{
}

static int zte_serial_setbrg(struct udevice *dev, int baudrate)
{
	(void)dev;
	(void)baudrate;
	return 0;
}

static int zte_serial_pending(struct udevice *dev, bool input)
{
	struct zte_uart_plat *plat = dev_get_plat(dev);
	u32 fr = readl(plat->base + ZTE_UART_FR);

	if (input && (fr & ZTE_UART_FR_RXFE) && gd && (gd->flags & GD_FLG_RELOC)) {
		zx_eth_leds_idle_poll();
		if (g_zwrt_cli_idle)
			zwrt_bg_idle_poll();
	}

	return input ? !(fr & ZTE_UART_FR_RXFE) : !!(fr & ZTE_UART_FR_TXFF);
}

static int zte_serial_putc(struct udevice *dev, const char ch)
{
	struct zte_uart_plat *plat = dev_get_plat(dev);

	if (g_zwrt_quiet_uart)
		return 0;
	if (readl(plat->base + ZTE_UART_FR) & ZTE_UART_FR_TXFF)
		return -EAGAIN;
	writel((u8)ch, plat->base + ZTE_UART_DR);
	return 0;
}

static int zte_serial_getc(struct udevice *dev)
{
	struct zte_uart_plat *plat = dev_get_plat(dev);
	u32 val;

	if (readl(plat->base + ZTE_UART_FR) & ZTE_UART_FR_RXFE) {
		if (gd && (gd->flags & GD_FLG_RELOC)) {
			zx_eth_leds_idle_poll();
			if (g_zwrt_cli_idle)
				zwrt_bg_idle_poll();
		}
		return -EAGAIN;
	}
	val = readl(plat->base + ZTE_UART_DR);
	if (val > 0xff) {
		writel(0xffffffffU, plat->base + ZTE_UART_ECR);
		return -EAGAIN;
	}
	return (int)(val & 0xff);
}

static int zte_serial_of_to_plat(struct udevice *dev)
{
	struct zte_uart_plat *plat = dev_get_plat(dev);

	plat->base = dev_read_addr_ptr(dev);
	return plat->base ? 0 : -EINVAL;
}

static const struct dm_serial_ops zte_serial_ops = {
	.setbrg  = zte_serial_setbrg,
	.getc    = zte_serial_getc,
	.putc    = zte_serial_putc,
	.pending = zte_serial_pending,
};

static const struct udevice_id zte_serial_ids[] = {
	{ .compatible = "zte,zx279133-uart" },
	{ .compatible = "zte,zx279132-uart" },
	{ }
};

U_BOOT_DRIVER(serial_zte_zx27913x) = {
	.name       = "serial_zte_zx27913x",
	.id         = UCLASS_SERIAL,
	.of_match   = zte_serial_ids,
	.of_to_plat = zte_serial_of_to_plat,
	.plat_auto  = sizeof(struct zte_uart_plat),
	.ops        = &zte_serial_ops,
	.flags      = DM_FLAG_PRE_RELOC,
};
