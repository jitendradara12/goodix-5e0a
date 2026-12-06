# Ordered band-pass accumulation benchmark

The scalar reference is from `9a6a93e7d5607768b745bd4dc561a2928976d1a0`.
The candidate tested was `83b638c4e30d7e3935395c2209d522b9c2ac0789`.
Both were compiled into the same test executable for each compiler and linked
to GLib 2.84.4. The host was an x86-64 Cloud VM on an AMD EPYC 7763, with
the benchmark pinned to vCPU 2. Each measurement timed 1,024 normalizations
using the same 32 deterministic synthetic 12-bit frames. The first implementation
alternated across seven pairs. Values below are microseconds per frame.

| Pair | GCC 14.2 scalar | GCC 14.2 ordered | Clang 19.1.7 scalar | Clang 19.1.7 ordered |
| --- | ---: | ---: | ---: | ---: |
| 1 | 515.01 | 365.83 | 508.96 | 151.64 |
| 2 | 498.55 | 368.43 | 522.10 | 155.19 |
| 3 | 514.58 | 441.29 | 768.30 | 161.94 |
| 4 | 513.26 | 405.91 | 512.67 | 138.72 |
| 5 | 526.08 | 387.38 | 726.57 | 316.51 |
| 6 | 521.03 | 361.69 | 513.79 | 154.98 |
| 7 | 506.03 | 466.46 | 604.46 | 170.29 |
| Median | 514.58 | 387.38 | 522.10 | 155.19 |

Median elapsed time per frame fell 24.7% with GCC and 70.3% with Clang. Four frames at
those median rates would save about 0.51 ms and 1.47 ms respectively. These
measurements cover normalization on the Cloud CPU. End-to-end timing and
compatibility with existing enrollments remain to be verified on the laptop.

## Reproduce

Use GCC 14.2 or Clang 19.1.7 with the matching GLib development headers.
Choose a CPU in the current process's affinity mask for `taskset`.

```sh
bandpass_output=$(mktemp -d)
for bandpass_cc in gcc clang; do
  "$bandpass_cc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    tests/tier5_adversarial/test_bandpass_c.c \
    $(pkg-config --cflags --libs glib-2.0) -lm \
    -o "$bandpass_output/test_bandpass-$bandpass_cc"
  "$bandpass_output/test_bandpass-$bandpass_cc"
  taskset -c 2 "$bandpass_output/test_bandpass-$bandpass_cc" --benchmark
done
```

Both compilers passed all three test groups. One fractional frame matched
the scalar box means at every pixel for both radii, including clipped edges.
Contact-boundary and corner fixtures and 4,096 deterministic synthetic frames
matched the scalar normalized bytes, acceptance status and residual extrema.
Reversing the per-pixel column addition order in a temporary copy caused
the clipped-window test to fail as expected.

Both compiler builds also passed with `-O1 -g -fno-omit-frame-pointer
-fsanitize=address,undefined -no-pie` in place of `-O2` and
`UBSAN_OPTIONS=halt_on_error=1`. GCC passed with `ASAN_OPTIONS=detect_leaks=1`
outside the command sandbox, which allowed the leak checker's process
inspection. Clang passed with `ASAN_OPTIONS=detect_leaks=0` inside the sandbox.
The repository's Python/software lane recorded 274 passes and eight skips
with native and suspend builds explicitly disabled for that run.
