# 121. Keep activation timing attempts within a boot

**Status:** closed — confirmed with software fixtures

Ticket 93's analyzer groups journal events by host and PID. A saved journal can span boots, and fprintd can reuse its PID. If an attempt starts before a reboot, unrelated commands after the reboot could complete it and enter the latency summary. A wall-clock reset could also stop the analysis outright.

The analyzer now closes pending attempts with `incomplete:boot-boundary` and resets per-PID clock tracking at the standard `journalctl` boot separator. The existing command-line options and JSON fields still apply. Input that omits boot separators cannot establish where a reboot occurred.

The regression fixture predicts one completed attempt from a two-boot journal with reused PIDs; the previous parser reported three. A separate fixture predicts successful parsing when the clock goes backwards between boots and continued rejection when it goes backwards within a boot. The 13 activation timing tests and 21 resource sampler tests passed. The change applies to offline diagnostics, so there is no driver journal signature or hardware deployment for this ticket.
