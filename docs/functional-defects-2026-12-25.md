# SHT3x-main functional bug audit

2026-12-25 · [`main` at `d5038e78e058`](https://github.com/janhavelka/SHT3x-main/commit/d5038e78e058ec28368b925464f26909b68bf725)

**1 confirmed finding · Low · Fixed**

Fixed in [`294d3cf`](https://github.com/janhavelka/SHT3x-main/commit/294d3cf13d645f05d7a55f1890c94e1376ede611).
The snapshot now reports interruption only after a Break transfer attempt.
Rerunning the host reproduction with the fix produced
`modeInterrupted=0 statusValid=0 restored=1` when the offline latch blocked
the write. The following native regressions failed before the fix and
passed afterward.

- `test_status_restore_offline_latch_never_attempts_break`
- `test_status_restore_timeout_before_break_preserves_mode`
- `test_status_restore_preflight_rejection_preserves_mode`

Rechecked 2026-12-26 against `3d8f778`. The existing ambiguous Break timeout test covers an attempted transfer. The latch case here exits before any transport attempt.

## Original review and evidence

Core C++17 driver lifecycle, cooperative measurement and reconciliation jobs, status and recovery, periodic scheduling, conversion and cache paths. Reviewed public contracts, native suite coverage and shared CLI job ownership.

The [original C++17 investigation](https://github.com/janhavelka/SHT3x-main/blob/915990acd987055039f6cac2a97fdaae5b3b1b96/docs/functional-audit-2026-12-25.md)
used a fake transport to latch OFFLINE on a failed periodic Fetch Data command.
The subsequent status-with-restore call made zero I2C callbacks and left the
driver's periodic flag set, yet reported `modeInterrupted=true` and
`restored=false`. The native suite covered an ambiguous Break timeout and
successful restoration, leaving the zero-I2C case untested.

The native Unity test binary passed all 135 tests with none ignored. It was built directly from the driver and test sources with MinGW GCC 15.1 on Windows.

[`src/SHT3x.cpp:199-390`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L199-L390) · [`src/SHT3x.cpp:397-744`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L397-L744) · [`src/SHT3x.cpp:876-1108`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L876-L1108) · [`src/SHT3x.cpp:1110-1889`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1110-L1889) · [`src/SHT3x.cpp:1994-2324`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1994-L2324) · [`src/SHT3x.cpp:2371-2873`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2371-L2873) · [`include/SHT3x/SHT3x.h:263-311`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L263-L311) · [`include/SHT3x/SHT3x.h:345-418`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L345-L418) · [`examples/common/Sht3xCli.cpp:1009-1181`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/examples/common/Sht3xCli.cpp#L1009-L1181) · [`test/test_basic.cpp:2814-2840`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/test/test_basic.cpp#L2814-L2840) · [`.github/workflows/ci.yml:40-65`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/.github/workflows/ci.yml#L40-L65)

## 1. Status-with-restore reports an interruption even when Break never reaches the transport

**Original assessment (low severity).** The offline latch works. The incorrect snapshot flags
also appear in the shared CLI. The driver retains its local mode, but a failed
Fetch Data command leaves the physical sensor state unverified.

[`include/SHT3x/SHT3x.h:165-174`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L165-L174) · [`src/SHT3x.cpp:1453-1478`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1453-L1478) · [`src/SHT3x.cpp:2371-2377`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2371-L2377) · [`src/SHT3x.cpp:2457-2465`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2457-L2465) · [`src/SHT3x.cpp:2842-2857`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2842-L2857) · [`examples/common/Sht3xCli.cpp:639-646`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/examples/common/Sht3xCli.cpp#L639-L646)

**Reproduction.** Begin with `LATCH_OFFLINE` and `offlineThreshold=1`. Start
periodic or ART mode, request a measurement and poll when due. Return
`I2C_NACK_ADDR` from the Fetch Data write. After the job terminates, clear the
transport log and call `readStatusWithModeRestore()`.

**Rechecked 2026-12-27 against `b53d9e9`.** The driver set both flags from the
initial mode before calling `_stopPeriodicInternal()`. An early return kept
those values. The [README](https://github.com/janhavelka/SHT3x-main/blob/b53d9e9b01e97819c7663cf75368866a89108b97/README.md#L401)
described `modeInterrupted` in terms of sending Break and the
[header](https://github.com/janhavelka/SHT3x-main/blob/b53d9e9b01e97819c7663cf75368866a89108b97/include/SHT3x/SHT3x.h#L173)
in terms of stopping acquisition. Both ruled out an interruption when the
write never started.

The host probe produced the same results in periodic and ART modes. Counts
cover only the status-with-restore call. The flag pair is `modeInterrupted`,
then `restored`.

| Case | Result | I2C writes / reads | Observed flags | Assessment |
| --- | --- | --- | --- | --- |
| Offline latch at threshold 1 or 5 | `BUSY` | 0 / 0 | true, false | Incorrect. No restore was needed. |
| Clock stalled during command spacing | `TIMEOUT` | 0 / 0 | true, false | Same defect before the write. |
| Break callback timed out | `I2C_TIMEOUT` | 1 / 0 | true, false | Transfer attempted. Hardware effect uncertain. |
| Clock stalled after accepted Break | `TIMEOUT` | 1 / 0 | true, false | Driver entered single-shot mode before the wait failed. |
| `OBSERVE_ONLY` after a failed fetch, subsequent transfers successful | `OK` | 3 / 1 | true, true | Status read and restart succeeded. |

With five consecutive Fetch Data failures, the host-built CLI printed
`initialMode=PERIODIC finalMode=PERIODIC modeInterrupted=1 statusValid=0 restored=0`
for `status_restore confirm`. The top-level result and `stopStatus` both reported
`BUSY`. The existing 135 native tests passed. No hardware was exercised.

**Regression criteria.** Preserve `modeInterrupted=false` and `restored=true`
when the call exits before the Break write. Check unchanged local mode and
health counters, the stop error, `statusValid=false` and
`statusReadStatus=UNSUPPORTED`. Keep the attempted-transfer timeout test.
The same `TIMEOUT` code can occur on either side of the write, so the error
code alone cannot identify whether Break was attempted.
