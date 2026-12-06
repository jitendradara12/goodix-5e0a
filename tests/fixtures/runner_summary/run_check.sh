#!/usr/bin/env bash
# Run explicitly; outside unittest discovery to avoid runner recursion.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SANDBOX="$(mktemp -d "${TMPDIR:-/tmp}/runner-summary.XXXXXX")"
trap 'rm -rf "$SANDBOX"' EXIT

mkdir -p "$SANDBOX/tools" "$SANDBOX/checkout/tests"
cd "$SANDBOX"
cp "$ROOT/tests/"{run_all_tests.sh,run_software_tiers.py} checkout/tests/
touch checkout/tests/__init__.py
printf '#!/bin/sh\nexit 0\n' > tools/nix-instantiate
chmod +x tools/nix-instantiate

for tier in tier1_feature tier4_realworld tier5_adversarial; do
    mkdir -p "checkout/tests/$tier"
    touch "checkout/tests/$tier/__init__.py"
    cat > "checkout/tests/$tier/test_summary.py" <<'PY'
import os
import unittest

MODE = os.environ["SUMMARY_FIXTURE"]

if MODE in ("pass", "skip_required"):
    class Cases(unittest.TestCase):
        def test_a(self):
            print("Ran 0 tests in 0.001s")  # stdout must not drive the summary

        def test_b(self):
            pass

        def test_c(self):
            pass

        @unittest.skip("fixture")
        def test_d(self):
            pass

        @unittest.skip("fixture")
        def test_e(self):
            pass
elif MODE == "failure":
    class Cases(unittest.TestCase):
        def test_failure(self):
            self.fail("fixture failure")
elif MODE == "subtests":
    class Cases(unittest.TestCase):
        def test_subtests(self):
            for index in range(2):
                with self.subTest(index=index):
                    self.skipTest("fixture")
elif MODE == "class_skip":
    class Cases(unittest.TestCase):
        @classmethod
        def setUpClass(cls):
            raise unittest.SkipTest("fixture")

        def test_a(self):
            pass

        def test_b(self):
            pass
elif MODE == "expected_failure":
    class Cases(unittest.TestCase):
        @unittest.expectedFailure
        def test_expected_failure(self):
            self.fail("fixture")
PY
done

fail=0
check() {
    local desc=$1; shift
    if "$@"; then
        echo "ok: $desc"
    else
        echo "FAIL: $desc"
        fail=1
    fi
}
run_fixture() {
    rc=0
    GOODIX_NATIVE_TESTS=skip GOODIX_SUSPEND_TESTS=skip SUMMARY_FIXTURE="$1" \
        PATH="$SANDBOX/tools:$PATH" bash checkout/tests/run_all_tests.sh > "$LOG" 2>&1 || rc=$?
}
LOG="$SANDBOX/out.log"

run_fixture pass
check "successful tiers run from outside the checkout" test "$rc" -eq 0
check "passed excludes skips" grep -qx 'Total Tests Passed: 9' "$LOG"
check "executed excludes skips" grep -qx 'Total Tests Executed: 9' "$LOG"
check "skips counted separately" grep -qx 'Total Tests Skipped: 6' "$LOG"
check "per-tier counts" grep -q '3 passed, 2 skipped' "$LOG"
check "no hardware or release claim" test "$(grep -Ec 'DRIVER IS VERIFIED|READY FOR RELEASE' "$LOG" || true)" -eq 0

run_fixture failure
check "tier failure exits nonzero" test "$rc" -ne 0
check "failure output retained" grep -q 'fixture failure' "$LOG"
check "failure stops before next tier" test "$(grep -c 'Running Tier 4' "$LOG" || true)" -eq 0
check "failure has no success banner" test "$(grep -c 'Software test suite completed' "$LOG" || true)" -eq 0

run_fixture empty
check "empty discovery fails" test "$rc" -ne 0
check "empty discovery has no success banner" test "$(grep -c 'Software test suite completed' "$LOG" || true)" -eq 0

run_fixture subtests
check "skipped subtests exit zero" test "$rc" -eq 0
check "each partially skipped case still executes once" grep -qx 'Total Tests Executed: 3' "$LOG"
check "partially skipped case is not a pass" grep -qx 'Total Tests Passed: 0' "$LOG"
check "subtest skips do not count as skipped cases" grep -qx 'Total Tests Skipped: 0' "$LOG"

run_fixture class_skip
check "class-level skips exit zero" test "$rc" -eq 0
check "class-level skips report zero executed" grep -qx 'Total Tests Executed: 0' "$LOG"
check "class-level skips report zero passed" grep -qx 'Total Tests Passed: 0' "$LOG"
check "class-level skips count each case" grep -qx 'Total Tests Skipped: 6' "$LOG"

run_fixture expected_failure
check "expected failures exit zero" test "$rc" -eq 0
check "expected failures count as executed" grep -qx 'Total Tests Executed: 3' "$LOG"
check "expected failures do not count as passed" grep -qx 'Total Tests Passed: 0' "$LOG"

run_required_fixture() {
    rc=0
    (
        cd checkout
        GOODIX_NATIVE_TESTS=required GOODIX_SUSPEND_TESTS=required SUMMARY_FIXTURE="$1" \
            python3 -m tests.run_software_tiers
    ) > "$LOG" 2>&1 || rc=$?
}
run_required_fixture pass
check "missing required cases fail despite otherwise passing tiers" test "$rc" -ne 0
check "missing required case is named" grep -q 'TestF90SuspendRecovery.test_suspend_recovery_lifecycle' "$LOG"
check "missing required cases have no success banner" test "$(grep -c 'Software test suite completed' "$LOG" || true)" -eq 0

cat > checkout/tests/tier5_adversarial/test_m1_c1_lifecycle_adversarial.py <<'PY'
import unittest

class TestM1C1LifecycleAdversarial(unittest.TestCase):
    def test_native_c_ssm_and_cancellation_invariants(self):
        pass
PY
cat > checkout/tests/tier5_adversarial/test_f90_suspend_recovery.py <<'PY'
import os
import unittest

class TestF90SuspendRecovery(unittest.TestCase):
    def test_suspend_recovery_lifecycle(self):
        pass

    @unittest.skipIf(os.environ["SUMMARY_FIXTURE"] == "skip_required", "fixture")
    def test_idle_suspend_dispatch_contract(self):
        pass
PY
run_required_fixture pass
check "all required cases passing exits zero" test "$rc" -eq 0
run_required_fixture skip_required
check "skipping a required case fails" test "$rc" -ne 0
check "skipped required case is named" grep -q 'TestF90SuspendRecovery.test_idle_suspend_dispatch_contract' "$LOG"
exit "$fail"
