#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Disassembly-Free Network Boot-Abort Client (`uboot_enter.py`) for g7615av5 ZX279133 (U-Boot v2026.10)
Protocol-compatible with Yuzhii `bl-mt798x-dhcpd` (`uBootEnter` / `BreedEnter`):
  - Transmits UDP `:37541` `"UBOOT:ABORT"` (and optional `"BREED:ABORT"`) probes at 50 Hz
    across broadcast (`255.255.255.255`) and target subnet (`192.168.1.1` / `192.168.1.255`).
  - Listens on UDP `:37540` for `"UBOOT:ABORTED"` / `"BREED:ABORTED"` confirmation from router.
  - Works both during power-on auto-boot (interrupting Linux boot without opening the case or
    holding RESET!) and when Web Recovery (`httpd`) is already running (confirming router IP).
"""

import argparse
import socket
import sys
import time
import webbrowser

LISTEN_PORT = 37540
TARGET_PORT = 37541


def main():
    ap = argparse.ArgumentParser(description="Disassembly-free UDP :37541 U-Boot recovery trigger for G7615AV5")
    ap.add_argument("--ip", default="192.168.1.1", help="Expected router LAN IP (default: 192.168.1.1)")
    ap.add_argument("--timeout", type=float, default=60.0, help="Max wait seconds (default: 60)")
    ap.add_argument("--breed", action="store_true", help="Also emit BREED:ABORT alongside UBOOT:ABORT")
    ap.add_argument("--open", action="store_true", help="Open Web UI in default browser once intercepted")
    args = ap.parse_args()

    parts = args.ip.split(".")
    subnet_bcast = f"{parts[0]}.{parts[1]}.{parts[2]}.255" if len(parts) == 4 else "192.168.1.255"
    targets = list(dict.fromkeys(["255.255.255.255", subnet_bcast, args.ip, "192.168.1.255", "192.168.1.1"]))

    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    rx.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    rx.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    rx.settimeout(0.02)
    rx.bind(("0.0.0.0", LISTEN_PORT))

    tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    tx.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)

    print(f"[*] G7615AV5 Disassembly-Free uBootEnter armed (UDP :{TARGET_PORT} -> :{LISTEN_PORT})")
    print(f"[*] Plug Ethernet into LAN1 (2.5G) or LAN2..LAN4 (1G) and power on / reboot router...")

    t0 = time.monotonic()
    sent = 0
    try:
        while (time.monotonic() - t0) < args.timeout:
            for dst in targets:
                try:
                    tx.sendto(b"UBOOT:ABORT", (dst, TARGET_PORT))
                    if args.breed:
                        tx.sendto(b"BREED:ABORT", (dst, TARGET_PORT))
                    sent += 1
                except OSError:
                    pass
            try:
                data, (peer_ip, peer_port) = rx.recvfrom(256)
                if data.startswith((b"UBOOT:ABORTED", b"BREED:ABORTED")):
                    msg = data.decode("ascii", errors="replace").strip()
                    print(f"\n[+] INTERCEPTED! Router {peer_ip}:{peer_port} replied '{msg}' (after {sent} probes)")
                    print(f"    Web UI (IP)  : http://{peer_ip}/")
                    print(f"    Web UI (DNS) : http://failsafe.lan/  (when PC uses DHCP)")
                    print(f"    Telnet CLI   : telnet {peer_ip} 23")
                    if args.open:
                        webbrowser.open(f"http://{peer_ip}/")
                    return 0
            except socket.timeout:
                pass
    except KeyboardInterrupt:
        print("\n[!] Stopped by user.")
        return 130

    print(f"\n[-] Timeout ({args.timeout:.0f}s) without reply. Check LAN link & static/DHCP subnet.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
