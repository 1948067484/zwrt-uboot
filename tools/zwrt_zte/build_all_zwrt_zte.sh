#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0+
# Standalone One-Command Multi-Board Generator & Builder for all 26 ZWRT ZTE Targets
# plus static device-side `zwrt-bootctl-linux-arm64`:
#   - 12 Production U-Boot targets (`<slug>-<soc>-uboot2026.10-g<rev>.uimg`)
#   - 12 Per-Board Read-Only Probe targets (`<slug>-<soc>-probe-ro-uboot2026.10-g<rev>.uimg`)
#   -  2 Generic Unknown-PCB Read-Only Probe targets (`zx27913x-probe-uboot2026.10-g<rev>.uimg`)
#   -  1 Static ARM64 Linux userspace `zwrt-bootctl-linux-arm64`
set -euo pipefail
unset BASH_ENV ENV || true

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_DIR="${1:-${ROOT_DIR}/out_zwrt_zte}"
DTS_ARG=()
if [[ -n "${ZWRT_DTS_DIR:-}" && -d "${ZWRT_DTS_DIR}" ]]; then
  DTS_ARG=(--dts-dir "${ZWRT_DTS_DIR}")
fi
CROSS_COMPILE="${CROSS_COMPILE:-aarch64-linux-gnu-}"
MAKE="${MAKE:-$(command -v gmake 2>/dev/null || echo make)}"
JOBS="${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

file_size() {
  stat -c%s "$1" 2>/dev/null || stat -f%z "$1"
}

MAKE_HOST_ARGS=()
if [[ "$(uname -s)" == "Darwin" ]]; then
  OSSL_PREFIX="${OPENSSL_PREFIX:-$(brew --prefix openssl@3 2>/dev/null || echo /opt/homebrew/opt/openssl@3)}"
  if [[ -d "${OSSL_PREFIX}/include" && -d "${OSSL_PREFIX}/lib" ]]; then
    MAKE_HOST_ARGS=("HOSTCFLAGS=-I${OSSL_PREFIX}/include" "HOSTLDFLAGS=-L${OSSL_PREFIX}/lib")
  fi
fi

cd "${ROOT_DIR}"
python3 tools/zwrt_zte/zwrt_dts_to_uboot.py --uboot-root "${ROOT_DIR}" "${DTS_ARG[@]}"

mkdir -p "${OUT_DIR}"
BOARDS=(
  g7615av5 g7615v2 g7715v5
  f7005mv3 f7005tv3 f7015mv3 f7015tv3 f7015uv3b f7615mv3 f7615mv30 f7615uv3b
  g7615 sg350h
)

TARGETS=()
for b in "${BOARDS[@]}"; do
  TARGETS+=("${b}" "${b}_probe")
done
TARGETS+=("zx279133_probe" "zx279132_probe")

if [[ -f "${ROOT_DIR}/.scmversion" ]]; then
  GIT_REV="$(tr -d '[:space:]' < "${ROOT_DIR}/.scmversion")"
  GIT_REV="${GIT_REV#-g}"
else
  GIT_REV="$(git rev-parse --short=7 HEAD 2>/dev/null || echo standalone)"
fi

for slug in "${TARGETS[@]}"; do
  bdir="${OUT_DIR}/build_${slug}"
  wlog="${OUT_DIR}/warn_${slug}.log"
  rm -rf "${bdir}" "${wlog}"
  "${MAKE}" O="${bdir}" CROSS_COMPILE="${CROSS_COMPILE}" "zte_${slug}_defconfig" >/dev/null
  "${MAKE}" O="${bdir}" CROSS_COMPILE="${CROSS_COMPILE}" "${MAKE_HOST_ARGS[@]}" -j"${JOBS}" u-boot.bin >/dev/null 2>"${wlog}"
  if grep -i "warning:" "${wlog}" | grep -qvE "tools/(relocate-rela|proftool|imagetool)\.c|ignoring duplicate libraries"; then
    echo "ERROR: Compiler warning(s) detected on zte_${slug}_defconfig:" >&2
    cat "${wlog}" >&2
    exit 1
  fi
  rm -f "${wlog}"

  base_slug="${slug%_probe}"
  soc="zx279133"
  [[ "${base_slug}" == "g7615" || "${slug}" == "zx279132_probe" ]] && soc="zx279132"

  if [[ "${slug}" == "zx279133_probe" || "${slug}" == "zx279132_probe" ]]; then
    uimg="${OUT_DIR}/${soc}-probe-uboot2026.10-g${GIT_REV}.uimg"
    label="${soc} PROBE-RO g${GIT_REV}"
  elif [[ "${slug}" == *_probe ]]; then
    uimg="${OUT_DIR}/${base_slug}-${soc}-probe-ro-uboot2026.10-g${GIT_REV}.uimg"
    label="${base_slug} PROBE-RO g${GIT_REV}"
  else
    soc_upper="$(printf '%s' "${soc}" | tr '[:lower:]' '[:upper:]')"
    uimg="${OUT_DIR}/${slug}-${soc}-uboot2026.10-g${GIT_REV}.uimg"
    label="${slug} ${soc_upper} g${GIT_REV}"
  fi

  "${bdir}/tools/mkimage" -A arm64 -O u-boot -T standalone -C none \
    -a 0x81000000 -e 0x81000000 \
    -n "${label:0:31}" \
    -d "${bdir}/u-boot.bin" "${uimg}" >/dev/null

  sz="$(file_size "${uimg}")"
  if (( sz > 262144 )); then
    echo "ERROR: ${uimg} (${sz} B) exceeds 256 KiB slot limit!" >&2
    exit 1
  fi
  "${CROSS_COMPILE}objdump" -t "${bdir}/u-boot" > "${uimg%.uimg}.sym"
  printf "  [OK] %-56s %6d B (headroom %5d B)\n" "$(basename "${uimg}")" "${sz}" "$((262144 - sz))"
done

"${CROSS_COMPILE}gcc" -static -Os -s -Wall -Wextra -Werror \
  "${ROOT_DIR}/tools/zwrt_zte/zwrt_bootctl.c" \
  -o "${OUT_DIR}/zwrt-bootctl-linux-arm64"
chmod 0755 "${OUT_DIR}/zwrt-bootctl-linux-arm64"
printf "  [OK] %-56s %6d B (static ARM64 ELF)\n" "zwrt-bootctl-linux-arm64" "$(file_size "${OUT_DIR}/zwrt-bootctl-linux-arm64")"
