# 125. Require native cases to pass and count unittest results directly

**Status:** closed — confirmed with software fixtures

The old runner reported minus three executed tests when three test methods each skipped two subtests. Its success status also depended on human-readable text to describe coverage. The runner now reads unittest results and requires the named lifecycle and suspend cases to pass in a required lane. It builds the suspend harness pair once and checks both executables before discovery.

Confirm if the runner counts each method once, refuses a required lane with an absent or skipped case even when the rest pass, and invokes the suspend build once. Falsify if the runner reports success with any of those gaps. The summary and native-lane fixtures exercise these cases. On the same offline suite and checkout, the old and new runner each reported 274 passed and 8 skipped. The new fixtures also passed when called outside the checkout. This ticket covers test orchestration and has no live driver signature.
