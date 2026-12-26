# SHT3x-main functional bug audit

2026-12-25 · [`main` at `d5038e78e058`](https://github.com/janhavelka/SHT3x-main/commit/d5038e78e058ec28368b925464f26909b68bf725)

**1 open finding** · 1 low

Rechecked 2026-12-26 against `3d8f778`. The existing ambiguous Break timeout test covers an attempted transfer. The latch case here exits before any transport attempt.

## Original review and evidence

Core C++17 driver lifecycle, cooperative measurement and reconciliation jobs, status and recovery, periodic scheduling, conversion and cache paths. Reviewed public contracts, native suite coverage and shared CLI job ownership.

Reviewed source paths and contracts and compiled a focused C++17 fake-transport probe against the unchanged snapshot with g++. The probe latched OFFLINE on a failed periodic Fetch Data command and confirmed that the subsequent status-with-restore call made zero callbacks, left periodic acquisition active, yet reported modeInterrupted=true and restored=false. Existing native tests cover ambiguous Break timeout and successful restoration but do not distinguish a zero-I2C admission denial. No physical sensor or live service used.

The native Unity test binary passed all 135 tests with none ignored. It was built directly from the driver and test sources with MinGW GCC 15.1 on Windows.

[`src/SHT3x.cpp:199-390`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L199-L390) · [`src/SHT3x.cpp:397-744`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L397-L744) · [`src/SHT3x.cpp:876-1108`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L876-L1108) · [`src/SHT3x.cpp:1110-1889`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1110-L1889) · [`src/SHT3x.cpp:1994-2324`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1994-L2324) · [`src/SHT3x.cpp:2371-2873`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2371-L2873) · [`include/SHT3x/SHT3x.h:263-311`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L263-L311) · [`include/SHT3x/SHT3x.h:345-418`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L345-L418) · [`examples/common/Sht3xCli.cpp:1009-1181`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/examples/common/Sht3xCli.cpp#L1009-L1181) · [`test/test_basic.cpp:2814-2840`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/test/test_basic.cpp#L2814-L2840) · [`.github/workflows/ci.yml:40-65`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/.github/workflows/ci.yml#L40-L65)

## 1. Status-with-restore reports an acquisition interruption when the offline latch prevents all I2C

**Low** · Only the snapshot and CLI misreport the interruption. The latch correctly blocks the transaction and the driver stays in periodic mode.

[`include/SHT3x/SHT3x.h:165-174`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/include/SHT3x/SHT3x.h#L165-L174) · [`src/SHT3x.cpp:1453-1478`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L1453-L1478) · [`src/SHT3x.cpp:2371-2377`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2371-L2377) · [`src/SHT3x.cpp:2457-2465`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2457-L2465) · [`src/SHT3x.cpp:2842-2857`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/src/SHT3x.cpp#L2842-L2857) · [`examples/common/Sht3xCli.cpp:639-646`](https://github.com/janhavelka/SHT3x-main/blob/d5038e78e058ec28368b925464f26909b68bf725/examples/common/Sht3xCli.cpp#L639-L646)

**Reproduction** Begin a driver with LATCH_OFFLINE and offlineThreshold=1, start periodic mode, then fail a Fetch Data write with I2C_NACK_ADDR. Call readStatusWithModeRestore() while OFFLINE.

**Observed behavior** The latch denies Break and returns BUSY without a transport callback. The driver remains in periodic mode and sends no Break, yet `modeInterrupted` is true and `restored` is false. These fields contradict their public effect contract and misreport the acquisition interruption to the diagnostic CLI and callers.

**Recommended fix** Separate restore intent from confirmed interruption. On a zero-I2C admission denial, preserve modeInterrupted=false and restored=true. Report known interrupted state when Break was accepted and retain explicit stop failure information for uncertain transfers.

**Regression test** Extend the public status-with-restore tests with a latched-OFFLINE periodic driver. Assert BUSY, no transport callbacks, unchanged periodic mode, modeInterrupted=false and restored=true.
