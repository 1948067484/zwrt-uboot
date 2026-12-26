#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Host-Side `zwrtprobe` v1 TTL Telemetry Verifier, Hardware Diagnosis Engine &
Zero-Conjecture ZWRT `.dts` Draft Synthesizer (`tools/zwrt_zte/parse_zwrtprobe_log.py`).
"""

import argparse
import json
import re
import zlib

KNOWN_C45_PHYS = {
    0x001cc849: ("Realtek RTL8221B-VB-CG / RTL8226B", "ethernet-phy-id001c.c849"),
    0x001cc840: ("Realtek RTL8226", "ethernet-phy-id001c.c840"),
    0x001cc84a: ("Realtek RTL8221B-VM-CG", "ethernet-phy-id001c.c84a"),
    0x03a2a411: ("ZTE ZX279051 2.5G PHY", "ethernet-phy-ieee802.3-c45"),
    0x4f51ea19: ("Motorcomm YT8821 2.5G PHY", "ethernet-phy-ieee802.3-c45"),
}

ANSI_RE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")


def extract_and_verify_block(raw_text: str):
    clean = ANSI_RE.sub("", raw_text).replace("\r\n", "\n").replace("\r", "\n")
    lines = clean.split("\n")
    b_idx, e_idx, exp_lines, exp_crc = None, None, None, None
    for i, ln in enumerate(lines):
        s = ln.strip()
        if s == "=== ZWRT-PROBE-BEGIN v1 ===":
            b_idx = i
        elif b_idx is not None and s.startswith("=== ZWRT-PROBE-END "):
            m = re.match(r"^=== ZWRT-PROBE-END lines=(\d+)\s+crc32=0x([0-9a-fA-F]{8}) ===$", s)
            if not m:
                raise ValueError(f"Malformed ZWRT-PROBE-END footer: {s!r}")
            e_idx = i
            exp_lines = int(m.group(1))
            exp_crc = int(m.group(2), 16)
            break
    if b_idx is None or e_idx is None:
        raise ValueError("No complete === ZWRT-PROBE-BEGIN v1 === ... === ZWRT-PROBE-END === block found!")

    body_lines = lines[b_idx + 1:e_idx]
    if len(body_lines) != exp_lines:
        raise ValueError(
            f"FAIL-CLOSED: Line count mismatch (got {len(body_lines)}, expected {exp_lines}) — UART log truncated!"
        )
    def calc_lines_crc(lns):
        c = 0
        for item in lns:
            c = zlib.crc32((item + "\n").encode("utf-8"), c) & 0xffffffff
        return c

    crc = calc_lines_crc(body_lines)
    if crc != exp_crc:
        # Recover if terminal copy-paste stripped trailing spaces on ENV| lines (e.g. gd1d8caf bootargs)
        env_idxs = [idx for idx, item in enumerate(body_lines) if item.startswith("ENV|") and not item.endswith(" ")]
        recovered = False
        if 0 < len(env_idxs) <= 8:
            for mask in range(1, 1 << len(env_idxs)):
                cand = list(body_lines)
                for bit, lidx in enumerate(env_idxs):
                    if mask & (1 << bit):
                        cand[lidx] = cand[lidx] + " "
                if calc_lines_crc(cand) == exp_crc:
                    body_lines = cand
                    crc = exp_crc
                    recovered = True
                    break
        if not recovered:
            raise ValueError(
                f"FAIL-CLOSED: CRC32 mismatch (computed 0x{crc:08x} != footer 0x{exp_crc:08x}) — UART noise/corruption detected!"
            )
    return body_lines, exp_lines, exp_crc


def parse_kv_tokens(rest: str) -> dict:
    out = {}
    for tok in rest.strip().split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def analyze_probe_lines(body_lines: list, slug_override: str = None) -> dict:
    by_tag = {}
    for ln in body_lines:
        if "|" not in ln:
            continue
        tag, rest = ln.split("|", 1)
        if tag == "ENV" and " val=" in rest and rest.startswith("key="):
            k_part, v_part = rest.split(" val=", 1)
            kv = {"key": k_part[4:], "val": v_part}
        elif tag == "STOCK_FDT":
            # model= / compatible= may contain spaces; parse them by anchor instead of splitting tokens.
            kv = parse_kv_tokens(rest)
            m = re.search(r"^(?:.*\s)?model=(.*?)(?:\s+compatible=(.*))?$", rest)
            if m:
                kv["model"] = m.group(1)
                if m.group(2) is not None:
                    kv["compat"] = m.group(2)
        else:
            kv = parse_kv_tokens(rest)
        by_tag.setdefault(tag, []).append(kv)

    meta = by_tag.get("META", [{}])[0]
    is_132 = int(meta.get("is132", "0"))
    soc_lower = "zx279132" if is_132 else "zx279133"
    slug = slug_override or meta.get("profile", "newboard").replace("_probe", "_newboard")

    pad_cfg = []
    for ptag in ("PADCFG1", "PADCFG2"):
        for k, v in by_tag.get(ptag, [{}])[0].items():
            if k.startswith("r"):
                off = int(k[1:], 16)
                if 0x50 <= off <= 0x7c:
                    pad_cfg.append((off, int(v, 16)))
    pad_cfg.sort()

    ssp0 = by_tag.get("SSP0", [{}])[0]
    zx201_id = int(ssp0.get("zx201_id", "0x0"), 16)
    has_zx201 = (not is_132) and (
        int(ssp0.get("probed", "0")) == 1 and int(ssp0.get("direct_soc", "1")) == 0 and zx201_id != 0
    )
    ssp_ff = 2 if int(ssp0.get("cfg", "0x78"), 16) == 0x7a else 0

    c45_list = []
    for c in by_tag.get("MDIO_C45", []):
        addr = int(c["addr"], 16)
        pid = int(c["id"], 16)
        desc, compat = KNOWN_C45_PHYS.get(pid, (f"C45 PHY 0x{pid:08x}", "ethernet-phy-ieee802.3-c45"))
        c45_list.append({"addr": addr, "phy_id": f"0x{pid:08x}", "model": desc, "compatible": compat})

    c22_list = [
        {"addr": int(c["addr"], 16), "phy_id": c["id"], "bmsr": c.get("r1", "0x0")}
        for c in by_tag.get("MDIO_C22", [])
    ]

    mtd1 = by_tag.get("MTD1", [{}])[0]
    s2_end = int(mtd1.get("s2_end", "0x0"), 16)
    env_off = int(mtd1.get("env_off", "0x280000"), 16)
    env_ok = int(mtd1.get("env_ok", "0")) == 1
    mtd1_chainload_safe = (0 < s2_end <= 0x1c0000) and (env_off >= 0x280000) and env_ok

    fdt_parts = [
        {
            "label": p["label"],
            "offset": int(p["off"], 16),
            "size": int(p["size"], 16),
            "read_only": int(p["ro"]) == 1,
            "source": "STOCK_FDT",
        }
        for p in by_tag.get("FDT_PART", [])
    ]
    flash_sigs = [
        {"blk": int(s["blk"]), "offset": int(s["off"], 16), "sig": s["sig"]}
        for s in by_tag.get("FLASH_SIG", [])
    ]

    edge_gpios = []
    for e in by_tag.get("KEY_EDGE", []):
        g = int(e["gpio"])
        if g not in edge_gpios:
            edge_gpios.append(g)
    fdt_keys = [
        {"name": k["name"], "gpio": int(k["gpio"]), "active_low": int(k["act_low"]) == 1, "source": "STOCK_FDT"}
        for k in by_tag.get("FDT_KEY", [])
    ]

    nand = by_tag.get("NAND", [{}])[0]
    fdt_meta = by_tag.get("STOCK_FDT", [{}])[0]
    tier = (
        "Tier2-ZX279132-XMAC1-Lane1"
        if is_132
        else ("Tier1A-ZX279133-SSP0-ZX279201-10G" if has_zx201 else "Tier1B-ZX279133-DirectSoC-XMAC0-Lane0")
    )

    return {
        "protocol": "zwrtprobe-v1",
        "slug": slug,
        "soc": soc_lower.upper(),
        "is_zx279132": bool(is_132),
        "tier": tier,
        "stock_fdt_model": fdt_meta.get("model", "unknown"),
        "stock_fdt_compat": fdt_meta.get("compat", "unknown"),
        "psci": {
            "ready": by_tag.get("CPU", [{}])[0].get("psci_ready") == "1",
            "mode": by_tag.get("CPU", [{}])[0].get("psci_mode", "unknown"),
        },
        "nand": nand,
        "mtd1_dual_slot_safe": mtd1_chainload_safe,
        "mtd1": mtd1,
        "lan1_2g5": {
            "has_zx279201": has_zx201,
            "zx279201_id": f"0x{zx201_id:04x}",
            "ssp0_frame_format": ssp_ff,
            "primary_xmac": 1 if is_132 else 0,
            "primary_hw_port": 6 if is_132 else 5,
            "serdes_lane": 1 if is_132 else 0,
            "c45_phys": c45_list,
        },
        "ge_c22_phys": c22_list,
        "pad_cfg": [{"offset": f"0x{o:02x}", "value": f"0x{v:08x}"} for o, v in pad_cfg],
        "fdt_partitions": fdt_parts,
        "flash_signatures": flash_sigs,
        "fdt_keys": fdt_keys,
        "captured_key_edge_gpios": edge_gpios,
        "fdt_leds": by_tag.get("FDT_LED", []),
        "psci_candidates": by_tag.get("PSCI_CAND", []),
        "profile_audit": by_tag.get("PROFILE_AUDIT", [{}])[0],
        "env": {e["key"]: e["val"] for e in by_tag.get("ENV", []) if "key" in e},
    }


def _key_code(name: str) -> int:
    n = name.lower()
    if "reset" in n or "restore" in n:
        return 0x198
    if "wps" in n:
        return 0x211
    if "wlan" in n or "wifi" in n or "rfkill" in n:
        return 0xf7
    return 0x211


def _node_safe(name: str, prefix: str) -> str:
    t = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") or "node"
    if not t.startswith(prefix + "-"):
        t = prefix + "-" + t
    return t


def synthesize_zwrt_dts(rep: dict, vendor: str = None, model: str = None,
                        slug: str = None, mdio_bus: int = None) -> str:
    is_132 = rep["is_zx279132"]
    soc_tag = "zx279132" if is_132 else "zx279133"
    dtsi = f"{soc_tag}-xgpon-onu.dtsi"
    vendor = (vendor or "new").lower()
    slug = slug or rep["slug"]
    compat = f"{vendor},{slug}"
    model_s = model or (
        rep["stock_fdt_model"] if rep["stock_fdt_model"] not in ("none", "unknown") else f"{vendor.upper()} {slug.upper()}"
    )
    model_s = model_s.replace('"', "'")
    c45s = rep["lan1_2g5"]["c45_phys"]

    pad_block = "\n".join(f"\t\t{x['offset']} {x['value']}" for x in rep["pad_cfg"])

    key_nodes = []
    if rep["fdt_keys"]:
        seen = set()
        for k in rep["fdt_keys"]:
            g = int(k["gpio"])
            if g in seen:
                continue
            seen.add(g)
            nm = k["name"]
            fl = "GPIO_ACTIVE_LOW" if k["active_low"] else "GPIO_ACTIVE_HIGH"
            key_nodes.append(
                f"\t\t{_node_safe(nm, 'button')} {{\n"
                f"\t\t\t/* Extracted from STOCK_FDT /keys */\n"
                f"\t\t\tlabel = \"{nm}\";\n"
                f"\t\t\tlinux,code = <0x{_key_code(nm):x}>;\n"
                f"\t\t\tgpios = <&gpio{g >> 4} {g & 15} {fl}>;\n"
                f"\t\t}};"
            )
    elif rep["captured_key_edge_gpios"]:
        for idx, g in enumerate(rep["captured_key_edge_gpios"]):
            nm = "reset" if idx == 0 else f"btn{idx}"
            key_nodes.append(
                f"\t\t{_node_safe(nm, 'button')} {{\n"
                f"\t\t\t/* Verified from live zwrtprobe KEY_EDGE GPIO {g} (bank {g >> 4}, pin {g & 15}) */\n"
                f"\t\t\tlabel = \"{nm}\";\n"
                f"\t\t\tlinux,code = <0x{_key_code(nm):x}>;\n"
                f"\t\t\tgpios = <&gpio{g >> 4} {g & 15} GPIO_ACTIVE_LOW>;\n"
                f"\t\t}};"
            )
    keys_dts = (
        "\tgpio-keys {\n\t\tcompatible = \"gpio-keys\";\n" + "\n".join(key_nodes) + "\n\t};\n"
        if key_nodes
        else "\t/* TODO: Run `zwrtprobe keys` while pressing buttons to populate gpio-keys */\n"
    )

    led_nodes = []
    seen_led = set()
    for led in rep.get("fdt_leds") or []:
        if "name" not in led or "gpio" not in led:
            continue
        g = int(led["gpio"])
        if g in seen_led:
            continue
        seen_led.add(g)
        nm = led["name"]
        al = int(led.get("act_low", "1")) == 1
        fl = "GPIO_ACTIVE_LOW" if al else "GPIO_ACTIVE_HIGH"
        led_nodes.append(
            f"\t\t{_node_safe(nm, 'led')} {{\n"
            f"\t\t\t/* Extracted from STOCK_FDT /leds */\n"
            f"\t\t\tfunction = \"{nm}\";\n"
            f"\t\t\tgpios = <&gpio{g >> 4} {g & 15} {fl}>;\n"
            f"\t\t}};"
        )
    leds_dts = (
        "\tleds {\n\t\tcompatible = \"gpio-leds\";\n" + "\n".join(led_nodes) + "\n\t};\n"
        if led_nodes
        else ""
    )

    parts_src = rep["fdt_partitions"] or [
        {"label": "u-boot", "offset": 0x00000000, "size": 0x00300000, "read_only": True, "source": "DEFAULT_GUARD"},
        {"label": "kernel", "offset": 0x01700000, "size": 0x01000000, "read_only": False, "source": "TODO_VERIFY_FLASH_SIG"},
        {"label": "ubi", "offset": 0x02700000, "size": 0x0d800000, "read_only": False, "source": "TODO_VERIFY_FLASH_SIG"},
    ]
    part_nodes = []
    for p in parts_src:
        ro_s = "\n\t\t\t\tread-only;" if p["read_only"] else ""
        ubi_s = '\n\t\t\t\tcompatible = "linux,ubi";' if p["label"] in ("ubi", "rootfs", "rootfs_data") and not p["read_only"] else ""
        part_nodes.append(
            f"\t\t\tpartition@{p['offset']:x} {{\n"
            f"\t\t\t\t/* Source: {p['source']} */\n"
            f"\t\t\t\tlabel = \"{p['label']}\";\n"
            f"\t\t\t\treg = <0x{p['offset']:08x} 0x{p['size']:08x}>;{ro_s}{ubi_s}\n"
            f"\t\t\t}};"
        )
    parts_dts = "\n".join(part_nodes)

    ssp_dts = ""
    if rep["lan1_2g5"]["has_zx279201"]:
        ssp_dts = f"""
&ssp0 {{
\t/* Verified from zwrtprobe SSP0: ZX279201 ID={rep['lan1_2g5']['zx279201_id']} */
\tstatus = "okay";
\tzte,frame-format = <{rep['lan1_2g5']['ssp0_frame_format']}>;

\tswitch@0 {{
\t\tcompatible = "zte,zx279201";
\t\treg = <0>;
\t\tspi-max-frequency = <1000000>;
\t\tspi-cpha;
\t}};
}};
"""

    bus = 0 if mdio_bus is None else int(mdio_bus)
    if c45s:
        phy_addr = c45s[0]["addr"]
        phy_compat = c45s[0]["compatible"]
        phy_comment = c45s[0]["model"]
        mdio_dts = f"""&mdio{bus} {{
\tstatus = "okay";
\tphy2g5: ethernet-phy@{phy_addr:x} {{
\t\t/* {phy_comment} */
\t\tcompatible = "{phy_compat}", "ethernet-phy-ieee802.3-c45";
\t\treg = <0x{phy_addr:x}>;
\t}};
}};
"""
    else:
        mdio_dts = "/* TODO: no C45 2.5G PHY captured; verify MDIO bus with zwrtnet (default DTS uses MDIO0) */\n"

    return f"""// SPDX-License-Identifier: (GPL-2.0-only OR MIT)
/*
 * Auto-synthesized ZWRT Device-Tree Draft from CRC32-verified `zwrtprobe` v1 capture
 * Target: {model_s} ({rep['soc']}, Tier: {rep['tier']})
 * SPI-NAND: {rep['nand'].get('model', 'unknown')} ({rep['nand'].get('id', '')}), mtd1_dual_slot_safe={rep['mtd1_dual_slot_safe']}
 */
/dts-v1/;

#include <dt-bindings/gpio/gpio.h>
#include "{dtsi}"

/ {{
\tmodel = "{model_s}";
\tcompatible = "{compat}", "zte,{soc_tag}";

{keys_dts}{leds_dts}}};

&pinctrl {{
\tzte,pad-cfg = <
{pad_block}
\t>;
}};
{ssp_dts}{mdio_dts}
&uni_serdes {{
\tstatus = "okay";
\tzte,serdes-lane = <{rep['lan1_2g5']['serdes_lane']}>;
}};

&nppt {{
\tstatus = "okay";
\tzte,primary-xmac = <{rep['lan1_2g5']['primary_xmac']}>;
\tzte,primary-hw-port = <{rep['lan1_2g5']['primary_hw_port']}>;
}};

&spifc {{
\tstatus = "okay";
\tflash@0 {{
\t\tcompatible = "jedec,spi-nor", "spi-nand";
\t\treg = <0>;
\t\tpartitions {{
\t\t\tcompatible = "fixed-partitions";
\t\t\t#address-cells = <1>;
\t\t\t#size-cells = <1>;
{parts_dts}
\t\t}};
\t}};
}};
"""


def main():
    ap = argparse.ArgumentParser(description="Verify & parse CRC32-sealed zwrtprobe TTL log into JSON + ZWRT draft DTS")
    ap.add_argument("--log", required=True, help="Captured TTL/Web console log containing ZWRT-PROBE block")
    ap.add_argument("--slug", default=None, help="Target board slug")
    ap.add_argument("--out-json", default=None, help="Output structured JSON report path")
    ap.add_argument("--out-dts", default=None, help="Output draft ZWRT .dts path")
    args = ap.parse_args()

    raw = open(args.log, "r", encoding="utf-8", errors="replace").read()
    body_lines, nlines, crc = extract_and_verify_block(raw)
    rep = analyze_probe_lines(body_lines, args.slug)
    rep["verified_lines"] = nlines
    rep["verified_crc32"] = f"0x{crc:08x}"

    if args.out_json:
        open(args.out_json, "w", encoding="utf-8").write(json.dumps(rep, indent=2, ensure_ascii=False) + "\n")
    if args.out_dts:
        open(args.out_dts, "w", encoding="utf-8").write(synthesize_zwrt_dts(rep))

    print(
        f"[zwrtprobe-parse] CRC32 PASS (0x{crc:08x}, {nlines} lines) | SoC={rep['soc']} | "
        f"Tier={rep['tier']} | NAND={rep['nand'].get('model')} | mtd1_safe={rep['mtd1_dual_slot_safe']}"
    )


if __name__ == "__main__":
    main()
