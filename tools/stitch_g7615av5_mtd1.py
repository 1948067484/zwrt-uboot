#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Dynamic-Verifying 3 MiB mtd1 Dual-Slot Chainload Stitcher & Pre-Flash Auditor
for ZWRT ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) Boards.

Anti-Brick Fail-Closed Guarantees:
  1. Dynamically parses Stage-1 (@ 0x000010) and Stage-2 (@ 0x020010 / 0x040010)
     '133s' / '132s' headers and verifies `stage2_end <= 0x1c0000` (SLOT_A_OFF).
  2. Auto-discovers and verifies the exact Little-Endian CRC32 Stage-2 U-Boot
     environment partition (`0x280000` 128 KiB default, or detected 64K/128K/256K).
  3. Verifies `[0x1c0000 .. env_off)` is EITHER pure 0xFF (virgin factory mtd1)
     OR contains ONLY existing 0x27051956 (load=ep=0x81000000) chainload slots at
     0x1c0000 / 0x220000 with clean 0xFF guard bands — refusing immediately if any
     factory code or unknown non-0xFF bytes exist in `[0x1c0000 .. env_off)`.
  4. Supports `--inspect-only` to audit any ZTE factory mtd1 backup before stitching.
"""

import argparse
import hashlib
import struct
import sys
import zlib

MTD1_SIZE   = 0x300000
SLOT_A_OFF  = 0x1c0000
GUARD_1_OFF = 0x200000
SLOT_B_OFF  = 0x220000
GUARD_2_OFF = 0x260000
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
        if (
            buf[off:off + 8] == b"G7615IP\x00"
            and buf[off + 8] == 192
            and buf[off + 9] == 168
            and buf[off + 10] <= 254
            and buf[off + 11] == 1
            and buf[off + 12:off + 16] == b"\x00\x00\x00\x00"
        ):
            hits.append(off)
    if len(hits) != 1:
        raise ValueError(f"Expected exactly 1 G7615IP record, found {len(hits)}")
    return hits[0]


def inspect_factory_mtd1(mtd1: bytes) -> dict:
    if len(mtd1) < 0x2a0000 or (len(mtd1) & 0x1ffff) != 0:
        raise ValueError(f"mtd1 backup size {len(mtd1)} B invalid (expected 3 MiB = 3,145,728 B)")

    s1_magic = mtd1[0x10:0x14]
    if s1_magic not in (b"133s", b"132s"):
        raise ValueError(f"Unrecognized Stage-1 magic @ 0x10: {s1_magic!r} (expected b'133s' or b'132s')")
    s1_len, = struct.unpack("<I", mtd1[0x14:0x18])

    s2_off = None
    for cand in (0x20000, 0x40000):
        if mtd1[cand + 0x10:cand + 0x14] in (b"133s", b"132s"):
            s2_off = cand
            break
    if s2_off is None:
        raise ValueError("Could not locate Stage-2 '133s'/'132s' header @ 0x20010 or 0x40010!")
    s2_magic = mtd1[s2_off + 0x10:s2_off + 0x14]
    s2_len, = struct.unpack("<I", mtd1[s2_off + 0x14:s2_off + 0x18])
    s2_end = s2_off + 0x200 + s2_len

    # Last non-0xFF byte before 0x1c0000
    last_factory_used = s2_off
    for pos in range(SLOT_A_OFF - 1, s2_off, -1):
        if mtd1[pos] != 0xff:
            last_factory_used = pos + 1
            break

    if s2_end > SLOT_A_OFF or last_factory_used > SLOT_A_OFF:
        raise ValueError(
            f"FAIL-CLOSED: Factory Stage-2/Aux extends to 0x{max(s2_end, last_factory_used):06x} (> 0x1c0000)!"
        )

    # Auto-detect CRC32-verified Stage-2 U-Boot environment block
    env_off, env_sz, env_crc, env_kv = None, None, None, None
    for cand_off in range(0x260000, len(mtd1) - 0x10000 + 1, 0x20000):
        for cand_sz in (0x20000, 0x10000, 0x40000):
            if cand_off + cand_sz > len(mtd1):
                continue
            blob = mtd1[cand_off:cand_off + cand_sz]
            scrc, = struct.unpack("<I", blob[:4])
            ccrc = zlib.crc32(blob[4:]) & 0xffffffff
            if scrc == ccrc and b"=" in blob[4:256]:
                kv = []
                for raw in blob[4:].split(b"\x00"):
                    if not raw or raw[0] == 0xff:
                        break
                    s = raw.decode("latin1")
                    if "=" in s:
                        kv.append(tuple(s.split("=", 1)))
                if any(k in ("bootcmd", "baudrate", "bootdelay") for k, _ in kv):
                    env_off, env_sz, env_crc, env_kv = cand_off, cand_sz, scrc, kv
                    break
        if env_off is not None:
            break

    if env_off is None or env_off < GUARD_2_OFF + 0x20000:
        raise ValueError(
            "FAIL-CLOSED: No valid CRC32-verified Stage-2 U-Boot environment found at >= 0x280000!"
        )

    # Verify [0x1c0000 .. env_off) is clean 0xFF or prior valid 0x81000000 chainload slots
    slot_region_state = "virgin-0xff"
    if any(b != 0xff for b in mtd1[SLOT_A_OFF:env_off]):
        # Check if 0x1c0000 and/or 0x220000 hold existing 0x27051956 @ 0x81000000 uImage slots
        for g_s, g_e in ((GUARD_1_OFF, SLOT_B_OFF), (GUARD_2_OFF, env_off)):
            if any(b != 0xff for b in mtd1[g_s:g_e]):
                raise ValueError(
                    f"FAIL-CLOSED: Non-0xFF factory data detected in guard band [0x{g_s:06x}..0x{g_e:06x})!"
                )
        for s_off in (SLOT_A_OFF, SLOT_B_OFF):
            chunk = mtd1[s_off:s_off + SLOT_SIZE]
            if all(b == 0xff for b in chunk):
                continue
            mg, _, _, dsz, ld, ep, _ = struct.unpack(">7I", chunk[:28])
            if mg != 0x27051956 or ld != 0x81000000 or ep != 0x81000000 or 64 + dsz > SLOT_SIZE:
                raise ValueError(
                    f"FAIL-CLOSED: Unknown non-0xFF data @ 0x{s_off:06x} (magic=0x{mg:08x}) — refusing to overwrite!"
                )
        slot_region_state = "existing-chainload-slots"

    return {
        "mtd1_size": len(mtd1),
        "s1_magic": s1_magic.decode("latin1"),
        "s1_len": s1_len,
        "s2_off": s2_off,
        "s2_magic": s2_magic.decode("latin1"),
        "s2_len": s2_len,
        "s2_end": s2_end,
        "last_factory_used": last_factory_used,
        "slot_region_state": slot_region_state,
        "env_off": env_off,
        "env_size": env_sz,
        "env_crc": env_crc,
        "env_kv": env_kv,
    }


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


def build_env_blob(kv_orig: list, env_size: int) -> bytes:
    kept = [(k, v) for (k, v) in kv_orig if k not in UBOOT_CHAINLOAD_VARS]
    for k, v in UBOOT_CHAINLOAD_VARS.items():
        kept.append((k, v))
    body = b"\x00".join(f"{k}={v}".encode("latin1") for k, v in kept) + b"\x00\x00"
    if 4 + len(body) > env_size:
        raise ValueError("Env overflow")
    payload = body + b"\x00" * (env_size - 4 - len(body))
    crc = zlib.crc32(payload) & 0xffffffff
    return struct.pack("<I", crc) + payload


def verify_slot_uimage(slot_256k: bytes) -> dict:
    assert len(slot_256k) == SLOT_SIZE
    magic, hcrc, ts, dsize, load, ep, dcrc, os_t, arch, img_t, comp = struct.unpack(">7I4B", slot_256k[:32])
    assert (magic, load, ep, arch, img_t, comp) == (0x27051956, 0x81000000, 0x81000000, 22, 1, 0)
    uimg_len = 64 + dsize
    assert uimg_len <= SLOT_SIZE
    hdr0 = bytearray(slot_256k[:64])
    hdr0[4:8] = b"\x00\x00\x00\x00"
    assert (zlib.crc32(hdr0) & 0xffffffff) == hcrc
    assert (zlib.crc32(slot_256k[64:uimg_len]) & 0xffffffff) == dcrc
    assert all(b == 0xff for b in slot_256k[uimg_len:])
    first_insn, = struct.unpack("<I", slot_256k[64:68])
    assert (first_insn >> 26) == 0x05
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


def stitch_mtd1(stock_mtd1: bytes, uimg: bytes, ip_str: str):
    meta = inspect_factory_mtd1(stock_mtd1)
    env_off = meta["env_off"]
    env_sz  = meta["env_size"]
    tail_off = env_off + env_sz

    slot_blob = patch_uimage_ip(uimg, ip_str)
    new_env   = build_env_blob(meta["env_kv"], env_sz)

    out = bytearray(stock_mtd1)
    out[SLOT_A_OFF:GUARD_1_OFF] = b"\xff" * SLOT_SIZE
    out[GUARD_1_OFF:SLOT_B_OFF] = b"\xff" * (SLOT_B_OFF - GUARD_1_OFF)
    out[SLOT_B_OFF:GUARD_2_OFF] = b"\xff" * SLOT_SIZE
    out[GUARD_2_OFF:env_off]    = b"\xff" * (env_off - GUARD_2_OFF)

    out[SLOT_A_OFF:SLOT_A_OFF + SLOT_SIZE] = slot_blob
    out[SLOT_B_OFF:SLOT_B_OFF + SLOT_SIZE] = slot_blob
    out[env_off:tail_off] = new_env

    assert out[:SLOT_A_OFF] == stock_mtd1[:SLOT_A_OFF], "Immutable factory Stage-1/2 prefix modified!"
    assert all(b == 0xff for b in out[GUARD_1_OFF:SLOT_B_OFF]), "Guard band 1 dirty!"
    assert all(b == 0xff for b in out[GUARD_2_OFF:env_off]), "Guard band 2 dirty!"
    assert out[tail_off:] == stock_mtd1[tail_off:], "Factory tail modified!"

    sa = verify_slot_uimage(bytes(out[SLOT_A_OFF:GUARD_1_OFF]))
    sb = verify_slot_uimage(bytes(out[SLOT_B_OFF:GUARD_2_OFF]))
    assert sa == sb
    return bytes(out), meta, sa


def main():
    ap = argparse.ArgumentParser(description="Dynamic-verifying ZTE ZX27913x mtd1 dual-slot stitcher & auditor")
    ap.add_argument("--stock", "--stock-mtd1", dest="stock", required=True, help="Factory mtd1 / u-boot.bin backup")
    ap.add_argument("--inspect-only", action="store_true", help="Inspect & verify factory mtd1 layout without writing")
    ap.add_argument("--uimg", "--payload", dest="uimg", default=None, help="Target board .uimg (<= 256 KiB)")
    ap.add_argument("--ip", default="192.168.1.1", help="Recovery LAN IP (192.168.<0..254>.1)")
    ap.add_argument("--out", "--out-mtd1", dest="out", default=None, help="Output stitched mtd1 binary")
    ap.add_argument("--out-env", dest="out_env", default=None, help="Optional standalone CRC32-signed env binary")
    args = ap.parse_args()

    stock_bytes = open(args.stock, "rb").read()
    meta = inspect_factory_mtd1(stock_bytes)
    print(
        f"[mtd1-inspect] PASS: size=0x{meta['mtd1_size']:x} | Stage1='{meta['s1_magic']}'(0x{meta['s1_len']:x}) | "
        f"Stage2@0x{meta['s2_off']:x}='{meta['s2_magic']}'(end=0x{meta['s2_end']:x}, last_used=0x{meta['last_factory_used']:x} <= 0x1c0000) | "
        f"slots={meta['slot_region_state']} | env@0x{meta['env_off']:x}(0x{meta['env_size']:x} B, CRC32=0x{meta['env_crc']:08x}, {len(meta['env_kv'])} vars)"
    )
    if args.inspect_only:
        return

    if not args.uimg or not args.out:
        ap.error("--uimg and --out are required unless --inspect-only is set")

    uimg_bytes = open(args.uimg, "rb").read()
    out_bytes, meta, sa = stitch_mtd1(stock_bytes, uimg_bytes, args.ip)
    open(args.out, "wb").write(out_bytes)
    if args.out_env:
        eo, es = meta["env_off"], meta["env_size"]
        open(args.out_env, "wb").write(out_bytes[eo:eo + es])
    print(
        f"[mtd1-stitch]  OK: {sa['name']} ({sa['uimg_len']:,} B, HCRC=0x{sa['hcrc']:08x}, DCRC=0x{sa['dcrc']:08x}, IP={sa['ip_str']}) "
        f"-> {args.out} (SHA256={sha256_hex(out_bytes)})"
    )


if __name__ == "__main__":
    main()
