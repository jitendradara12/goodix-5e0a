# Native software tests

On x86_64 Linux, install Nix with a working `<nixpkgs>` channel or `NIX_PATH`,
plus Bash, coreutils `timeout`, and Python 3. The suite uses Python's standard library. No sensor,
root access, fprintd, or suspend is needed. Nix needs access to its daemon/store
and network access for sources and dependencies not already cached.

From a checkout:

```sh
bash tests/fixtures/runner_summary/run_check.sh
bash tests/fixtures/native_lane/run_check.sh
bash tests/run_all_tests.sh
```

The runner defaults to required native and suspend checks. It builds each set
of C harnesses once before discovery and fails if a build fails, an executable
is missing, or a required unittest case does not pass. It uses binaries from
the current checkout's Nix builds. The summary counts whole skipped cases
separately. A case with skipped subtests counts as executed and its skips are
listed in the unittest output.

`scripts/native-harness.nix` reuses `libfprint-goodix.nix`: its fixed upstream
revision/hash, repository patch, Meson options, compiler and dependencies
including GLib, GUsb, libusb, Pixman, OpenSSL, NSS/NSPR and introspection tools.
It compiles and runs the eight simulated SSM/cancellation invariants and a
production protocol-codec checksum round-trip across all 256 command bytes
during the Nix build. Each executable is packaged, and the SSM binary uses its
library RUNPATH.

The same build runs `test_milan_raster` against the production bridge with
algorithm exports stubbed. It checks all 5,120 transposed pixels at quality,
enrollment, verification and gallery calls, buffer lifetime, gallery error
cleanup and the existing positive-score match decision. No DLL or sensor is used.

`test_bandpass` compares the production filter with the historical scalar
implementation. One fractional frame checks the exact box means at every pixel
for both radii, including clipped edges. Edge fixtures and 4,096 deterministic
synthetic frames check output bytes, acceptance status and residual extrema.
With a C compiler and GLib development headers, you can run this test and its
optional CPU benchmark independently of Nix.

```sh
test_dir=$(mktemp -d)
cc -O2 -Wall -Wextra -Werror tests/tier5_adversarial/test_bandpass_c.c \
  $(pkg-config --cflags --libs glib-2.0) -lm -o "$test_dir/test_bandpass"
"$test_dir/test_bandpass"
"$test_dir/test_bandpass" --benchmark
```

The benchmark alternates the two implementations over seven run pairs and
reports microseconds per synthetic frame. It measures host normalization time.

`scripts/suspend-harness.nix` also compiles the production driver with mocked
transport. It checks lifecycle recovery and frame normalization: contact and
flat-frame rejection, band-pass edge behavior, an analytic impulse response and
saturation. It also checks tagged-print round trips and rejects incompatible
or malformed saved prints. The frame
checks use synthetic pixels, not private captures or a Python implementation.
The same real-driver harness now runs cold OTP selection for both known
profiles, warm reuse without an OTP read, full re-read after a failed warm
handshake, malformed-OTP fallback, and transport-error termination before TLS.
It checks the configuration actually passed to the upload callback.

CI runs these checks plus installer/cleanup fixtures and a downstream fprintd
build in the `Required native software tests` job with
`GOODIX_NATIVE_TESTS=required`, without a skip or continue-on-error fallback.
The downstream build catches API/version incompatibilities the driver harness
cannot; run it locally with:

```sh
nix-build --no-out-link -E 'let pkgs = import <nixpkgs> {}; in pkgs.fprintd.override { libfprint = pkgs.callPackage ./libfprint-goodix.nix {}; }'
```

Repository branch protection must select that job if merging is to require it.
To use the same nixpkgs revision as CI:

```sh
export NIX_PATH=nixpkgs=https://github.com/NixOS/nixpkgs/archive/b1b875982b17dabde9b4a37f3e229e74913e6db3.tar.gz
bash tests/run_all_tests.sh
```

For a single native test:

```sh
export GOODIX_NATIVE_HARNESS="$(bash scripts/build_native_harness.sh)"
python3 -m unittest tests.tier5_adversarial.test_m1_c1_lifecycle_adversarial.TestM1C1LifecycleAdversarial.test_native_c_ssm_and_cancellation_invariants -v
```

For local Python-only work without Nix, explicitly opt out:

```sh
GOODIX_NATIVE_TESTS=skip bash tests/run_all_tests.sh
```

These tests do not establish hardware behavior or release readiness.
