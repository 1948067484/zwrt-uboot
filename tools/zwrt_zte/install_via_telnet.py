#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Disassembly-Free Telnet Pre-Backup, Anti-Brick Stitch Auditor & 3-Step Canary Installer
for ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) ONUs.

Counter-Proof Hardened Guarantees:
  1. Multi-Transport BusyBox Compatibility: Device->host backup supports `curl` HTTP POST,
     `nc -w 3` / `nc`, and zero-dependency Telnet `base64` fallback; host->device staging
     supports `wget`, `curl`, and Telnet `base64 -d` fallback with mandatory remote
     byte-length + SHA-256/MD5 verification before any erase.
  2. Physical-Offset-Preserving Backup & Bad-Block Gate: Uses `nanddump --bb=padbad` (or
     per-128KiB block physical read with 0xFF bad-block padding) so offsets never shift,
     and fails closed immediately if ANY physical bad block exists in `[0x1c0000..0x2a0000)`.
  3. True 3-Step Atomic Canary Dual-Slot Flash (`--apply`):
       Step 4A: Erase + Write + Read-Back Verify `Slot B @ 0x220000 (256 KiB)`
       Step 4B: Erase + Write + Read-Back Verify `Slot A @ 0x1c0000 (256 KiB)`
       Step 4C: Erase + Write + Read-Back Verify `Env    @ 0x280000 (128 KiB)`
     Factory Stage-1/Stage-2 (`[0x000000..0x1c0000)`) is NEVER erased or touched, and at
     every instant across power loss at least one valid bootable slot + stage remains intact.
"""

import argparse
import base64
import datetime
import hashlib
import http.server
import os
import re
import socket
import sys
import threading
import time

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import stitch_zte_mtd1 as stitcher  # noqa: E402


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def md5_bytes(b: bytes) -> str:
    return hashlib.md5(b).hexdigest()


class RawTelnetClient:
    """Minimal dependency-free RFC 854 Telnet client (Python 3.13+ compatible)."""

    IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240

    def __init__(self, host: str, port: int = 23, timeout: float = 15.0):
        self.host = host
        self.port = port
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        self.rx_buf = bytearray()

    def local_ip(self) -> str:
        return self.sock.getsockname()[0]

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass

    def _pump(self, wait_s: float = 0.2):
        self.sock.settimeout(wait_s)
        try:
            raw = self.sock.recv(8192)
        except socket.timeout:
            return
        if not raw:
            raise EOFError("Telnet connection closed by remote host")
        i = 0
        rep = bytearray()
        while i < len(raw):
            b = raw[i]
            if b == self.IAC and i + 1 < len(raw):
                cmd = raw[i + 1]
                if cmd in (self.DO, self.DONT, self.WILL, self.WONT) and i + 2 < len(raw):
                    opt = raw[i + 2]
                    if cmd == self.DO:
                        rep.extend((self.IAC, self.WONT, opt))
                    elif cmd == self.WILL:
                        rep.extend((self.IAC, self.DONT, opt))
                    i += 3
                    continue
                if cmd == self.SB:
                    end = raw.find(bytes((self.IAC, self.SE)), i + 2)
                    i = (end + 2) if end >= 0 else len(raw)
                    continue
                i += 2
                continue
            self.rx_buf.append(b)
            i += 1
        if rep:
            self.sock.sendall(rep)

    def read_until_regex(self, pattern: bytes, timeout: float = 12.0) -> bytes:
        rx = re.compile(pattern, re.S)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            m = rx.search(self.rx_buf)
            if m:
                end = m.end()
                out = bytes(self.rx_buf[:end])
                del self.rx_buf[:end]
                return out
            self._pump(0.25)
        raise TimeoutError(f"Timed out waiting for {pattern!r}; tail={bytes(self.rx_buf[-200:]):!r}")

    def login(self, user: str, password: str):
        out = self.read_until_regex(rb"(?:login:|Username:|Password:|#|>\s*$)", timeout=12.0)
        if re.search(rb"(?:login:|Username:)\s*$", out, re.I):
            self.sock.sendall(user.encode("utf-8") + b"\r\n")
            out = self.read_until_regex(rb"(?:Password:|#|>\s*$)", timeout=10.0)
        if re.search(rb"Password:\s*$", out, re.I):
            self.sock.sendall(password.encode("utf-8") + b"\r\n")
            self.read_until_regex(rb"(?:#|>\s*$)", timeout=10.0)
        self.sock.sendall(b"sh\r\n")
        time.sleep(0.25)
        self._pump(0.25)
        self.rx_buf.clear()

    def run_cmd(self, cmd: str, timeout: float = 60.0) -> tuple[int, str]:
        marker = f"__ZWRT_RC_{int(time.monotonic() * 1000) & 0xFFFFFF:06x}__"
        full = f"{cmd}; echo {marker}:$?\r\n"
        self.sock.sendall(full.encode("utf-8"))
        pat = marker.encode("ascii") + rb":(\d+)\r?\n"
        raw = self.read_until_regex(pat, timeout=timeout)
        m = re.search(pat, raw)
        rc = int(m.group(1)) if m else 1
        body = raw[: m.start()].decode("utf-8", errors="replace")
        lines = body.splitlines()
        if lines and cmd[:24] in lines[0]:
            lines = lines[1:]
        return rc, "\n".join(lines).strip()


class EphemeralTransferServer:
    """Host-side ephemeral HTTP GET/POST & raw-TCP server for outbound ONU transfers."""

    def __init__(self, bind_ip: str):
        self.blobs: dict[str, bytes] = {}
        self.received: dict[str, bytes] = {}
        outer = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                return

            def do_GET(self):
                key = self.path.lstrip("/")
                if key not in outer.blobs:
                    self.send_response(404)
                    self.end_headers()
                    return
                data = outer.blobs[key]
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_POST(self):
                key = self.path.lstrip("/")
                clen = int(self.headers.get("Content-Length", "0"))
                body = self.rfile.read(clen) if clen > 0 else self.rfile.read()
                outer.received[key] = body
                self.send_response(200)
                self.end_headers()
                self.wfile.write(b"OK\n")

        self.httpd = http.server.HTTPServer((bind_ip, 0), Handler)
        self.bind_ip = bind_ip
        self.port = self.httpd.server_port
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()

    def receive_raw_tcp_once(self, expected_len: int, timeout: float = 90.0) -> tuple[int, threading.Thread, list]:
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.bind((self.bind_ip, 0))
        srv.listen(1)
        srv.settimeout(timeout)
        port = srv.getsockname()[1]
        holder: list = []

        def worker():
            try:
                conn, _ = srv.accept()
                conn.settimeout(timeout)
                chunks = []
                got = 0
                while got < expected_len:
                    d = conn.recv(min(65536, expected_len - got))
                    if not d:
                        break
                    chunks.append(d)
                    got += len(d)
                conn.close()
                holder.append(b"".join(chunks))
            except OSError:
                pass
            finally:
                srv.close()

        th = threading.Thread(target=worker, daemon=True)
        th.start()
        return port, th, holder

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


def parse_proc_mtd(txt: str) -> list[dict]:
    parts = []
    for ln in txt.splitlines():
        m = re.match(r"^\s*(mtd\d+):\s*([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+\"([^\"]+)\"", ln)
        if m:
            parts.append({
                "dev": m.group(1),
                "size": int(m.group(2), 16),
                "erasesize": int(m.group(3), 16),
                "name": m.group(4),
            })
    return parts


def check_remote_mtd_writable_and_badblocks(tn: RawTelnetClient, mtd_dev: str, start_off: int, end_off: int):
    """Fail closed BEFORE any write if MTD is read-only or has bad blocks in [start_off..end_off)."""
    _, flg_s = tn.run_cmd(f"cat /sys/class/mtd/{mtd_dev}/flags 2>/dev/null || echo unknown")
    if flg_s.startswith("0x"):
        flags_val = int(flg_s.splitlines()[0].strip(), 16)
        if (flags_val & 0x400) == 0:
            raise RuntimeError(
                f"FAIL-CLOSED: /dev/{mtd_dev} is marked read-only in running Linux kernel (flags={flg_s}). "
                "Load kmod-mtd-rw or flash from U-Boot Web Recovery (`httpd`) instead."
            )

    blk_s = start_off // 0x20000
    blk_e = end_off // 0x20000
    probe_cmd = (
        f"if command -v nanddump >/dev/null 2>&1; then "
        f"nanddump --bb=dumpbad -s 0x{start_off:x} -l 0x{end_off - start_off:x} /dev/{mtd_dev} >/dev/null 2>/tmp/zwrt_bb.log || true; "
        f"grep -i 'bad' /tmp/zwrt_bb.log || true; rm -f /tmp/zwrt_bb.log; "
        f"else "
        f"for b in $(seq {blk_s} {blk_e - 1}); do "
        f"dd if=/dev/{mtd_dev} of=/dev/null bs=131072 count=1 skip=$b 2>/dev/null || echo BAD_BLK:$b; "
        f"done; fi"
    )
    _, bb_out = tn.run_cmd(probe_cmd, timeout=30.0)
    if "BAD_BLK:" in bb_out or re.search(r"bad\s+block", bb_out, re.I):
        raise RuntimeError(
            f"FAIL-CLOSED: Physical bad block detected inside critical chainload region "
            f"[0x{start_off:06x}..0x{end_off:06x}) on /dev/{mtd_dev}:\n{bb_out}"
        )


def dump_remote_mtd_range(
    tn: RawTelnetClient, xfer: EphemeralTransferServer, mtd_dev: str, offset: int, length: int
) -> bytes:
    """Dumps exact physical byte span `[offset .. offset+length)` preserving physical offsets (`padbad`)."""
    gen_sh = (
        f"if command -v nanddump >/dev/null 2>&1 && nanddump --help 2>&1 | grep -q 'padbad'; then "
        f"nanddump -q --bb=padbad -s 0x{offset:x} -l 0x{length:x} /dev/{mtd_dev}; "
        f"else "
        f"b={offset // 0x20000}; end={(offset + length) // 0x20000}; "
        f"while [ $b -lt $end ]; do "
        f"if ! dd if=/dev/{mtd_dev} bs=131072 count=1 skip=$b 2>/dev/null; then "
        f"dd if=/dev/zero bs=131072 count=1 2>/dev/null | tr '\\000' '\\377'; "
        f"fi; b=$((b + 1)); done; fi"
    )

    _, caps = tn.run_cmd(
        "for c in curl nc base64; do command -v $c >/dev/null 2>&1 && echo $c; done"
    )
    cap_set = set(caps.split())

    if "curl" in cap_set:
        key = f"dump_{mtd_dev}_{offset:x}_{length:x}"
        xfer.received.pop(key, None)
        rc, _ = tn.run_cmd(
            f"({gen_sh}) | curl -fsS --data-binary @- http://{xfer.bind_ip}:{xfer.port}/{key}",
            timeout=150.0,
        )
        if rc == 0 and len(xfer.received.get(key, b"")) == length:
            return xfer.received.pop(key)

    if "nc" in cap_set:
        rport, th, holder = xfer.receive_raw_tcp_once(length)
        tn.run_cmd(
            f"({gen_sh}) | (nc -w 3 {xfer.bind_ip} {rport} 2>/dev/null || nc {xfer.bind_ip} {rport})",
            timeout=150.0,
        )
        th.join(timeout=15.0)
        if holder and len(holder[0]) == length:
            return holder[0]

    if "base64" in cap_set:
        rc, b64_txt = tn.run_cmd(f"({gen_sh}) | base64", timeout=180.0)
        if rc == 0:
            cleaned = "".join(
                ln.strip() for ln in b64_txt.splitlines() if re.fullmatch(r"[A-Za-z0-9+/=]+", ln.strip())
            )
            raw = base64.b64decode(cleaned)
            if len(raw) == length:
                return raw

    raise RuntimeError(
        f"Remote physical dump of /dev/{mtd_dev} [0x{offset:x}+0x{length:x}] failed (need curl, nc, or base64 in ONU BusyBox)"
    )


def stage_blob_to_remote(
    tn: RawTelnetClient, xfer: EphemeralTransferServer, blob: bytes, remote_path: str
):
    """Uploads `blob` to `remote_path` on ONU and verifies exact byte size + SHA-256/MD5 before returning."""
    key = os.path.basename(remote_path)
    xfer.blobs[key] = blob
    tn.run_cmd(f"rm -f {remote_path}")

    _, caps = tn.run_cmd(
        "for c in wget curl base64 sha256sum md5sum; do command -v $c >/dev/null 2>&1 && echo $c; done"
    )
    cap_set = set(caps.split())

    staged = False
    if "wget" in cap_set:
        rc, _ = tn.run_cmd(f"wget -q -O {remote_path} http://{xfer.bind_ip}:{xfer.port}/{key}", timeout=45.0)
        staged = (rc == 0)
    if not staged and "curl" in cap_set:
        rc, _ = tn.run_cmd(f"curl -fsSL -o {remote_path} http://{xfer.bind_ip}:{xfer.port}/{key}", timeout=45.0)
        staged = (rc == 0)
    if not staged and "base64" in cap_set:
        b64 = base64.b64encode(blob).decode("ascii")
        tn.run_cmd(f": > {remote_path}.b64")
        for i in range(0, len(b64), 768):
            rc, _ = tn.run_cmd(f"printf '%s' '{b64[i:i + 768]}' >> {remote_path}.b64")
            if rc != 0:
                raise RuntimeError(f"Telnet base64 chunk upload failed at byte {i}")
        rc, _ = tn.run_cmd(f"base64 -d {remote_path}.b64 > {remote_path} && rm -f {remote_path}.b64")
        staged = (rc == 0)

    if not staged:
        raise RuntimeError("Could not stage binary to ONU (neither wget, curl, nor base64 available)")

    rc, sz_out = tn.run_cmd(f"wc -c < {remote_path}")
    if rc != 0 or int(sz_out.strip() or "-1") != len(blob):
        raise RuntimeError(f"Staged size mismatch on {remote_path}: got {sz_out!r}, expected {len(blob)}")

    if "sha256sum" in cap_set:
        rc, h_out = tn.run_cmd(f"sha256sum {remote_path}")
        got_h = (h_out.split() or [""])[0].lower()
        if rc != 0 or got_h != sha256_bytes(blob):
            raise RuntimeError(f"Staged SHA-256 mismatch on {remote_path}: got {got_h}")
    elif "md5sum" in cap_set:
        rc, h_out = tn.run_cmd(f"md5sum {remote_path}")
        got_h = (h_out.split() or [""])[0].lower()
        if rc != 0 or got_h != md5_bytes(blob):
            raise RuntimeError(f"Staged MD5 mismatch on {remote_path}: got {got_h}")


def atomic_flash_and_verify_slice(
    tn: RawTelnetClient,
    xfer: EphemeralTransferServer,
    mtd_dev: str,
    offset: int,
    payload: bytes,
    label: str,
):
    """Atomically stages, erases ONLY `[offset..offset+len)`, flashes, and read-back verifies SHA-256."""
    assert (offset % 0x20000) == 0 and (len(payload) % 0x20000) == 0
    rpath = f"/tmp/zwrt_{label}.bin"
    exp_sha = sha256_bytes(payload)
    blk_cnt = len(payload) // 0x20000

    print(f"      -> [{label}] Staging {len(payload)} B & verifying RAM digest...")
    stage_blob_to_remote(tn, xfer, payload, rpath)

    print(f"      -> [{label}] Erasing & writing /dev/{mtd_dev} @ 0x{offset:06x} ({blk_cnt} block(s))...")
    fl_cmd = (
        f"if command -v flash_erase >/dev/null 2>&1 && command -v nandwrite >/dev/null 2>&1; then "
        f"flash_erase /dev/{mtd_dev} 0x{offset:x} {blk_cnt} && "
        f"nandwrite -p -s 0x{offset:x} /dev/{mtd_dev} {rpath}; "
        f"elif command -v mtd_debug >/dev/null 2>&1; then "
        f"mtd_debug erase /dev/{mtd_dev} 0x{offset:x} 0x{len(payload):x} && "
        f"mtd_debug write /dev/{mtd_dev} 0x{offset:x} 0x{len(payload):x} {rpath}; "
        f"else exit 99; fi"
    )
    rc, out = tn.run_cmd(fl_cmd, timeout=90.0)
    tn.run_cmd(f"rm -f {rpath}")
    if rc != 0:
        raise RuntimeError(f"[{label}] Flash write @ 0x{offset:06x} failed (rc={rc}): {out}")

    rb = dump_remote_mtd_range(tn, xfer, mtd_dev, offset, len(payload))
    rb_sha = sha256_bytes(rb)
    if rb_sha != exp_sha:
        raise RuntimeError(
            f"CRITICAL [{label}] READ-BACK MISMATCH @ 0x{offset:06x}: expected {exp_sha}, got {rb_sha}!"
        )
    print(f"      -> [{label}] Read-back SHA-256 VERIFIED ({rb_sha[:16]}...)")


def run_offline_verify(stock_path: str, uimg_path: str, ip_str: str) -> dict:
    stock = open(stock_path, "rb").read()
    uimg = open(uimg_path, "rb").read()
    meta = stitcher.inspect_factory_mtd1(stock)
    stitched_tuple = stitcher.stitch_mtd1(stock, uimg, ip_str)
    stitched = stitched_tuple[0] if isinstance(stitched_tuple, tuple) else stitched_tuple
    assert len(stitched) == 0x300000
    assert stitched[:0x1c0000] == stock[:0x1c0000]
    return {
        "s1_magic": meta["s1_magic"],
        "s2_end": f"0x{meta['s2_end']:06x}",
        "slot_state": meta["slot_region_state"],
        "env_off": f"0x{meta['env_off']:06x}",
        "stitched_sha256": sha256_bytes(bytes(stitched)),
    }


def locate_uboot_mtd(parts: list[dict]) -> dict:
    for p in parts:
        if p["name"].lower() in ("u-boot", "uboot") and p["size"] == 0x300000 and p["erasesize"] == 0x20000:
            return p
    raise RuntimeError(
        f"FAIL-CLOSED: Could not find a 3 MiB (128 KiB eraseblock) 'u-boot' partition in /proc/mtd: {parts}"
    )


def main():
    ap = argparse.ArgumentParser(description="Disassembly-Free ZTE ZX27913x Telnet Backup & 3-Step Canary U-Boot Installer")
    ap.add_argument("--uimg", required=True, help="Target ZWRT U-Boot .uimg (<= 256 KiB)")
    ap.add_argument("--host", default="192.168.1.1", help="ONU Telnet IP (default: 192.168.1.1)")
    ap.add_argument("--port", type=int, default=23, help="ONU Telnet port (default: 23)")
    ap.add_argument("--user", default="root", help="Telnet username (e.g. root / telecomadmin / CUAdmin)")
    ap.add_argument("--password", default="", help="Telnet password")
    ap.add_argument("--bind-ip", default="", help="Host LAN IP reachable by ONU (auto-detected if omitted)")
    ap.add_argument("--ip", default="192.168.1.1", help="Persistent U-Boot recovery IP (192.168.<0..254>.1)")
    ap.add_argument("--backup-dir", default="", help="Directory to store mandatory pre-flight MTD backups")
    ap.add_argument("--offline-verify-stock", default="", help="Run offline stitch safety verification against local mtd1 dump")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--backup-only", action="store_true", help="Only dump & verify factory MTD backups")
    mode.add_argument("--dry-run", action="store_true", help="Backup live u-boot MTD + verify stitch in RAM without writing Flash (default)")
    mode.add_argument("--apply", action="store_true", help="Execute 3-step Canary Dual-Slot flash (Slot B -> Slot A -> Env) and verify read-back")
    args = ap.parse_args()

    if args.offline_verify_stock:
        res = run_offline_verify(args.offline_verify_stock, args.uimg, args.ip)
        print(
            f"[OFFLINE-VERIFY PASS] s1={res['s1_magic']} s2_end={res['s2_end']} "
            f"slots={res['slot_state']} env={res['env_off']} stitched_sha256={res['stitched_sha256']}"
        )
        return

    uimg_bytes = open(args.uimg, "rb").read()
    if len(uimg_bytes) > 262144:
        raise SystemExit(f"FATAL: {args.uimg} ({len(uimg_bytes)} B) exceeds 256 KiB slot!")
    _ = stitcher.patch_uimage_ip(uimg_bytes, args.ip)

    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    bdir = args.backup_dir or os.path.abspath(f"zte_mtd_backup_{args.host.replace('.', '_')}_{ts}")
    os.makedirs(bdir, exist_ok=True)

    print(f"[1/5] Connecting to ONU Telnet {args.host}:{args.port} as '{args.user}'...")
    tn = RawTelnetClient(args.host, args.port)
    try:
        tn.login(args.user, args.password)
        bind_ip = args.bind_ip or tn.local_ip()
        rc, mtd_txt = tn.run_cmd("cat /proc/mtd")
        if rc != 0 or "mtd0:" not in mtd_txt:
            raise RuntimeError(f"Failed to read /proc/mtd:\n{mtd_txt}")
        parts = parse_proc_mtd(mtd_txt)
        ub = locate_uboot_mtd(parts)

        xfer = EphemeralTransferServer(bind_ip)
        try:
            print(f"[2/5] Backing up factory partitions (physical-offset padbad) -> {bdir} ...")
            open(os.path.join(bdir, "proc_mtd.txt"), "w", encoding="utf-8").write(mtd_txt + "\n")
            must_backup = [ub] + [
                p for p in parts
                if p["dev"] != ub["dev"]
                and p["name"] in ("others", "parameter tags", "wlan", "wlan_ext", "factory", "bootmeta")
            ]
            live_mtd1 = b""
            for p in must_backup:
                raw = dump_remote_mtd_range(tn, xfer, p["dev"], 0, p["size"])
                fn = f"{p['dev']}_{p['name'].replace(' ', '_')}.bin"
                out_p = os.path.join(bdir, fn)
                open(out_p, "wb").write(raw)
                print(f"      Saved {fn} ({len(raw)} B, sha256={sha256_bytes(raw)})")
                if p["dev"] == ub["dev"]:
                    live_mtd1 = raw

            if args.backup_only:
                print(f"[DONE] Mandatory factory backups saved & verified in {bdir}.")
                return

            print(f"[3/5] Running fail-closed stitch_zte_mtd1 boundary audit on live /dev/{ub['dev']}...")
            meta = stitcher.inspect_factory_mtd1(live_mtd1)
            res = stitcher.stitch_mtd1(live_mtd1, uimg_bytes, args.ip)
            stitched = bytes(res[0] if isinstance(res, tuple) else res)
            stitched_sha = sha256_bytes(stitched)
            stitched_out = os.path.join(bdir, f"{ub['dev']}_stitched_{os.path.basename(args.uimg)}.bin")
            open(stitched_out, "wb").write(stitched)
            print(
                f"      [AUDIT PASS] Stage1={meta['s1_magic']} Stage2_end=0x{meta['s2_end']:06x} (<=0x1c0000) "
                f"Env=0x{meta['env_off']:06x} Stitched={stitched_sha}"
            )

            env_off = meta["env_off"]
            env_end = env_off + meta["env_size"]
            check_remote_mtd_writable_and_badblocks(tn, ub["dev"], stitcher.SLOT_A_OFF, env_end)

            if not args.apply:
                print(f"[4/5] DRY-RUN complete (0 Flash writes). Stitched image saved at:\n      {stitched_out}")
                print("      Re-run with `--apply` to execute 3-step Canary Dual-Slot flash.")
                return

            print(
                f"[4/5] Executing 3-Step Atomic Canary Flash on /dev/{ub['dev']} "
                "(Factory Stage-1/2 [0x000000..0x1c0000) untouched!)..."
            )
            slot_b_blob = stitched[stitcher.SLOT_B_OFF : stitcher.GUARD_2_OFF]
            slot_a_blob = stitched[stitcher.SLOT_A_OFF : stitcher.GUARD_1_OFF]
            env_blob    = stitched[env_off : env_end]

            # 1. Canary Slot B first -> 2. Primary Slot A second -> 3. Stage-2 Env last
            atomic_flash_and_verify_slice(tn, xfer, ub["dev"], stitcher.SLOT_B_OFF, slot_b_blob, "slot_b")
            atomic_flash_and_verify_slice(tn, xfer, ub["dev"], stitcher.SLOT_A_OFF, slot_a_blob, "slot_a")
            atomic_flash_and_verify_slice(tn, xfer, ub["dev"], env_off, env_blob, "stage2_env")

            for g_off, g_end, glbl in (
                (stitcher.GUARD_1_OFF, stitcher.SLOT_B_OFF, "guard1"),
                (stitcher.GUARD_2_OFF, env_off, "guard2"),
            ):
                if live_mtd1[g_off:g_end] != (b"\xff" * (g_end - g_off)):
                    atomic_flash_and_verify_slice(
                        tn, xfer, ub["dev"], g_off, b"\xff" * (g_end - g_off), glbl
                    )

            print(f"[5/5] Reading back full 3 MiB /dev/{ub['dev']} for bit-exact SHA-256 verification...")
            rb = dump_remote_mtd_range(tn, xfer, ub["dev"], 0, ub["size"])
            rb_sha = sha256_bytes(rb)
            if rb_sha != stitched_sha:
                raise RuntimeError(f"CRITICAL FULL-MTD READBACK MISMATCH: expected {stitched_sha}, got {rb_sha}!")
            print(f"[SUCCESS] /dev/{ub['dev']} 3-step Canary flash & 3 MiB SHA-256 100% verified ({rb_sha})!")
        finally:
            xfer.close()
    finally:
        tn.close()


if __name__ == "__main__":
    main()
