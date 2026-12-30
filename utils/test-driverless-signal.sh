#!/usr/bin/env bash
#
# Test that driverless reports the signal number and exits non-zero when
# ippfind is killed by a signal other than SIGTERM, while still exiting 0 on
# SIGTERM.
#
# Skipped (exit 77) if configured with a custom CUPS_IPPFIND path.
#

set -euo pipefail

BUILD_ROOT="${abs_top_builddir:-$PWD}"
DRIVERLESS="${BUILD_ROOT}/driverless"

skip() {
  echo "$*; skipping." >&2
  exit 77
}

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

unset NO_DRIVERLESS_PPDS DEVICE_TYPE

[[ -x "${DRIVERLESS}" ]] || fail "driverless not built at ${DRIVERLESS}"
[[ -r "${BUILD_ROOT}/config.h" ]] || fail "Cannot read build configuration: ${BUILD_ROOT}/config.h"

if ! grep -Eq '^#define[[:space:]]+CUPS_IPPFIND[[:space:]]+"ippfind"[[:space:]]*$' "${BUILD_ROOT}/config.h"; then
  skip "driverless configured with a fixed CUPS_IPPFIND path"
fi

WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/driverless-signal.XXXXXX")"
cleanup() {
  rm -rf "${WORKDIR}"
}
trap cleanup EXIT

FAKE_BIN="${WORKDIR}/bin"
mkdir -p "${FAKE_BIN}"

cat > "${FAKE_BIN}/ippfind" <<'EOF'
#!/bin/sh
: > "$FAKE_IPPFIND_MARKER"
kill -s "$FAKE_IPPFIND_SIGNAL" "$$"
exit 42
EOF
chmod +x "${FAKE_BIN}/ippfind"

KILL_NUM="$(kill -l KILL)"
EXPECTED_EXIT="$((128 + KILL_NUM))"
MARKER="${WORKDIR}/ippfind-kill.ran"

status=0
PATH="${FAKE_BIN}" FAKE_IPPFIND_SIGNAL=KILL FAKE_IPPFIND_MARKER="${MARKER}" \
  "${DRIVERLESS}" list \
  > "${WORKDIR}/kill.out" 2> "${WORKDIR}/kill.err" || status=$?

[[ -e "${MARKER}" ]] || {
  cat "${WORKDIR}/kill.err" >&2
  fail "SIGKILL: fake ippfind did not run"
}

[[ "${status}" -eq "${EXPECTED_EXIT}" ]] || {
  cat "${WORKDIR}/kill.err" >&2
  fail "SIGKILL: expected exit status ${EXPECTED_EXIT}, got ${status}"
}

grep -Eq "ERROR: ippfind \(PID [0-9]+\) stopped on signal ${KILL_NUM}!" "${WORKDIR}/kill.err" || {
  cat "${WORKDIR}/kill.err" >&2
  fail "SIGKILL: expected 'stopped on signal ${KILL_NUM}!' on stderr"
}

if grep -q "stopped on signal $((256 * KILL_NUM))!" "${WORKDIR}/kill.err"; then
  fail "SIGKILL: logged wrapped signal number $((256 * KILL_NUM))"
fi

MARKER="${WORKDIR}/ippfind-term.ran"
status=0
PATH="${FAKE_BIN}" FAKE_IPPFIND_SIGNAL=TERM FAKE_IPPFIND_MARKER="${MARKER}" \
  "${DRIVERLESS}" list \
  > "${WORKDIR}/term.out" 2> "${WORKDIR}/term.err" || status=$?

[[ -e "${MARKER}" ]] || {
  cat "${WORKDIR}/term.err" >&2
  fail "SIGTERM: fake ippfind did not run"
}

[[ "${status}" -eq 0 ]] || {
  cat "${WORKDIR}/term.err" >&2
  fail "SIGTERM: expected exit status 0, got ${status}"
}

if grep -q "ERROR: ippfind" "${WORKDIR}/term.err"; then
  cat "${WORKDIR}/term.err" >&2
  fail "SIGTERM: unexpected error diagnostic on stderr"
fi

echo "PASS: driverless reports signal exit status for ippfind"
exit 0
