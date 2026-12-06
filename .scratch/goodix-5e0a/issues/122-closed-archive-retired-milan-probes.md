# 122. Archive six retired Milan probes

**Status:** closed — confirmed with source comparison and software tests

Six historical C programs accounted for 6,441 lines and were outside the driver, installer, CI, and software tests. Their findings remain in the original tickets. The archive index records the full source commit, exact restore command, and historical inputs. Two reviewers restored the six source files from Git and verified them against the baseline.

Acceptance for this archival change is a byte-identical driver, build, installer, and test tree for the archival commit, plus successful recovery of all six files. The archive branch meets both checks. Its software run passed 274 tests and skipped 8. No runtime or journal change is expected from this archival change.
