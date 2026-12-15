#!/usr/bin/env bash
#
# mayhem/test.sh — runs the known-answer suite mayhem/build.sh built (esp-at ships no host tests).
# exit 0 = pass. PATCH-grade oracle: after an agent patches the source, the grader rebuilds
# (build.sh) then runs this.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Known-answer tests built by mayhem/build.sh with normal flags: the captive-portal DNS server
# (mayhem/tests/dns_selftest.c, exact reply bytes) and the web config server
# (mayhem/tests/web_selftest.c, exact JSON responses and MCU messages) and the compressed-OTA
# download (mayhem/tests/compress_ota_selftest.c, verdicts + partition contents) and the OTA
# commands (mayhem/tests/ota_cmd_selftest.c, exact AT output against scripted server responses). A runner that is missing,
# exits non-zero or reports fewer cases than expected counts its missing cases as failed.
total_passed=0; total_failed=0
run_suite() {  # run_suite <binary> <expected cases>
  local runner="$SRC/mayhem/out/$1" expected="$2" log rc line passed failed missing
  if [ ! -x "$runner" ]; then
    echo "missing $runner - run mayhem/build.sh first" >&2
    total_failed=$(( total_failed + expected )); return
  fi
  log=$("$runner" 2>&1); rc=$?
  echo "$log"
  line=$(printf '%s\n' "$log" | grep '^RESULT ' | tail -1)
  passed=$(printf '%s' "$line" | sed -n 's/.*passed=\([0-9]*\).*/\1/p')
  failed=$(printf '%s' "$line" | sed -n 's/.*failed=\([0-9]*\).*/\1/p')
  if [ -z "$line" ] || [ -z "$passed" ] || [ -z "$failed" ]; then
    echo "$1 printed no RESULT line (exit $rc)" >&2
    total_failed=$(( total_failed + expected )); return
  fi
  missing=$(( expected - passed - failed )); [ "$missing" -gt 0 ] || missing=0
  [ "$rc" -eq 0 ] || [ "$failed" -gt 0 ] || failed=1
  total_passed=$(( total_passed + passed )); total_failed=$(( total_failed + failed + missing ))
}
run_suite dns_selftest 8
run_suite web_selftest 16
run_suite compress_ota_selftest 8
run_suite ota_cmd_selftest 10
emit_ctrf "esp-at-selftest" "$total_passed" "$total_failed" 0
