#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Drop-in Installer to merge ZTE ZX279133/ZX279132 U-Boot v2026.10 + zwrt-bootctl into fxfall/ZWRT
set -euo pipefail

if [[ $# -lt 1 ]]; then
  echo "Usage: $0 /path/to/ZWRT [/path/to/zwrt-zte-...-src.tar.gz | --copy-src | --link-src]" >&2
  exit 1
fi

ZWRT_ROOT="$(cd "$1" && pwd)"
ARG2="${2:---copy-src}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UBOOT_SRC_ROOT="$(cd "${SCRIPT_DIR}/../../.." 2>/dev/null && pwd || true)"

if [[ ! -f "${ZWRT_ROOT}/target/linux/zte/image/Makefile" || ! -f "${ZWRT_ROOT}/include/u-boot.mk" ]]; then
  echo "ERROR: ${ZWRT_ROOT} does not appear to be an fxfall/ZWRT root" >&2
  exit 1
fi

mkdir -p "${ZWRT_ROOT}/package/boot/uboot-zte"
mkdir -p "${ZWRT_ROOT}/package/utils/zwrt-bootctl/src"
mkdir -p "${ZWRT_ROOT}/package/utils/zwrt-bootctl/files"
mkdir -p "${ZWRT_ROOT}/target/linux/zte/image/boards"

cp -f "${SCRIPT_DIR}/package/boot/uboot-zte/Makefile" "${ZWRT_ROOT}/package/boot/uboot-zte/Makefile"
cp -f "${SCRIPT_DIR}/package/boot/uboot-zte/Config.in" "${ZWRT_ROOT}/package/boot/uboot-zte/Config.in"
cp -f "${SCRIPT_DIR}/package/utils/zwrt-bootctl/Makefile" "${ZWRT_ROOT}/package/utils/zwrt-bootctl/Makefile"
cp -f "${SCRIPT_DIR}/package/utils/zwrt-bootctl/src/zwrt_bootctl.c" "${ZWRT_ROOT}/package/utils/zwrt-bootctl/src/zwrt_bootctl.c"
cp -f "${SCRIPT_DIR}/package/utils/zwrt-bootctl/files/zwrt-boot" "${ZWRT_ROOT}/package/utils/zwrt-bootctl/files/zwrt-boot"
chmod 0755 "${ZWRT_ROOT}/package/utils/zwrt-bootctl/files/zwrt-boot"
cp -f "${SCRIPT_DIR}/target/linux/zte/image/boards/zz-uboot-zte.mk" "${ZWRT_ROOT}/target/linux/zte/image/boards/zz-uboot-zte.mk"

rm -rf "${ZWRT_ROOT}/package/boot/uboot-zte/src"
if [[ -f "${ARG2}" ]]; then
  mkdir -p "${ZWRT_ROOT}/package/boot/uboot-zte/src"
  tar -xzf "${ARG2}" --strip-components=1 -C "${ZWRT_ROOT}/package/boot/uboot-zte/src"
elif [[ -n "${UBOOT_SRC_ROOT}" && -f "${UBOOT_SRC_ROOT}/Makefile" && -f "${UBOOT_SRC_ROOT}/tools/zwrt_zte/zwrt_dts_to_uboot.py" ]]; then
  if [[ "${ARG2}" == "--link-src" ]]; then
    ln -s "${UBOOT_SRC_ROOT}" "${ZWRT_ROOT}/package/boot/uboot-zte/src"
  else
    mkdir -p "${ZWRT_ROOT}/package/boot/uboot-zte/src"
    tar -C "${UBOOT_SRC_ROOT}" --exclude='.git' --exclude='out_*' --exclude='build_*' -cf - . | \
      tar -C "${ZWRT_ROOT}/package/boot/uboot-zte/src" -xf -
  fi
else
  echo "ERROR: U-Boot source tree not found! Pass /path/to/zwrt-zte-...-src.tar.gz as the 2nd argument." >&2
  exit 1
fi

echo "[OK] Installed package/boot/uboot-zte, package/utils/zwrt-bootctl & zz-uboot-zte.mk into ${ZWRT_ROOT}"
