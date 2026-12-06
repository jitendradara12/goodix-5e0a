#!/usr/bin/env bash
# Runner/build wiring only; no Nix builds or hardware. Outside discovery to avoid recursion.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SANDBOX="$(mktemp -d "${TMPDIR:-/tmp}/native-lane.XXXXXX")"
trap 'rm -rf "$SANDBOX"' EXIT
export FIXTURE_ROOT="$SANDBOX"
mkdir -p "$SANDBOX/tools" "$SANDBOX/output/bin"
cat > "$SANDBOX/tools/nix-build" <<'STUB'
#!/bin/sh
case "$1" in
    */native-harness.nix) lane=native ;;
    */suspend-harness.nix) lane=suspend ;;
    *) exit 22 ;;
esac
echo "$lane" >> "$FIXTURE_ROOT/builds"
[ "$FIXTURE_MODE" != "$lane-error" ] || exit 23
if [ "$FIXTURE_MODE" = "$lane-missing" ]; then
    echo "$FIXTURE_ROOT/missing"
else
    echo "$FIXTURE_ROOT/output"
fi
STUB
cat > "$SANDBOX/tools/nix-instantiate" <<'STUB'
#!/bin/sh
exit 0
STUB
cat > "$SANDBOX/tools/python3" <<'STUB'
#!/bin/sh
touch "$FIXTURE_ROOT/tests-called"
if [ "$GOODIX_NATIVE_TESTS" = required ]; then
    [ "$GOODIX_NATIVE_HARNESS" = "$FIXTURE_ROOT/output/bin/test_ssm_teardown" ] || exit 42
    "$GOODIX_NATIVE_HARNESS" || exit 43
else
    [ -z "${GOODIX_NATIVE_HARNESS+x}" ] || exit 44
fi
if [ "$GOODIX_SUSPEND_TESTS" = required ]; then
    [ "$GOODIX_SUSPEND_HARNESS" = "$FIXTURE_ROOT/output/bin/test_suspend_recovery" ] || exit 45
    [ "$GOODIX_SUSPEND_DISPATCH_HARNESS" = "$FIXTURE_ROOT/output/bin/test_idle_suspend_dispatch" ] || exit 46
    "$GOODIX_SUSPEND_HARNESS" && "$GOODIX_SUSPEND_DISPATCH_HARNESS" || exit 47
else
    [ -z "${GOODIX_SUSPEND_HARNESS+x}${GOODIX_SUSPEND_DISPATCH_HARNESS+x}" ] || exit 48
fi
STUB
for binary in test_ssm_teardown test_suspend_recovery test_idle_suspend_dispatch; do
    printf '#!/bin/sh\nexit 0\n' > "$SANDBOX/output/bin/$binary"
done
chmod +x "$SANDBOX/tools/"* "$SANDBOX/output/bin/"*

run_fixture() {
    rm -f "$SANDBOX/builds" "$SANDBOX/tests-called"
    rc=0
    FIXTURE_MODE="$1" GOODIX_NATIVE_TESTS="$2" GOODIX_SUSPEND_TESTS="$3" \
        GOODIX_NATIVE_HARNESS=/stale/native GOODIX_SUSPEND_HARNESS=/stale/suspend \
        GOODIX_SUSPEND_DISPATCH_HARNESS=/stale/dispatch PATH="$SANDBOX/tools:$PATH" \
        bash "$ROOT/tests/run_all_tests.sh" > "$SANDBOX/out.log" 2>&1 || rc=$?
}

for lane in native suspend; do
    for failure in error missing; do
        run_fixture "$lane-$failure" required required
        test "$rc" -ne 0
        grep -qx "$lane" "$SANDBOX/builds"
        test ! -f "$SANDBOX/tests-called"
        echo "ok: required lane stops on $lane build $failure, ignoring inherited harnesses"
    done
done

run_fixture success required required
test "$rc" -eq 0
test "$(cat "$SANDBOX/builds")" = $'native\nsuspend'
test -f "$SANDBOX/tests-called"
echo 'ok: required lane builds each harness once and passes every executable to tests'

mv "$SANDBOX/output/bin/test_idle_suspend_dispatch" "$SANDBOX/dispatch"
run_fixture success required required
test "$rc" -ne 0
test ! -f "$SANDBOX/tests-called"
mv "$SANDBOX/dispatch" "$SANDBOX/output/bin/test_idle_suspend_dispatch"
echo 'ok: incomplete suspend pair fails before discovery'

printf '#!/bin/sh\nexit 7\n' > "$SANDBOX/output/bin/test_ssm_teardown"
run_fixture success required required
test "$rc" -ne 0
test -f "$SANDBOX/tests-called"
echo 'ok: native execution failure fails the required lane'

run_fixture native-error skip skip
test "$rc" -eq 0
test ! -f "$SANDBOX/builds"
grep -q 'SKIP native harness (explicit' "$SANDBOX/out.log"
grep -q 'SKIP suspend harnesses (explicit' "$SANDBOX/out.log"
echo 'ok: optional skips are explicit and do not build'

run_fixture native-error skip required
test "$rc" -eq 0
test "$(cat "$SANDBOX/builds")" = suspend
echo 'ok: suspend-only mode builds and runs independently'

for modes in 'invalid required' 'required invalid'; do
    read -r native_mode suspend_mode <<< "$modes"
    run_fixture success "$native_mode" "$suspend_mode"
    test "$rc" -ne 0
    test ! -f "$SANDBOX/builds"
    test ! -f "$SANDBOX/tests-called"
    echo "ok: invalid mode fails before either build ($modes)"
done

# Check the real unittest gate, not just the runner stubs above.
cd "$ROOT"
case_name=tests.tier5_adversarial.test_m1_c1_lifecycle_adversarial.TestM1C1LifecycleAdversarial.test_native_c_ssm_and_cancellation_invariants
if GOODIX_NATIVE_TESTS=required GOODIX_NATIVE_HARNESS="$SANDBOX/absent" \
    python3 -m unittest "$case_name" > "$SANDBOX/unit.log" 2>&1; then
    echo 'FAIL: missing required harness passed unittest' >&2
    exit 1
fi
grep -q 'Native harness unavailable' "$SANDBOX/unit.log"
GOODIX_NATIVE_TESTS=skip GOODIX_NATIVE_HARNESS="$SANDBOX/absent" \
    python3 -m unittest "$case_name" > "$SANDBOX/unit.log" 2>&1
grep -q 'OK (skipped=1)' "$SANDBOX/unit.log"
echo 'ok: real unittest rejects missing harness and reports explicit skip'
