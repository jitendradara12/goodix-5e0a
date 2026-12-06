#!/usr/bin/env bash
# Software checks only; no sensor access or hardware verification.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PYTHONPATH="${ROOT_DIR}:${ROOT_DIR}/legacy-experiments:${PYTHONPATH:-}"
cd "$ROOT_DIR"

export GOODIX_NATIVE_TESTS="${GOODIX_NATIVE_TESTS:-required}"
export GOODIX_SUSPEND_TESTS="${GOODIX_SUSPEND_TESTS:-$GOODIX_NATIVE_TESTS}"
# Integrated runs must build from this checkout, never reuse inherited binaries.
unset GOODIX_NATIVE_HARNESS GOODIX_SUSPEND_HARNESS GOODIX_SUSPEND_DISPATCH_HARNESS
case "$GOODIX_SUSPEND_TESTS" in
    required|skip) ;;
    *) echo 'GOODIX_SUSPEND_TESTS must be required or skip' >&2; exit 1 ;;
esac
case "$GOODIX_NATIVE_TESTS" in
    required)
        echo 'Building required native harness...'
        GOODIX_NATIVE_HARNESS=$(bash scripts/build_native_harness.sh)
        export GOODIX_NATIVE_HARNESS
        [[ -x "$GOODIX_NATIVE_HARNESS" ]] || { echo 'Required native harness unavailable' >&2; exit 1; }
        ;;
    skip) echo 'SKIP native harness (explicit GOODIX_NATIVE_TESTS=skip; not a required-lane pass)' ;;
    *) echo 'GOODIX_NATIVE_TESTS must be required or skip' >&2; exit 1 ;;
esac
case "$GOODIX_SUSPEND_TESTS" in
    required)
        echo 'Building required suspend harnesses...'
        suspend_output=$(timeout 1200 bash scripts/build_suspend_harness.sh)
        mapfile -t suspend_paths <<< "$suspend_output"
        if [[ ${#suspend_paths[@]} -ne 2 || ! -x ${suspend_paths[0]} || ! -x ${suspend_paths[1]} ]]; then
            echo 'Required suspend harnesses unavailable' >&2
            exit 1
        fi
        export GOODIX_SUSPEND_HARNESS="${suspend_paths[0]}"
        export GOODIX_SUSPEND_DISPATCH_HARNESS="${suspend_paths[1]}"
        ;;
    skip) echo 'SKIP suspend harnesses (explicit GOODIX_SUSPEND_TESTS=skip; not a required-lane pass)' ;;
esac

if command -v nix-instantiate >/dev/null 2>&1; then
    echo 'Evaluating Nix package and effective NixOS configuration...'
    nix-instantiate --eval -E "let pkgs = import <nixpkgs> {}; in pkgs.callPackage ${ROOT_DIR}/libfprint-goodix.nix {}" >/dev/null
    nix-instantiate --eval --strict tests/tier1_feature/test_f96_nixos_module.nix >/dev/null
else
    echo 'SKIP Nix evaluation (nix-instantiate not installed)'
fi

python3 tests/run_software_tiers.py
