# 128. Keep the Milan engine reachable from the NixOS fprintd unit

**Status:** closed — confirmed missing dependency and live recovery

On December 14, Nix GC deleted the Goodix flake source at 10:59:49 IST.
At 11:00:19 the driver logged `load_pe_file: open failed` with `errno=2`
for that exact source. Touch detection continued, but enrollment ended with
`Failed to start Milan enrollment context`. The generated unit contained
the DLL filename without a Nix reference because the module used `toString`.

Confirm if the old unit lacks the reference, restoring the locked source
gives a Milan load and a first-touch match, and the rebuilt unit directly
references the DLL. Falsify if the old unit retained the missing source or
the same open error persists with the expected file readable.

The module now interpolates the file. The regression test failed before the
fix and passed afterward. The rebuilt unit lists the standalone DLL in
`nix-store -q --references`. Both paths started an enrollment context offline.

Live recovery used the existing unit with the hash-checked source restored
and pinned. Hands off from 17:00:30 IST for 20 s produced no captures.
Holding from the first detected touch at 17:00:59 IST produced one match
on frame 1 after 33 ms. The client completed immediately. The rebuilt unit
was tested separately without activating a new system generation.

Next experiment after switching to the fixed module and routine GC:
repeat the two-phase verification with a fresh daemon. Expect a Milan load,
quiet idle, then one match. A missing DLL would falsify retention.
