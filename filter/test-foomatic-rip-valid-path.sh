#!/usr/bin/env bash
#
# Test that is_valid_path() applies its character allowlist to the whole path,
# including the last character, by passing foomatic-hash an output path whose
# final character is not allowed.
#
# Skipped (exit 77) if foomatic-hash is not built.
#

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_ROOT="$(cd "${ROOT}/.." && pwd)"
HASHER="${BUILD_ROOT}/foomatic-hash"

skip() {
  echo "$*; skipping." >&2
  exit 77
}

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

[[ -x "${HASHER}" ]] || skip "foomatic-hash not built"

WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/foomatic-rip-valid-path.XXXXXX")"
cleanup() {
  rm -rf "${WORKDIR}"
}
trap cleanup EXIT

# Every path below starts with the temporary directory, so it has to be made
# of allowed characters itself for the allowlist to be what is under test
[[ "${WORKDIR}" =~ ^[A-Za-z0-9._/-]+$ ]] ||
  skip "temporary directory \"${WORKDIR}\" is not made of allowed characters"

PPD="${WORKDIR}/test.ppd"
cat > "${PPD}" <<EOF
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
*FoomaticRIPCommandLine: "cat"
EOF

# A path made only of allowed characters is accepted and the values found in
# the PPD are written to it
status=0
"${HASHER}" --ppd "${PPD}" "${WORKDIR}/scan" "${WORKDIR}/hashes" \
  > "${WORKDIR}/ok.out" 2> "${WORKDIR}/ok.log" || status=$?
[[ "${status}" -eq 0 ]] ||
  { tail -n 20 "${WORKDIR}/ok.log" >&2;
    fail "allowed path: expected exit status 0, got ${status}"; }
[[ -s "${WORKDIR}/scan" ]] ||
  fail "allowed path: no values were written"

# The same path with a disallowed final character has to be refused, and
# nothing may be written to it
for suffix in ';' '$' ' '; do
  out="${WORKDIR}/scan${suffix}"
  rm -f "${out}"
  status=0
  "${HASHER}" --ppd "${PPD}" "${out}" "${WORKDIR}/hashes" \
    > "${WORKDIR}/bad.out" 2> "${WORKDIR}/bad.log" || status=$?
  [[ "${status}" -ne 0 ]] ||
    { tail -n 20 "${WORKDIR}/bad.log" >&2;
      fail "path ending in \"${suffix}\" was accepted"; }
  [[ ! -e "${out}" ]] ||
    fail "path ending in \"${suffix}\" was written to"
done

echo "PASS: foomatic-rip path character allowlist"
exit 0
