#!/usr/bin/env bash
#
# Test that foomatic-rip exits non-zero with no output when creating the
# temporary file for PDF input on stdin fails.
#
# Skipped (exit 77) if foomatic-rip or gs is not available.
#

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_ROOT="$(cd "${ROOT}/.." && pwd)"
FILTER="${BUILD_ROOT}/foomatic-rip"

skip() {
  echo "$*; skipping." >&2
  exit 77
}

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

[[ -x "${FILTER}" ]] || skip "foomatic-rip not built"
command -v gs >/dev/null 2>&1 || skip "gs not installed"

WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/foomatic-rip-pdf-mkstemp.XXXXXX")"
cleanup() {
  rm -rf "${WORKDIR}"
}
trap cleanup EXIT

gs -q -dBATCH -dNOPAUSE -sDEVICE=pdfwrite -sOutputFile="${WORKDIR}/in.pdf" -c "showpage"

cat > "${WORKDIR}/ps.ppd" <<'EOF'
*PPD-Adobe: "4.3"
*FormatVersion: "4.3"
*FileVersion: "1.0"
*LanguageVersion: English
*LanguageEncoding: ISOLatin1
*PCFileName: "TESTPS.PPD"
*Manufacturer: "OpenPrinting"
*Product: "(foomatic-rip PS test)"
*ModelName: "foomatic-rip PS test"
*NickName: "foomatic-rip PS test"
*PSVersion: "(3010) 0"
*LanguageLevel: "3"
*OpenUI *PageSize/Media Size: PickOne
*OrderDependency: 10 AnySetup *PageSize
*DefaultPageSize: Letter
*PageSize Letter/US Letter: "<</PageSize[612 792]>>setpagedevice"
*CloseUI: *PageSize
EOF

# temp_dir() accepts any path where access(path, W_OK) succeeds, so pointing
# TMPDIR at a writable regular file makes mkstemp("<file>/foomatic-XXXXXX")
# fail with ENOTDIR without requiring root or a full filesystem.
: > "${WORKDIR}/notadir"

status=0
TMPDIR="${WORKDIR}/notadir" PPD="${WORKDIR}/ps.ppd" \
  "${FILTER}" 1 testuser test 1 "" \
  < "${WORKDIR}/in.pdf" \
  > "${WORKDIR}/out.ps" 2> "${WORKDIR}/err.log" || status=$?

[[ "${status}" -ne 0 ]] ||
  { tail -n 20 "${WORKDIR}/err.log" >&2;
    fail "foomatic-rip exited 0 despite mkstemp() failure"; }

grep -q 'Could not create temporary file' "${WORKDIR}/err.log" ||
  { tail -n 20 "${WORKDIR}/err.log" >&2;
    fail "expected temporary file creation error in log"; }

[[ ! -s "${WORKDIR}/out.ps" ]] ||
  fail "expected empty stdout on mkstemp() failure"

echo "PASS: foomatic-rip reports PDF temporary file creation failure"
exit 0
