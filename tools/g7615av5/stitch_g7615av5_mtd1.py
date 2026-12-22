#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Offline 3 MiB mtd1 Dual-Slot Stitcher & Byte-Level Auditor for ZTE ZXHN G7615AV5 (ZX279133)
Cross-verified against:
  - 38F6CF-ZTEGD7473343/u-boot.bin & env.bin (V3.0.6P1N6, CRC32 0x73476007)
  - g7615-install-uboot-20261214 (@ 0x076e34..0x076e60):
            bootcmd=run o;zxboot
"""

import argparse
import hashlib
import struct
import zlib

MTD1_SIZE   = 0x300000
SLOT_A_OFF  = 0x1c0000
GUARD_1_OFF = 0x200000
SLOT_B_OFF  = 0x220000
GUARD_2_OFF = 0x260000
ENV_OFF     = 0x280000
ENV_SIZE    = 0x020000
TAIL_OFF    = 0x2a0000
SLOT_SIZE   = 0x040000

UBOOT_CHAINLOAD_VARS = {
    "ub_ra":   "nand read 89200000 1c0000 40000",
    "ub_rb":   "nand read 89200000 220000 40000",
    "ub_v":    "bootm start 89200000",
    "ub_l":    "bootm loados",
    "ub_go":   "dcache flush; icache flush; bootm go wps",
    "ub_a":    "run ub_ra ub_v ub_l ub_go",
    "ub_b":    "run ub_rb ub_v ub_l ub_go",
    "ub_boot": "run ub_a; run ub_b",
    "bootcmd": "run ub_boot;zxboot",
}


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def find_unique_g7615ip(buf: bytes, start: int, end: int) -> int:
    hits = []
    for off in range(start, end - 15):
        if (buf[off:off + 8] == b"G7615IP\x00" and buf[off + 8] == 192 and
                buf[off + 9] == 168 and buf[off + 10] <= 254 and buf[off + 11] == 1 and
                buf[off + 12:off + 16] == b"\x00\x00\x00\x00"):
            hits.append(off)
    if len(hits) != 1:
        raise ValueError(f"Expected exactly 1 G7615IP record, found {len(hits)}")
    return hits[0]


def parse_env_128k(env_blob: bytes):
    if len(env_blob) != ENV_SIZE:
        raise ValueError(f"env region must be 128 KiB (got {len(env_blob)} B)")
    stored_crc, = struct.unpack("<I", env_blob[:4])
    calc_crc = zlib.crc32(env_blob[4:]) & 0xffffffff
    if stored_crc != calc_crc:
        raise ValueError(f"Env CRC32 mismatch: stored=0x{stored_crc:08x} calc=0x{calc_crc:08x}")
    kv = []
    for raw in env_blob[4:].split(b"\x00"):
        if not raw or raw[0] == 0xff:
            break
        s = raw.decode("latin1")
        if "=" in s:
            k, v = s.split("=", 1)
            kv.append((k, v))
    return stored_crc, kv


def patch_uimage_ip(uimg: bytes, ip_str: str) -> bytes:
    parts = [int(x) for x in ip_str.split(".")]
    if len(parts) != 4 or parts[0] != 192 or parts[1] != 168 or not (0 <= parts[2] <= 254) or parts[3] != 1:
        raise ValueError(f"Invalid LAN IP {ip_str!r}: must be 192.168.<0..254>.1")
    magic, hcrc, ts, dsize, load, ep, dcrc, os_t, arch, img_t, comp = struct.unpack(">7I4B", uimg[:32])
    if magic != 0x27051956 or load != 0x81000000 or ep != 0x81000000:
        raise ValueError("Invalid ARM64 standalone uImage header (want load=ep=0x81000000)")
    if 64 + dsize > len(uimg) or 64 + dsize > SLOT_SIZE:
        raise ValueError(f"uImage size {64 + dsize} exceeds 256 KiB slot")

    buf = bytearray(uimg[:64 + dsize])
    hit_off = find_unique_g7615ip(buf, 64, 64 + dsize)
    buf[hit_off + 10] = parts[2]

    new_dcrc = zlib.crc32(buf[64:64 + dsize]) & 0xffffffff
    struct.pack_into(">I", buf, 24, new_dcrc)
    struct.pack_into(">I", buf, 4, 0)
    new_hcrc = zlib.crc32(buf[:64]) & 0xffffffff
    struct.pack_into(">I", buf, 4, new_hcrc)
    return bytes(buf) + b"\xff" * (SLOT_SIZE - len(buf))


def build_env_128k(orig_env: bytes) -> bytes:
    _, kv = parse_env_128k(orig_env)
    kept = [(k, v) for (k, v) in kv if k not in UBOOT_CHAINLOAD_VARS]
    for k, v in UBOOT_CHAINLOAD_VARS.items():
        kept.append((k, v))

    body = b"\x00".join(f"{k}={v}".encode("latin1") for k, v in kept) + b"\x00\x00"
    if 4 + len(body) > ENV_SIZE:
        raise ValueError("Env overflow")
    payload = body + b"\x00" * (ENV_SIZE - 4 - len(body))
    crc = zlib.crc32(payload) & 0xffffffff
    return struct.pack("<I", crc) + payload


def stitch(stock_mtd1: bytes, uimg: bytes, ip_str: str) -> bytes:
    if len(stock_mtd1) != MTD1_SIZE:
        raise ValueError(f"Stock u-boot.bin must be 3 MiB ({MTD1_SIZE} B)")
    if stock_mtd1[0x10:0x14] != b"133s" or stock_mtd1[0x20010:0x20014] != b"133s":
        raise ValueError("Stock u-boot.bin lacks ZX279133 '133s' Stage 1/2 headers!")
    if any(b != 0xff for b in stock_mtd1[SLOT_A_OFF:ENV_OFF]):
        raise ValueError("Stock [0x1c0000..0x280000) is not clean 0xFF!")

    slot_blob = patch_uimage_ip(uimg, ip_str)
    new_env = build_env_128k(stock_mtd1[ENV_OFF:ENV_OFF + ENV_SIZE])

    out = bytearray(stock_mtd1)
    out[SLOT_A_OFF:SLOT_A_OFF + SLOT_SIZE] = slot_blob
    out[SLOT_B_OFF:SLOT_B_OFF + SLOT_SIZE] = slot_blob
    out[ENV_OFF:ENV_OFF + ENV_SIZE] = new_env

    assert out[:SLOT_A_OFF] == stock_mtd1[:SLOT_A_OFF], "Immutable factory Stage1/2/Aux modified!"
    assert all(b == 0xff for b in out[GUARD_1_OFF:SLOT_B_OFF]), "Guard band 1 dirty!"
    assert all(b == 0xff for b in out[GUARD_2_OFF:ENV_OFF]), "Guard band 2 dirty!"
    assert out[TAIL_OFF:] == stock_mtd1[TAIL_OFF:], "Tail [0x2a0000..0x300000) modified!"
    return bytes(out)


def verify_slot_uimage(slot_256k: bytes):
    assert len(slot_256k) == SLOT_SIZE
    magic, hcrc, ts, dsize, load, ep, dcrc, os_t, arch, img_t, comp = struct.unpack(">7I4B", slot_256k[:32])
    assert (magic, load, ep, arch, img_t, comp) == (0x27051956, 0x81000000, 0x81000000, 22, 1, 0)
    uimg_len = 64 + dsize
    assert uimg_len <= SLOT_SIZE
    hdr0 = bytearray(slot_256k[:64])
    hdr0[4:8] = b"\x00\x00\x00\x00"
    assert (zlib.crc32(hdr0) & 0xffffffff) == hcrc, "Slot uImage Header CRC32 mismatch"
    assert (zlib.crc32(slot_256k[64:uimg_len]) & 0xffffffff) == dcrc, "Slot uImage Data CRC32 mismatch"
    assert all(b == 0xff for b in slot_256k[uimg_len:]), "Slot tail padding is not pure 0xFF"
    first_insn, = struct.unpack("<I", slot_256k[64:68])
    assert (first_insn >> 26) == 0x05, "First ARM64 instruction is not unconditional B"
    ip_off = find_unique_g7615ip(slot_256k, 64, uimg_len)
    ip_str = ".".join(str(x) for x in slot_256k[ip_off + 8:ip_off + 12])
    name = slot_256k[32:64].split(b"\x00", 1)[0].decode("latin1")
    return {
        "name": name,
        "uimg_len": uimg_len,
        "pad_ff_len": SLOT_SIZE - uimg_len,
        "hcrc": hcrc,
        "dcrc": dcrc,
        "ip_off": ip_off,
        "ip_str": ip_str,
        "first_insn": first_insn,
        "slot_sha256": sha256_hex(slot_256k),
    }


def print_audit_report(stock_mtd1: bytes, out_mtd1: bytes, out_path: str, env_out_path: str = None):
    orig_crc, orig_kv = parse_env_128k(stock_mtd1[ENV_OFF:ENV_OFF + ENV_SIZE])
    new_crc, new_kv = parse_env_128k(out_mtd1[ENV_OFF:ENV_OFF + ENV_SIZE])
    new_map = dict(new_kv)
    for k, v in UBOOT_CHAINLOAD_VARS.items():
        assert new_map.get(k) == v, f"Missing or mismatched dual-slot chainload key {k}"
    for k, v in orig_kv:
        if k not in UBOOT_CHAINLOAD_VARS:
            assert new_map.get(k) == v, f"OEM env key {k} altered!"

    sa = verify_slot_uimage(out_mtd1[SLOT_A_OFF:GUARD_1_OFF])
    sb = verify_slot_uimage(out_mtd1[SLOT_B_OFF:GUARD_2_OFF])
    assert sa == sb, "Slot A and Slot B diverged!"

    head_sha_orig = sha256_hex(stock_mtd1[:SLOT_A_OFF])
    head_sha_new  = sha256_hex(out_mtd1[:SLOT_A_OFF])
    tail_sha_orig = sha256_hex(stock_mtd1[TAIL_OFF:])
    tail_sha_new  = sha256_hex(out_mtd1[TAIL_OFF:])
    assert head_sha_orig == head_sha_new
    assert tail_sha_orig == tail_sha_new

    s1_sz, = struct.unpack("<I", stock_mtd1[0x14:0x18])
    s2_sz, = struct.unpack("<I", stock_mtd1[0x20014:0x20018])

    print("=" * 78)
    print("ZTE ZXHN G7615AV5 (ZX279133) 3 MiB mtd1 DUAL-SLOT STITCH & AUDIT REPORT")
    print("=" * 78)
    print(f"[1] Factory Stage-1/2/Aux Immutable Prefix [0x000000 .. 0x1c0000) (1,835,008 B)")
    print(f"    Stage-1 SPL @ 0x000010 : magic='133s', payload_len=0x{s1_sz:06x} ({s1_sz:,} B)")
    print(f"    Stage-2 BL  @ 0x020010 : magic='133s', payload_len=0x{s2_sz:06x} ({s2_sz:,} B)")
    print(f"    Stock SHA-256          : {head_sha_orig}")
    print(f"    Out   SHA-256          : {head_sha_new}  [100% BIT-IDENTICAL]")
    print(f"[2] Dual Chainload Slots & 128 KiB 0xFF Guard Bands [0x1c0000 .. 0x280000)")
    print(f"    Slot A [0x1c0000..0x200000) : {sa['name']} ({sa['uimg_len']:,} B uImage + {sa['pad_ff_len']:,} B 0xFF)")
    print(f"      Load/Entry=0x81000000 | HCRC=0x{sa['hcrc']:08x} | DCRC=0x{sa['dcrc']:08x} | insn0=0x{sa['first_insn']:08x}")
    print(f"      G7615IP @ +0x{sa['ip_off']:06x} -> {sa['ip_str']} | SHA-256={sa['slot_sha256'][:24]}...")
    print(f"    Guard1 [0x200000..0x220000) : 131,072 / 131,072 bytes == 0xFF  [CLEAN]")
    print(f"    Slot B [0x220000..0x260000) : 100% identical to Slot A (HCRC=0x{sb['hcrc']:08x}, DCRC=0x{sb['dcrc']:08x})")
    print(f"    Guard2 [0x260000..0x280000) : 131,072 / 131,072 bytes == 0xFF  [CLEAN]")
    print(f"[3] Stage-2 Environment [0x280000 .. 0x2a0000) (131,072 B, Little-Endian CRC32)")
    print(f"    Stock Env : CRC32=0x{orig_crc:08x} ({len(orig_kv)} vars, ethaddr={dict(orig_kv).get('ethaddr', 'N/A')})")
    print(f"    New   Env : CRC32=0x{new_crc:08x} ({len(new_kv)} vars, {len(orig_kv) - (1 if 'bootcmd' in dict(orig_kv) else 0)} OEM vars preserved + 9 dual-slot chainload vars)")
    print(f"[4] Factory Tail Region [0x2a0000 .. 0x300000) (393,216 B)")
    print(f"    Tail  SHA-256          : {tail_sha_new}  [100% BIT-IDENTICAL]")
    print(f"[5] Final Output Artifacts")
    print(f"    Stitched 3 MiB mtd1    : {out_path} ({len(out_mtd1):,} B)")
    print(f"    Full mtd1 SHA-256      : {sha256_hex(out_mtd1)}")
    if env_out_path:
        print(f"    Standalone 128K env    : {env_out_path} (131,072 B, CRC32=0x{new_crc:08x})")
    print("=" * 78)


def main():
    ap = argparse.ArgumentParser(description="Stitch & verify G7615AV5 3 MiB dual-slot mtd1 image")
    ap.add_argument("--stock", "--stock-mtd1", dest="stock", required=True,
                    help="Stock 3 MiB mtd1 / u-boot.bin backup (3,145,728 B)")
    ap.add_argument("--uimg", "--payload", dest="uimg", required=True,
                    help="Compiled G7615AV5 uImage (<= 256 KiB)")
    ap.add_argument("--ip", default="192.168.1.1",
                    help="Recovery LAN IP (192.168.<0..254>.1, default: 192.168.1.1)")
    ap.add_argument("--out", "--out-mtd1", dest="out", required=True,
                    help="Output 3 MiB dual-slot mtd1 image")
    ap.add_argument("--out-env", dest="out_env", default=None,
                    help="Optional path to also export standalone 128 KiB CRC32-signed env.bin")
    args = ap.parse_args()

    stock_bytes = open(args.stock, "rb").read()
    uimg_bytes = open(args.uimg, "rb").read()
    res = stitch(stock_bytes, uimg_bytes, args.ip)
    open(args.out, "wb").write(res)
    if args.out_env:
        open(args.out_env, "wb").write(res[ENV_OFF:ENV_OFF + ENV_SIZE])
    print_audit_report(stock_bytes, res, args.out, args.out_env)


if __name__ == "__main__":
    main()
