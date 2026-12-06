# 127. Measure ordered band-pass accumulation on the target laptop

**Status:** ready-for-hardware-verify

The separate `dev/bandpass-parallel-experiment` branch gives the compiler independent output pixels to process while preserving each pixel's floating-point addition order. Keep the existing driver path on development until the candidate has passed hardware checks. Compare the candidate to the scalar implementation with identical raster inputs and compiler settings. Measure the CPU routine separately from end-to-end verification.

Confirm if synthetic outputs and intermediate means remain exact, production compilation preserves the result, and repeated measurements show a CPU reduction on the Realme. For deployed validation, require a quiet timestamped 20-second idle phase, a single advance during the timestamped 20-second hold, matching behavior with isolated copies of baseline enrollments, normal 12-touch enrollment, and unchanged original storage after restoration. Falsify if outputs, old-template behavior, or any hardware gate differs. Label a CPU-only win as such if end-to-end latency is indistinguishable from baseline. An interrupted or incomplete hardware run is inconclusive.
