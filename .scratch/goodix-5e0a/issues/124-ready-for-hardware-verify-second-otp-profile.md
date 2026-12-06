# 124. Verify the corrected OTP path on the second known unit

**Status:** ready-for-hardware-verify

Ticket 120 confirmed the corrected OTP activation path on the maintainer's unit and left the same run pending on Jet-Soup's unit. This run also supersedes ticket 112's investigation of the old raster and gain assumptions for Issue #12. Use the current driver and the standard isolated procedure in `docs/HARDWARE_TEST.md` without calibration overrides. The acceptance record needs the tested commit, filtered outcome report, and restoration result.

Confirm the corrected path if the journal shows an OTP read and successful upload of the expected second-unit config before finger waiting, the timestamped 20-second hands-off phase stays quiet, the timestamped 20-second hold causes one advance, 12-touch enrollment completes, and verification reports 5/5 genuine matches and 5/5 wrong-finger rejections. Confirm that original storage is unchanged after restoration. An unexpected selection, extra advance, verification mismatch, or storage change falsifies the corresponding prediction. A missing journal marker, interrupted phase, or setup failure is inconclusive. Review the report from this run before proposing a narrower experiment.
