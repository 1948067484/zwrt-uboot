#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0+
# Standalone One-Command Multi-Board Generator & Builder for all ZWRT ZX27913x PON ONU Targets
# (dynamically discovered from tools/zwrt_zte/zwrt_boards_manifest.json; optional BOARDS_FILTER="slug1 slug2")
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
if [[ -n "${BOARDS_FILTER:-}" ]]; then
  read -r -a TARGETS <<< "${BOARDS_FILTER}"
else
  TARGETS=()
  while IFS= read -r t; do
    [[ -n "$t" ]] && TARGETS+=("$t")
  done < <(python3 -c '
import json
m = json.load(open("tools/zwrt_zte/zwrt_boards_manifest.json"))
for b in m["boards"]:
    print(b["slug"])
    print(b["slug"] + "_probe")
for p in m["generic_probe_targets"]:
    print(p["slug"])
')
fi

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
  if grep -i "warning:" "${wlog}" | grep -qvE "tools/(relocate-rela|proftool|imagetool)\.c|ignoring duplicate libraries|-Wmacro-redefined|/Library/Developer/CommandLineTools/SDKs/"; then
    echo "ERROR: Compiler warning(s) detected on zte_${slug}_defconfig:" >&2
    cat "${wlog}" >&2
    exit 1
  fi
  rm -f "${wlog}"

  base_slug="${slug%_probe}"
  soc="$(python3 -c '
import json, sys
slug, base = sys.argv[1], sys.argv[2]
m = json.load(open("tools/zwrt_zte/zwrt_boards_manifest.json"))
for e in m["boards"] + m["generic_probe_targets"]:
    if e["slug"] in (slug, base):
        print("zx279132" if e.get("is_zx279132") else "zx279133")
        raise SystemExit(0)
print("zx279132" if "132" in slug else "zx279133")
' "${slug}" "${base_slug}")"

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
