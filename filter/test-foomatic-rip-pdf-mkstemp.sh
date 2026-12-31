#!/usr/bin/env bash
#
# Test that foomatic-rip exits non-zero with no output when creating the
# temporary file for PDF input on stdin fails.
#
# Skipped (exit 77) if foomatic-rip or gs is not available.
#

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -n "${srcdir:-}" ]]; then
  BUILD_ROOT="${abs_top_builddir:-${TOP_BUILDDIR:-$PWD}}"
else
  BUILD_ROOT="${abs_top_builddir:-${TOP_BUILDDIR:-$(cd "${ROOT}/.." && pwd)}}"
fi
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
FILTER_PID=""
cleanup() {
  if [[ -n "${FILTER_PID}" ]] && kill -0 "${FILTER_PID}" 2>/dev/null; then
    kill -TERM "${FILTER_PID}" 2>/dev/null || true
    for _ in $(seq 1 120); do
      kill -0 "${FILTER_PID}" 2>/dev/null || break
      sleep 0.1
    done
    kill -KILL "${FILTER_PID}" 2>/dev/null || true
    wait "${FILTER_PID}" 2>/dev/null || true
  fi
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

# Verify that a PDF temporary file created from stdin is removed if
# foomatic-rip receives SIGTERM while pdf-to-ps is still running.
PDFTMP="${WORKDIR}/pdftmp"
FAKE_BIN="${WORKDIR}/serverbin"
MARKER="${WORKDIR}/pdftops.started"
mkdir -p "${PDFTMP}" "${FAKE_BIN}/filter"
cat > "${FAKE_BIN}/filter/pdftops" <<'EOF'
#!/bin/sh
if [ "$#" -lt 6 ] || [ ! -s "$6" ]; then
  echo "fake pdftops: missing or empty input file" >&2
  exit 41
fi
case "$6" in
  "${TEST_PDFTMP}"/foomatic-*) ;;
  *)
    echo "fake pdftops: input file not in expected PDFTMP: $6" >&2
    exit 42
    ;;
esac
if ! cmp -s "${TEST_INPUT_PDF}" "$6"; then
  echo "fake pdftops: input file does not match original PDF" >&2
  exit 43
fi
: > "${TEST_MARKER}" || exit 44
exec sleep 30
EOF
chmod +x "${FAKE_BIN}/filter/pdftops"

TMPDIR="${PDFTMP}" CUPS_SERVERBIN="${FAKE_BIN}" PPD="${WORKDIR}/ps.ppd" \
  TEST_MARKER="${MARKER}" TEST_PDFTMP="${PDFTMP}" TEST_INPUT_PDF="${WORKDIR}/in.pdf" \
  "${FILTER}" 1 testuser test 1 "" \
  < "${WORKDIR}/in.pdf" \
  > "${WORKDIR}/sigterm.out" 2> "${WORKDIR}/sigterm.err" &
FILTER_PID=$!

# Allow extra time for emulated CI runners (e.g. armv7, riscv64).
waited=0
while [[ ! -e "${MARKER}" && "${waited}" -lt 200 ]]; do
  kill -0 "${FILTER_PID}" 2>/dev/null || break
  sleep 0.1
  waited=$((waited + 1))
done
if [[ ! -e "${MARKER}" ]]; then
  cat "${WORKDIR}/sigterm.err" >&2
  fail "fake pdftops did not start with valid temporary PDF"
fi

kill -TERM "${FILTER_PID}" || {
  cat "${WORKDIR}/sigterm.err" >&2
  fail "failed to send SIGTERM to foomatic-rip"
}

# kill_all_processes() waits up to 8s before SIGKILL for a top-level child.
waited=0
while kill -0 "${FILTER_PID}" 2>/dev/null && [[ "${waited}" -lt 250 ]]; do
  sleep 0.1
  waited=$((waited + 1))
done
if kill -0 "${FILTER_PID}" 2>/dev/null; then
  cat "${WORKDIR}/sigterm.err" >&2
  fail "foomatic-rip did not exit within 25s after SIGTERM"
fi

sigterm_status=0
wait "${FILTER_PID}" || sigterm_status=$?
FILTER_PID=""
[[ "${sigterm_status}" -eq 0 ]] || {
  cat "${WORKDIR}/sigterm.err" >&2
  fail "expected exit status 0 on SIGTERM cancellation, got ${sigterm_status}"
}

grep -q 'Killing pdf-to-ps' "${WORKDIR}/sigterm.err" || {
  cat "${WORKDIR}/sigterm.err" >&2
  fail "expected cancellation cleanup log ('Killing pdf-to-ps')"
}

leftovers="$(find "${PDFTMP}" -maxdepth 1 -name 'foomatic-*')"
[[ -z "${leftovers}" ]] || {
  cat "${WORKDIR}/sigterm.err" >&2
  fail "PDF temporary file left behind after SIGTERM: ${leftovers}"
}

echo "PASS: foomatic-rip reports PDF temporary file creation failure and cleans up on SIGTERM"
exit 0
