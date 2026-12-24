#!/usr/bin/env bash
#
# Test that foomatic-rip converts PDF to PostScript cleanly when CUPS's
# pdftops filter is absent, and fails (non-zero exit) instead of silently
# exiting 0 when pdf-to-ps fails.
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

WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/foomatic-rip-pdf2ps.XXXXXX")"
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

# 1. With no pdftops filter in CUPS_SERVERBIN, foomatic-rip falls back to gs
mkdir -p "${WORKDIR}/empty-serverbin/filter"
CUPS_SERVERBIN="${WORKDIR}/empty-serverbin" PPD="${WORKDIR}/ps.ppd" \
  "${FILTER}" 1 testuser test 1 "" "${WORKDIR}/in.pdf" \
  > "${WORKDIR}/out.ps" 2> "${WORKDIR}/ok.log" ||
  { tail -n 20 "${WORKDIR}/ok.log" >&2; fail "foomatic-rip failed without pdftops filter"; }

grep -q 'showpage' "${WORKDIR}/out.ps" || fail "converted PostScript output missing"

# 2. With a failing pdftops filter, foomatic-rip must fail (non-zero)
mkdir -p "${WORKDIR}/fail-serverbin/filter"
cat > "${WORKDIR}/fail-serverbin/filter/pdftops" <<'EOF'
#!/usr/bin/env bash
exit 1
EOF
chmod +x "${WORKDIR}/fail-serverbin/filter/pdftops"

status=0
CUPS_SERVERBIN="${WORKDIR}/fail-serverbin" PPD="${WORKDIR}/ps.ppd" \
  "${FILTER}" 1 testuser test 1 "" "${WORKDIR}/in.pdf" \
  > "${WORKDIR}/fail.ps" 2> "${WORKDIR}/fail.log" || status=$?

[[ "${status}" -ne 0 ]] ||
  { tail -n 20 "${WORKDIR}/fail.log" >&2;
    fail "foomatic-rip exited 0 despite pdf-to-ps failure"; }

echo "PASS: foomatic-rip pdf-to-ps fallback and error propagation"
exit 0
