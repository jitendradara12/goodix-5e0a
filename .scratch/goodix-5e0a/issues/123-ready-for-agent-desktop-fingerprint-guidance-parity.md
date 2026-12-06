# 123. Compare desktop fingerprint guidance with Windows

**Status:** ready-for-agent

On the same dual-boot Realme Book Prime, record when Windows, GNOME, and KDE ask the user to center a finger, hold longer, lift before retrying, and continue enrollment. Start by checking the fprintd D-Bus status mappings with software fixtures. Use desktop Settings and a lock-screen test session for live comparisons. Preserve password fallback, matcher behavior, enrollment format, and retry limits.

Before changing a client or driver message, identify which layer loses the guidance. Compare only phases that are observable on both systems. For latency, record the desktop prompt, physical touch, and result after reboot and resume, and for attempts inside and outside the parked-session TTL. Ticket 93 measured about 28 ms from the warm action to the finger-wait command. About 97.5% of the post-reuse interval was inside the chip-enable and D6 command envelopes. Measure on the laptop before attempting to tune those commands.

Confirm a guidance gap if fprintd emits the intended status but a Linux client repeatedly shows no corresponding instruction, or if progress advances more than once during a steady hold. Falsify the proposed gap if guidance and progress are consistent in the corresponding scenarios. Record interrupted or unobservable phases as inconclusive. Run the two 20-second phases in the hardware guide and retain numeric timings and status transitions.
