"""Run the software tiers and report case counts from unittest results."""

import os
import sys
import unittest


TIERS = (
    ("Tier 1 (Feature Coverage)", "tests/tier1_feature"),
    ("Tier 4 (Application Scenarios)", "tests/tier4_realworld"),
    ("Tier 5 (Adversarial Tests)", "tests/tier5_adversarial"),
)

REQUIRED_CASES = {
    "GOODIX_NATIVE_TESTS": (
        "tests.tier5_adversarial.test_m1_c1_lifecycle_adversarial."
        "TestM1C1LifecycleAdversarial.test_native_c_ssm_and_cancellation_invariants",
    ),
    "GOODIX_SUSPEND_TESTS": (
        "tests.tier5_adversarial.test_f90_suspend_recovery."
        "TestF90SuspendRecovery.test_suspend_recovery_lifecycle",
        "tests.tier5_adversarial.test_f90_suspend_recovery."
        "TestF90SuspendRecovery.test_idle_suspend_dispatch_contract",
    ),
}


class SoftwareResult(unittest.TextTestResult):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.current_test = None
        self.skipped_cases = 0
        self.passed_ids = []

    def startTest(self, test):
        super().startTest(test)
        self.current_test = test

    def stopTest(self, test):
        super().stopTest(test)
        self.current_test = None

    def addSkip(self, test, reason):
        super().addSkip(test, reason)
        # A skipped subtest still belongs to an executed test case. Class and
        # module setup skips never start their cases at all.
        if test is self.current_test:
            self.skipped_cases += 1

    def addSuccess(self, test):
        super().addSuccess(test)
        self.passed_ids.append(test.id())


def main():
    total_executed = total_passed = total_skipped = 0
    required_cases = {case for mode, cases in REQUIRED_CASES.items()
                      if os.environ.get(mode) == "required" for case in cases}

    for name, directory in TIERS:
        print(f"Running {name}", flush=True)
        suite = unittest.TestLoader().discover(directory, top_level_dir=".")
        discovered = suite.countTestCases()
        if discovered == 0:
            print(f"Empty unittest discovery for {name}", file=sys.stderr)
            return 1

        result = unittest.TextTestRunner(
            stream=sys.stdout, verbosity=2, resultclass=SoftwareResult
        ).run(suite)
        if not result.wasSuccessful():
            return 1

        executed = result.testsRun - result.skipped_cases
        skipped = discovered - executed
        passed = len(result.passed_ids)
        print(f"{name}: {passed} passed, {skipped} skipped", flush=True)
        total_executed += executed
        total_passed += passed
        total_skipped += skipped
        required_cases.difference_update(result.passed_ids)

    if required_cases:
        print("Required software tests did not pass:", file=sys.stderr)
        print("\n".join(sorted(required_cases)), file=sys.stderr)
        return 1

    print(f"\nTotal Tests Executed: {total_executed}")
    print(f"Total Tests Passed: {total_passed}")
    print(f"Total Tests Skipped: {total_skipped}")
    print("Software test suite completed without failures. See skipped count above.")
    print("Hardware verification and release readiness are not established by this suite.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
