#!/usr/bin/env bash
#
# Test that foomatic-rip recognizes "%%EndPageSetup" and leaves the page
# header state, so that the page body is streamed to the renderer again
# instead of being buffered and scanned for option settings to the end of
# the job.
#
# Skipped (exit 77) if foomatic-rip is not built.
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

WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/foomatic-rip-pagesetup.XXXXXX")"
cleanup() {
  rm -rf "${WORKDIR}"
}
trap cleanup EXIT

# Without a FoomaticRIPCommandLine the job goes through "cat"
cat > "${WORKDIR}/test.ppd" <<'EOF'
*PPD-Adobe: "4.3"
*FormatVersion: "4.3"
*FileVersion: "1.0"
*LanguageVersion: English
*LanguageEncoding: ISOLatin1
*PCFileName: "TEST.PPD"
*Manufacturer: "OpenPrinting"
*Product: "(foomatic-rip test)"
*ModelName: "foomatic-rip test"
*NickName: "foomatic-rip test"
*PSVersion: "(3010) 0"
*LanguageLevel: "3"
*OpenUI *PageSize/Media Size: PickOne
*OrderDependency: 10 AnySetup *PageSize
*DefaultPageSize: Letter
*PageSize Letter/US Letter: "<</PageSize[612 792]>>setpagedevice"
*PageSize A4/A4: "<</PageSize[595 842]>>setpagedevice"
*CloseUI: *PageSize
EOF

printf '%%!PS-Adobe-3.0\n%%%%Pages: 1\n%%%%EndComments\n%%%%Page: 1 1\n%%%%BeginPageSetup\n%%%%EndPageSetup\nshowpage\n%%%%EOF\n' \
  > "${WORKDIR}/in.ps"

PPD="${WORKDIR}/test.ppd" "${FILTER}" 1 testuser test 1 "" "${WORKDIR}/in.ps" \
  > "${WORKDIR}/out.ps" 2> "${WORKDIR}/log" ||
  { tail -n 20 "${WORKDIR}/log" >&2; fail "foomatic-rip failed"; }

grep -qx showpage "${WORKDIR}/out.ps" || fail "job body missing"
grep -q 'End of page header' "${WORKDIR}/log" ||
  { tail -n 20 "${WORKDIR}/log" >&2; fail "%%EndPageSetup not recognized"; }

echo "PASS: foomatic-rip %%EndPageSetup"
exit 0
