#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
zwrtprobe v1 capture -> brand-new board U-Boot generator ("体检版" / production).

This tool only handles boards that DO NOT exist in this repository yet:
it takes a CRC32-verified `zwrtprobe` v1 serial log, synthesizes a ZWRT DTS draft,
registers the new board through `zwrt_dts_to_uboot.py`, then builds ONLY that
board's per-board read-only checkup image (`zte_<slug>_probe_defconfig`,
CONFIG_ZWRT_PROBE_EDITION=y, Flash write-locked) -- or its production image with
`--edition prod` / both with `--edition both`.

Examples:
  # 体检版（默认）: probe log -> DTS -> board profile -> u-boot.bin -> .uimg
  python3 tools/zwrt_zte/probe_to_uboot.py --log probe.log --vendor acme --model x1

  # 同样流程但走 GitHub Actions 云编译: .github/workflows/build-from-probe.yml
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import parse_zwrtprobe_log as pp  # noqa: E402


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_uimage(path: str) -> dict:
    raw = open(path, "rb").read()
    if len(raw) < 64:
        raise ValueError(f"{path}: too small for uImage header")
    hdr = bytearray(raw[:64])
    (magic, hcrc, _ts, size, load, ep, dcrc, os_, arch, typ, comp, name) = struct.unpack(
        ">IIIIIIIBBBB32s", bytes(hdr)
    )
    if magic != 0x27051956:
        raise ValueError(f"{path}: bad uImage magic 0x{magic:08x}")
    hdr[4:8] = b"\x00\x00\x00\x00"
    if (zlib.crc32(bytes(hdr)) & 0xFFFFFFFF) != hcrc:
        raise ValueError(f"{path}: uImage header CRC mismatch")
    body = raw[64:64 + size]
    if len(body) != size:
        raise ValueError(f"{path}: truncated uImage payload")
    if (zlib.crc32(body) & 0xFFFFFFFF) != dcrc:
        raise ValueError(f"{path}: uImage payload CRC mismatch")
    if arch != 22 or typ != 1:  # IH_ARCH_ARM64=22, IH_TYPE_STANDALONE=1
        raise ValueError(f"{path}: unexpected uImage arch/type ({arch}/{typ})")
    if len(raw) > 262144:
        raise ValueError(f"{path}: {len(raw)} B exceeds 256 KiB slot limit")
    return {
        "size": len(raw),
        "payload_size": size,
        "load": f"0x{load:08x}",
        "entry": f"0x{ep:08x}",
        "name": name.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
        "headroom": 262144 - len(raw),
    }


def verify_arm64_elf(path: str) -> dict:
    raw = open(path, "rb").read()
    if len(raw) < 64 or raw[:4] != b"\x7fELF":
        raise ValueError(f"{path}: not an ELF binary")
    if raw[4] != 2 or raw[5] != 1:
        raise ValueError(f"{path}: not a 64-bit little-endian ELF")
    e_machine = struct.unpack_from("<H", raw, 18)[0]
    if e_machine != 183:
        raise ValueError(f"{path}: ELF machine {e_machine} != AArch64 (183)")
    return {"size": len(raw), "sha256": sha256_file(path), "e_machine": e_machine}


def manifest_known_slugs(manifest: dict) -> set:
    out = set()
    for key in ("boards", "per_board_probe_targets", "generic_probe_targets", "probe_targets"):
        for e in manifest.get(key, []) or []:
            if isinstance(e, dict) and e.get("slug"):
                out.add(e["slug"])
    return out


def compute_new_slug(dts_dir: str, vendor: str, model: str) -> str:
    """Mirror zwrt_dts_to_uboot.py's model-collision prefix rule without running it."""
    model_slug = model.replace("-", "_")
    vendors = set()
    for fn in os.listdir(dts_dir):
        m = re.match(r"^(zx27913[23])-([a-z0-9]+)-([a-z0-9-]+)\.dts$", fn)
        if m and m.group(3).replace("-", "_") == model_slug:
            vendors.add(m.group(2))
    vendors.add(vendor)
    return f"{vendor}_{model_slug}" if len(vendors) > 1 else model_slug


def git_rev(uboot_root: str) -> str:
    try:
        r = subprocess.run(["git", "-C", uboot_root, "rev-parse", "--short=7", "HEAD"],
                           capture_output=True, text=True, check=False)
        if r.returncode == 0 and r.stdout.strip():
            return r.stdout.strip()
    except OSError:
        pass
    return "standalone"


def main() -> int:
    ap = argparse.ArgumentParser(
        description="zwrtprobe v1 log -> DTS -> board registration -> build NEW board U-Boot (default: 体检版 / PROBE-RO)"
    )
    ap.add_argument("--log", required=True, help="Serial/console log containing a CRC32-verified ZWRT-PROBE v1 block")
    ap.add_argument("--vendor", required=True, help="Board vendor tag for the DTS filename, lowercase [a-z0-9]+ (e.g. acme)")
    ap.add_argument("--model", required=True, help="Board model slug, lowercase [a-z0-9-]+ (e.g. x1)")
    ap.add_argument("--edition", choices=("probe", "prod", "both"), default="probe",
                    help="probe = 体检版/只读探针版 (default); prod = 正式版; both")
    ap.add_argument("--uboot-root", default=os.path.abspath(os.path.join(SCRIPT_DIR, "..", "..")),
                    help="U-Boot source root (default: repository root)")
    ap.add_argument("--out-dir", default=None, help="Output dir (default: <uboot-root>/out/probe-to-uboot/<slug>)")
    ap.add_argument("--mdio-bus", type=int, choices=(0, 1), default=None,
                    help="MDIO bus carrying the external 2.5G PHY (default: 0; use 1 if 2.5G PHY is on MDIO1)")
    ap.add_argument("--model-name", default=None, help="Override DTS model string (default: STOCK_FDT model)")
    ap.add_argument("--nand-page-size", type=int, choices=(2048, 4096), default=None,
                    help="Override NAND page size (4K-page 256K-block flash only)")
    ap.add_argument("--override-json", default=None,
                    help="Optional JSON file copied to tools/zwrt_zte/overrides/<slug>.json")
    ap.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    ap.add_argument("--skip-build", action="store_true", help="Only synthesize DTS + register board files, do not compile")
    ap.add_argument("--allow-existing", action="store_true",
                    help="DANGEROUS: allow re-generating a board slug that already exists in the repo")
    args = ap.parse_args()

    uboot_root = os.path.abspath(args.uboot_root)
    dts_dir = os.path.join(uboot_root, "tools/zwrt_zte/dts")
    overrides_dir = os.path.join(uboot_root, "tools/zwrt_zte/overrides")
    manifest_p = os.path.join(uboot_root, "tools/zwrt_zte/zwrt_boards_manifest.json")
    gen_script = os.path.join(uboot_root, "tools/zwrt_zte/zwrt_dts_to_uboot.py")

    vendor = args.vendor.lower()
    model = args.model.lower()
    if not re.match(r"^[a-z0-9]+$", vendor):
        ap.error("--vendor must match ^[a-z0-9]+$")
    if not re.match(r"^[a-z0-9]+(?:-[a-z0-9]+)*$", model):
        ap.error("--model must match ^[a-z0-9]+(-[a-z0-9]+)*$")

    # 1) Verify & analyze the zwrtprobe capture
    raw = open(args.log, "r", encoding="utf-8", errors="replace").read()
    body_lines, nlines, crc = pp.extract_and_verify_block(raw)
    expected_slug = compute_new_slug(dts_dir, vendor, model)
    rep = pp.analyze_probe_lines(body_lines, expected_slug)
    rep["verified_lines"] = nlines
    rep["verified_crc32"] = f"0x{crc:08x}"
    soc_tag = "zx279132" if rep["is_zx279132"] else "zx279133"
    dts_fn = f"{soc_tag}-{vendor}-{model}.dts"
    dts_path = os.path.join(dts_dir, dts_fn)

    old_manifest = json.load(open(manifest_p, encoding="utf-8"))
    known_slugs = manifest_known_slugs(old_manifest)
    if not args.allow_existing:
        if os.path.exists(dts_path):
            print(f"ERROR: 机型已存在（仓库里已有 {dts_fn}），本工具只生成仓库里没有的新机型。", file=sys.stderr)
            return 2
        if expected_slug in known_slugs:
            print(f"ERROR: board slug '{expected_slug}' 已在 manifest 中，本工具只生成仓库里没有的新机型。", file=sys.stderr)
            return 2

    print(f"[probe-to-uboot] CRC32 PASS ({rep['verified_crc32']}, {nlines} lines) | SoC={rep['soc']} | Tier={rep['tier']} | "
          f"NAND={rep['nand'].get('model', 'unknown')} | mtd1_safe={rep['mtd1_dual_slot_safe']}")

    if not rep["fdt_partitions"]:
        print("WARN: 探针日志没有 FDT_PART（原厂 FDT 未抓到分区表），DTS 将使用保守默认分区，请先用 `zwrtprobe all`/原厂 mtdparts 核实。",
              file=sys.stderr)
    if not rep["lan1_2g5"]["c45_phys"]:
        print("WARN: 探针日志没有 MDIO_C45 2.5G PHY 记录（通用探针只扫 MDIO0，PHY 在 MDIO1 时抓不到）；"
              "可用 --mdio-bus 1 强制放到 MDIO1，或先补 override。", file=sys.stderr)
    if rep["stock_fdt_model"] in ("none", "unknown"):
        print("WARN: STOCK_FDT 未抓到 model，DTS model 将用 vendor/model 名称。", file=sys.stderr)

    # 2) Optional overrides for the new board
    os.makedirs(overrides_dir, exist_ok=True)
    ovr_p = os.path.join(overrides_dir, f"{expected_slug}.json")
    if args.override_json:
        ovr = json.load(open(args.override_json, encoding="utf-8"))
    else:
        ovr = {}
    if args.nand_page_size:
        ovr["nand_page_size"] = int(args.nand_page_size)
    had_override = os.path.exists(ovr_p)
    if ovr:
        open(ovr_p, "w", encoding="utf-8").write(json.dumps(ovr, indent=2, ensure_ascii=False) + "\n")

    # 3) Synthesize draft DTS and register the new board
    dts_text = pp.synthesize_zwrt_dts(rep, vendor=vendor, model=args.model_name,
                                      slug=expected_slug, mdio_bus=args.mdio_bus)
    open(dts_path, "w", encoding="utf-8").write(dts_text)
    print(f"[probe-to-uboot] DTS 草案已写入: {os.path.relpath(dts_path, uboot_root)}")

    r = subprocess.run([sys.executable, gen_script, "--uboot-root", uboot_root], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout)
        print(r.stderr, file=sys.stderr)
        print("ERROR: zwrt_dts_to_uboot.py 生成失败。", file=sys.stderr)
        return 3

    manifest = json.load(open(manifest_p, encoding="utf-8"))
    board = next((b for b in manifest["boards"] if b.get("dts_file") == dts_fn), None)
    if board is None:
        print("ERROR: 生成器没有登记新机型（检查 DTS 是否被识别为 1 MiB 非 ONU 机型）。", file=sys.stderr)
        return 3
    slug = board["slug"]

    # Enforce "只处理仓库里面没有的机型"
    if not args.allow_existing:
        pre_boards = {b["slug"] for b in old_manifest.get("boards", [])}
        pre_probes = {b["slug"] for b in old_manifest.get("generic_probe_targets", [])}
        pre_probes |= {b["slug"] for b in old_manifest.get("per_board_probe_targets", [])}
        if slug in pre_boards or slug in pre_probes:
            print(f"ERROR: 解析出的 slug '{slug}' 原本已存在，拒绝编译。", file=sys.stderr)
            return 2

    print(f"[probe-to-uboot] 新机型已登记: slug={slug} | soc={board['soc']} | model={board['model']} | "
          f"boot={board['mtd1_size'] >> 20}M | pg={board['nand_page_size']} | "
          f"mdio={board['ext_phy_mdio_bus']}@{board['ext_phy_addr']:x} | "
          f"fence=[0x{board['fence_start']:08x}..0x{board['fence_end']:08x}) | "
          f"keys={len(board['keys'])} | leds={len(board['gpio_leds'])}")

    out_dir = os.path.abspath(args.out_dir or os.path.join(uboot_root, "out/probe-to-uboot", slug))
    os.makedirs(out_dir, exist_ok=True)
    json.dump(rep, open(os.path.join(out_dir, "probe-report.json"), "w", encoding="utf-8"),
              indent=2, ensure_ascii=False)

    editions = ["probe", "prod"] if args.edition == "both" else [args.edition]
    artifacts = []
    rev = git_rev(uboot_root)
    env = dict(os.environ)
    env.setdefault("CROSS_COMPILE", "aarch64-linux-gnu-")

    if not args.skip_build:
        for edition in editions:
            tgt = f"{slug}_probe" if edition == "probe" else slug
            defconfig = f"zte_{tgt}_defconfig"
            bdir = os.path.join(out_dir, f"build_{tgt}")
            if os.path.isdir(bdir):
                shutil.rmtree(bdir)
            blog = os.path.join(out_dir, f"build_{tgt}.log")
            with open(blog, "w", encoding="utf-8") as logf:
                logf.write(f"# defconfig: {defconfig}\n")
                cmd = ["make", f"O={bdir}", f"CROSS_COMPILE={env['CROSS_COMPILE']}", defconfig]
                rr = subprocess.run(cmd, cwd=uboot_root, env=env, stdout=logf, stderr=subprocess.STDOUT)
                if rr.returncode == 0:
                    cmd = ["make", f"O={bdir}", f"CROSS_COMPILE={env['CROSS_COMPILE']}",
                           f"-j{args.jobs}", "u-boot.bin"]
                    rr = subprocess.run(cmd, cwd=uboot_root, env=env, stdout=logf, stderr=subprocess.STDOUT)
            if rr.returncode != 0:
                print(f"ERROR: {defconfig} 编译失败，见 {blog}", file=sys.stderr)
                print(open(blog, encoding="utf-8", errors="replace").read()[-2000:], file=sys.stderr)
                return 4

            if edition == "probe":
                uimg_name = f"{slug}-{soc_tag}-probe-ro-uboot2026.10-g{rev}.uimg"
                label = f"{slug} PROBE-RO g{rev}"[:31]
            else:
                uimg_name = f"{slug}-{soc_tag}-uboot2026.10-g{rev}.uimg"
                label = f"{slug} {board['soc']} g{rev}"[:31]
            uimg = os.path.join(out_dir, uimg_name)
            subprocess.run([
                os.path.join(bdir, "tools/mkimage"), "-A", "arm64", "-O", "u-boot", "-T", "standalone",
                "-C", "none", "-a", "0x81000000", "-e", "0x81000000", "-n", label,
                "-d", os.path.join(bdir, "u-boot.bin"), uimg,
            ], check=True)
            info = verify_uimage(uimg)
            print(f"[probe-to-uboot] {'体检版' if edition == 'probe' else '正式版'} uImage OK: {uimg} "
                  f"({info['size']} B, headroom {info['headroom']} B, name={info['name']!r})")
            art = {
                "edition": edition,
                "defconfig": f"configs/{defconfig}",
                "uimg": uimg,
                "uimg_sha256": sha256_file(uimg),
                **info,
            }
            if edition == "prod":
                # 正式版: also build the single-binary ARM64 installer (--check / --flash)
                installer = os.path.join(out_dir, f"zwrt-uboot-install-{slug}")
                inst_env = dict(env)
                cc = env.get("CROSS_COMPILE", "")
                if cc:
                    inst_env.setdefault("STRIP", cc + "strip")
                inst_log = os.path.join(out_dir, "build_installer.log")
                inst_cmd = [
                    "bash", os.path.join(uboot_root, "tools/zwrt_zte/build_installer.sh"),
                    "--cc", (cc + "gcc") if cc else "aarch64-linux-gnu-gcc",
                    "--board", slug, "--soc", soc_tag, uimg, installer,
                ]
                with open(inst_log, "w", encoding="utf-8") as logf:
                    rr = subprocess.run(inst_cmd, cwd=uboot_root, env=inst_env, stdout=logf, stderr=subprocess.STDOUT)
                if rr.returncode != 0 or not os.path.isfile(installer):
                    print(f"ERROR: 正式版安装器打包失败，见 {inst_log}", file=sys.stderr)
                    print(open(inst_log, encoding="utf-8", errors="replace").read()[-1500:], file=sys.stderr)
                    return 5
                einfo = verify_arm64_elf(installer)
                art["installer"] = installer
                art["installer_sha256"] = einfo["sha256"]
                art["installer_size"] = einfo["size"]
                print(f"[probe-to-uboot] 安装器 OK: {installer} ({einfo['size']} B, ARM64 static ELF)")
            artifacts.append(art)

    # 4) Report generated board-support files (what to commit / PR)
    board_files = [
        os.path.relpath(dts_path, uboot_root),
        f"board/zte/zx27913x/profiles/{slug}.h",
        f"arch/arm/dts/{board['uboot_dts_stem']}.dts",
        f"configs/zte_{slug}_defconfig",
        f"configs/zte_{slug}_probe_defconfig",
    ]
    if ovr:
        board_files.append(f"tools/zwrt_zte/overrides/{slug}.json")
    summary = {
        "slug": slug,
        "vendor": vendor,
        "model": model,
        "soc": board["soc"],
        "tier": rep["tier"],
        "probe_crc32": rep["verified_crc32"],
        "probe_lines": nlines,
        "dts_file": os.path.relpath(dts_path, uboot_root),
        "generated_board_files": board_files,
        "artifacts": artifacts,
    }
    summary_p = os.path.join(out_dir, "probe-to-uboot-report.json")
    open(summary_p, "w", encoding="utf-8").write(json.dumps(summary, indent=2, ensure_ascii=False) + "\n")
    print(f"[probe-to-uboot] summary: {summary_p}")
    if not args.skip_build:
        print("[probe-to-uboot] 真机验证建议：先用 TTL 串口在原厂 U-Boot 下 `tftpboot 0x81000000 <体检版.uimg>` 纯内存启动（0 写入 Flash），"
              "核对串口横幅/提示符、LED、Reset 键、2.5G/千兆口与 WebUI；正式版安装器先在设备原厂 Linux 上跑 `--check`，"
              "再把备份的 mtd1 拉回电脑后执行 `--flash --backup <path>`。")
    return 0


if __name__ == "__main__":
    sys.exit(main())