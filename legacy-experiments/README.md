# Research archive

These are historical experiments, not supported tools or release tests. Some
scripts send commands directly to the sensor; do not run them casually. Use
`bash tests/run_all_tests.sh` for the supported software checks.

The production driver uses the Milan engine. Obsolete NBIS/Bozorth matching,
minutiae and preprocessing probes, their replay helper and benchmark output
were removed during cleanup. Their source remains in Git; for example,
`git show f91b1eb:legacy-experiments/test_match.c` retrieves the old match probe.

Remaining probes include evidence for engine contracts and archived capture
formats used by tests. They may require private captures, obsolete build paths,
or manual setup. Their presence does not establish current hardware reliability.

## Retired Milan and enrollment probes

Six experimental C programs are archived in commit
`9a6a93e7d5607768b745bd4dc561a2928976d1a0`. Their results and build notes remain
in tickets 68, 71, 72, 76 and 78–82 under `.scratch/goodix-5e0a/issues/`.
Restore the source files in a research checkout with Git.

```sh
git restore --source=9a6a93e7d5607768b745bd4dc561a2928976d1a0 -- \
  legacy-experiments/test_best_of_n_adversarial.c \
  legacy-experiments/test_enroll_live_burst.c \
  legacy-experiments/test_getquality_contrast.c \
  legacy-experiments/test_goodix_loader.c \
  legacy-experiments/test_goodix_shootout.c \
  legacy-experiments/test_residual_range_proxy.c
```

Some historical commands use `experiments/` or a machine-specific DLL path.
The path in this archive is `legacy-experiments/`, and the repository's engine
DLL is under `windows_driver/`. Several probes still expect private frame files
or generated templates. The contrast and residual probes use templates produced
by earlier Milan experiments. To reproduce a run, supply the original inputs
and follow the ticket's sample and build notes.
