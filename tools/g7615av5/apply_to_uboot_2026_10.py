#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
import argparse
import os
import re
import shutil

REL_FILES = [
    "arch/arm/dts/zx279133-g7615av5.dts",
    "board/zte/g7615av5/Kconfig",
    "board/zte/g7615av5/Makefile",
    "board/zte/g7615av5/config.mk",
    "board/zte/g7615av5/early_hook.S",
    "board/zte/g7615av5/g7615av5.h",
    "board/zte/g7615av5/g7615av5_board.c",
    "board/zte/g7615av5/zx279133_mcode_lzma.h",
    "board/zte/g7615av5/zx27913x_spifc_nand.c",
    "board/zte/g7615av5/g7615boot.c",
    "board/zte/g7615av5/web_ui_html.h",
    "board/zte/g7615av5/httpd_recovery.c",
    "configs/zte_g7615av5_defconfig",
    "drivers/net/zte_zx27913x_eth.c",
    "drivers/net/zx279201_lan1.c",
    "drivers/net/zx279133_zwrt_init.h",
    "drivers/serial/serial_zte_zx27913x.c",
    "include/configs/zte_g7615av5.h",
]

COMPACT_SHA256_PROC = r"""static const uint32_t sha256_k[64] = {
	0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
	0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
	0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
	0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
	0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
	0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
	0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
	0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
	0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
	0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
	0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
	0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
	0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
	0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
	0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
	0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

#define ROR32_S(x, n) (((uint32_t)(x) >> (n)) | ((uint32_t)(x) << (32 - (n))))

static void sha256_process_one(sha256_context *ctx, const uint8_t data[64])
{
	uint32_t W[64], a, b, c, d, e, f, g, h, t1, t2;
	int i;

	for (i = 0; i < 16; i++) {
		W[i] = ((uint32_t)data[i * 4] << 24) |
		       ((uint32_t)data[i * 4 + 1] << 16) |
		       ((uint32_t)data[i * 4 + 2] << 8) |
		       ((uint32_t)data[i * 4 + 3]);
	}
	for (i = 16; i < 64; i++) {
		uint32_t s0 = ROR32_S(W[i - 15], 7) ^ ROR32_S(W[i - 15], 18) ^ (W[i - 15] >> 3);
		uint32_t s1 = ROR32_S(W[i - 2], 17) ^ ROR32_S(W[i - 2], 19) ^ (W[i - 2] >> 10);
		W[i] = W[i - 16] + s0 + W[i - 7] + s1;
	}

	a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
	e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

	for (i = 0; i < 64; i++) {
		uint32_t S1 = ROR32_S(e, 6) ^ ROR32_S(e, 11) ^ ROR32_S(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t S0 = ROR32_S(a, 2) ^ ROR32_S(a, 13) ^ ROR32_S(a, 22);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		t1 = h + S1 + ch + sha256_k[i] + W[i];
		t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}

	ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
	ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}
"""


def write_text_if_changed(path: str, txt: str):
    if os.path.exists(path) and open(path, "r", encoding="utf-8").read() == txt:
        return
    open(path, "w", encoding="utf-8").write(txt)


def patch_target_select_choice(path: str, marker: str, entry_block: str):
    txt = open(path, "r", encoding="utf-8").read()
    if marker in txt:
        return
    m = re.search(r'(choice\s+prompt\s+"Target select".*?)(^endchoice\b)', txt, flags=re.DOTALL | re.MULTILINE)
    if m:
        pos = m.start(2)
        txt = txt[:pos] + entry_block.rstrip() + "\n\n" + txt[pos:]
    elif "endchoice" in txt:
        pos = txt.rfind("endchoice")
        txt = txt[:pos] + entry_block.rstrip() + "\n\n" + txt[pos:]
    else:
        raise RuntimeError(f"No 'Target select' choice block found in {path}")
    write_text_if_changed(path, txt)


def patch_before_last_endmenu(path: str, marker: str, entry_block: str):
    txt = open(path, "r", encoding="utf-8").read()
    if marker in txt:
        return
    m = list(re.finditer(r"^endmenu\b", txt, flags=re.MULTILINE))
    if m:
        pos = m[-1].start()
        txt = txt[:pos] + entry_block.rstrip() + "\n\n" + txt[pos:]
    else:
        txt = txt.rstrip() + "\n\n" + entry_block.rstrip() + "\n"
    write_text_if_changed(path, txt)


def append_line_once(path: str, marker: str, block: str):
    txt = open(path, "r", encoding="utf-8").read()
    if marker in txt:
        return
    txt = txt.rstrip() + "\n" + block.rstrip() + "\n"
    write_text_if_changed(path, txt)


def patch_dts_makefile(path: str, marker: str, line: str):
    txt = open(path, "r", encoding="utf-8").read()
    if marker in txt:
        return
    inc = "include $(srctree)/scripts/Makefile.dts"
    if inc in txt:
        pos = txt.index(inc)
        txt = txt[:pos] + line.rstrip() + "\n\n" + txt[pos:]
    else:
        txt = txt.rstrip() + "\n" + line.rstrip() + "\n"
    write_text_if_changed(path, txt)


def patch_size_opts(uboot_dir: str):
    lz_p = os.path.join(uboot_dir, "lib/lzma/LzmaDec.c")
    if os.path.exists(lz_p):
        t = open(lz_p, "r", encoding="utf-8").read()
        if "/* #define Z7_LZMA_SIZE_OPT */" in t:
            t = t.replace("/* #define Z7_LZMA_SIZE_OPT */", "#define Z7_LZMA_SIZE_OPT", 1)
            write_text_if_changed(lz_p, t)

    sh_p = os.path.join(uboot_dir, "lib/sha256.c")
    if os.path.exists(sh_p):
        t = open(sh_p, "r", encoding="utf-8").read()
        if "sha256_k[64]" not in t:
            m_start = re.search(r"static\s+void\s+sha256_process(?:_one)?\b", t)
            m_upd = re.search(r"(?:__weak\s+)?void\s+sha256_(?:process|update)\b", t[m_start.end():]) if m_start else None
            if m_start and m_upd:
                end_pos = m_start.end() + m_upd.start()
                t = t[:m_start.start()] + COMPACT_SHA256_PROC.strip() + "\n\n" + t[end_pos:]
                write_text_if_changed(sh_p, t)

    dl_p = os.path.join(uboot_dir, "common/dlmalloc.c")
    if os.path.exists(dl_p):
        t = open(dl_p, "r", encoding="utf-8").read()
        if "CONFIG_SYS_MALLOC_DEFAULT_TO_INIT\nstatic mbinptr av_" not in t:
            m_av = re.search(r"static\s+mbinptr\s+av_\[NAV\s*\*\s*2\s*\+\s*2\]\s*=\s*\{.*?\};", t, flags=re.S)
            if m_av:
                repl = (
                    "#ifdef CONFIG_SYS_MALLOC_DEFAULT_TO_INIT\n"
                    "static mbinptr av_[NAV * 2 + 2];\n"
                    "#else\n" + m_av.group(0) + "\n#endif"
                )
                t = t[:m_av.start()] + repl + t[m_av.end():]
                write_text_if_changed(dl_p, t)

    mem_p = os.path.join(uboot_dir, "cmd/mem.c")
    if os.path.exists(mem_p):
        mc = open(mem_p, "r", encoding="utf-8").read()
        if "/* G7615_TRIM_INTERACTIVE_MEM */" not in mc:
            mc = "/* G7615_TRIM_INTERACTIVE_MEM */\n" + mc
            mc = re.sub(r"\bstatic int (do_mem_\w+)\(", r"static int __maybe_unused \1(", mc)
            for ucmd in ["mm", "nm", "loop", "base", "cmp"]:
                mc = re.sub(
                    rf"(U_BOOT_CMD\(\s*{ucmd}\s*,.*?\);\n)",
                    r"#if 0\n\1#endif\n",
                    mc,
                    flags=re.S,
                )
            write_text_if_changed(mem_p, mc)

    nc_p = os.path.join(uboot_dir, "cmd/net-common.c")
    if os.path.exists(nc_p):
        nc = open(nc_p, "r", encoding="utf-8").read()
        if "/* G7615_TRIM_NET_LIST */" not in nc:
            nc = "/* G7615_TRIM_NET_LIST */\n#if 0\n" + nc + "\n#endif\n"
            write_text_if_changed(nc_p, nc)

    pn_p = os.path.join(uboot_dir, "cmd/panic.c")
    if os.path.exists(pn_p):
        pn = open(pn_p, "r", encoding="utf-8").read()
        if "/* G7615_TRIM_PANIC_CMD */" not in pn:
            pn = "/* G7615_TRIM_PANIC_CMD */\n#if 0\n" + pn + "\n#endif\n"
            write_text_if_changed(pn_p, pn)

    nv_p = os.path.join(uboot_dir, "cmd/nvedit.c")
    if os.path.exists(nv_p):
        nv = open(nv_p, "r", encoding="utf-8").read()
        if "/* G7615_TRIM_ENV_WRAPPER */" not in nv:
            nv = "/* G7615_TRIM_ENV_WRAPPER */\n" + nv
            nv = re.sub(r"\bstatic int (do_env_\w+)\(", r"static int __maybe_unused \1(", nv)
            a0 = "static struct cmd_tbl cmd_env_sub[]"
            a1 = "/*\n * Old command line interface"
            if a0 in nv and a1 in nv:
                i0 = nv.index(a0)
                i1 = nv.index(a1, i0)
                nv = nv[:i0] + "#if 0\n" + nv[i0:i1] + "#endif\n\n" + nv[i1:]
            write_text_if_changed(nv_p, nv)


def apply_tree(pkg_root: str, uboot_dir: str):
    for rel in REL_FILES:
        src = os.path.join(pkg_root, rel)
        dst = os.path.join(uboot_dir, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not os.path.exists(dst) or open(src, "rb").read() != open(dst, "rb").read():
            shutil.copy2(src, dst)

    tools_dst = os.path.join(uboot_dir, "tools/g7615av5")
    os.makedirs(tools_dst, exist_ok=True)
    for tfn in ["stitch_g7615av5_mtd1.py", "uboot_enter.py", "apply_to_uboot_2026_10.py"]:
        tsrc = os.path.join(pkg_root, "tools", tfn)
        tdst = os.path.join(tools_dst, tfn)
        if os.path.exists(tsrc) and (not os.path.exists(tdst) or open(tsrc, "rb").read() != open(tdst, "rb").read()):
            shutil.copy2(tsrc, tdst)
            os.chmod(tdst, 0o755)

    patch_size_opts(uboot_dir)

    arm_kcfg = os.path.join(uboot_dir, "arch/arm/Kconfig")
    patch_target_select_choice(
        arm_kcfg,
        "TARGET_ZTE_G7615AV5",
        'config TARGET_ZTE_G7615AV5\n\tbool "Support ZTE ZXHN G7615AV5 (ZX279133)"\n\tselect ARM64',
    )
    patch_before_last_endmenu(
        arm_kcfg,
        'board/zte/g7615av5/Kconfig',
        'source "board/zte/g7615av5/Kconfig"',
    )
    patch_before_last_endmenu(
        os.path.join(uboot_dir, "drivers/serial/Kconfig"),
        "ZTE_ZX27913X_SERIAL",
        'config ZTE_ZX27913X_SERIAL\n\tbool "ZTE ZX279133/ZX279132 shifted PL011 UART"\n\tdepends on DM_SERIAL',
    )
    append_line_once(
        os.path.join(uboot_dir, "drivers/serial/Makefile"),
        "serial_zte_zx27913x.o",
        "obj-$(CONFIG_ZTE_ZX27913X_SERIAL) += serial_zte_zx27913x.o",
    )
    patch_before_last_endmenu(
        os.path.join(uboot_dir, "drivers/net/Kconfig"),
        "ZTE_ZX27913X_ETH",
        'config ZTE_ZX27913X_ETH\n\tbool "ZTE ZX279133 NPPT Multi-Port Ethernet"\n\tdepends on DM_ETH',
    )
    append_line_once(
        os.path.join(uboot_dir, "drivers/net/Makefile"),
        "zte_zx27913x_eth.o",
        "obj-$(CONFIG_ZTE_ZX27913X_ETH) += zte_zx27913x_eth.o\n"
        "obj-$(CONFIG_ZTE_G7615AV5_LAN1_2G5) += zx279201_lan1.o",
    )
    patch_dts_makefile(
        os.path.join(uboot_dir, "arch/arm/dts/Makefile"),
        "zx279133-g7615av5.dtb",
        "dtb-$(CONFIG_TARGET_ZTE_G7615AV5) += zx279133-g7615av5.dtb",
    )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--uboot-dir", required=True)
    args = ap.parse_args()
    pkg_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    apply_tree(pkg_root, args.uboot_dir)
    print(f"[OK] Integrated g7615av5 ZX279133 into {args.uboot_dir}")


if __name__ == "__main__":
    main()
