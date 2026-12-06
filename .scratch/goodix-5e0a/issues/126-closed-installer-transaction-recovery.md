# 126. Preserve existing drop-ins and publish complete build-only output

**Status:** closed — confirmed with unprivileged installer fixtures

The old installer refused an unrelated fprintd drop-in directory and a failed `--build-only` copy could leave an output path that blocked retry. The installer now preserves existing directories and unrelated drop-ins. It refuses an existing `90-goodix.conf` and still understands the previous uninstall marker. Build-only mode publishes the complete stage with a same-filesystem rename that preserves a competing destination.

Confirm if a mock reload failure or interrupted publication rolls back the installer’s files, admin drop-ins retain their contents, and a failed staged copy can be retried. Falsify if rollback leaves an owned drop-in behind, an existing file changes, or an incomplete stage occupies the requested target. The fixture suite also checks legacy uninstall records and literal paths. It passed 15 tests with one NixOS-only skip. No live systemd, PAM, or sensor changes were made in this test.
