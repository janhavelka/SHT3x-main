# Integrating SHT3x Into A Larger Firmware

This guide is for firmware that already owns an I2C bus and a scheduler, and
wants to add SHT3x as one device among several.

If you only want to bring up a sensor on the bench, use the diagnostic CLI
examples instead — see [hardware.md](hardware.md).

## Ownership Boundary

Use one maintained driver across products. For example, reproduce a bad
CRC on one word with a fixed reply in the driver tests. Correct shared
validation here, then replay that reply through each firmware adapter.
Check that a failed sample cannot replace the last valid measurement as
fresh. When embedding sources, keep the exact upstream revision, license
and any patches with the copy. Refresh it explicitly on upgrade.

```text
Application I2C task
    -> your private SHT3x adapter
        -> SHT3x driver
            -> injected, timeout-bounded I2C callbacks
                -> the task-owned shared bus
```

- **The application owns** the bus, pins, clock, bus timeouts, the request
  queue, deadlines, retries, application-level health, and bus recovery.
- **Your adapter** translates owner requests and transport results. It should
  not retry, recover, or leak library types through your product's public
  interfaces.
- **This library owns** SHT3x commands, CRC, command spacing, acquisition modes,
  chip-local state, and chip-local diagnostics. It never owns or reconfigures
  the bus.

Keep the driver instance private to one adapter. It is not thread-safe and not
ISR-safe; serialize access in the owning task.

## Cooperative Flow

1. Provide exact-byte-count, timeout-bounded transport callbacks and the three
   required timing hooks (`nowMs`, `nowUs`, `cooperativeYield`). Set
   `HealthPolicy::OBSERVE_ONLY` if your application — not the driver — is the
   admission-policy owner.
2. Call `bind()` to validate and store configuration. This performs zero I2C, so
   it cannot fail because the device is absent.
3. On first use, and after any owner-level bus recovery, submit a nonzero
   `JobRequest` to `requestEnsureIdle()`. Advance it with
   `pollJob(nowMs, 1, result)` until it returns a terminal result. This is the
   owner-safe way to establish a verified acquisition baseline. The synchronous
   `begin()`, `softReset()`, `recover()`,
   `resetToDefaults()` and `resetAndRestore()` also establish it, at the
   blocking cost described under "Synchronous Helpers" below.
4. For a sample, call `requestMeasurement(JobRequest)` and poll the same way.
   Consume every terminal result immediately and check that `result.requestId`
   matches the request you issued.
5. Read successful samples with `getMeasurementMilli()` if you want to stay off
   floating point. Nearest rounding is the default; pass
   `MilliRounding::TRUNCATE_SCALED` when an existing contract requires
   truncating the positive scaled ratio before the temperature offset.
6. Set `singleShotMeasurementMarginMs` explicitly if you need a fixed
   conversion wait. The wait is the datasheet maximum rounded up to whole
   milliseconds, plus an unconditional 1 ms allowance for millisecond-timestamp
   truncation, plus this margin, which defaults to 1 ms.
7. Cancel only between polls, with `cancelJob()`. Cancellation is bus-silent.
   Do not cancel and forget a job that may have changed hardware state: either
   let it reach its terminal result, or cancel it and then schedule
   `requestEnsureIdle()` before assuming the device is idle.

Each `pollJob()` performs at most one transport callback. Polls before a wait
expires perform none. A poll at conversion completion can issue the read if
command spacing permits. Even a zero-budget poll can return a terminal timeout.

## Synchronous Helpers

`recover()`, `resetToDefaults()`, `resetAndRestore()` and `begin()` are
synchronous. Budget for command spacing before writes and reads as well as
the Break and reset waits.

```text
time budget = (I2C callbacks x i2cTimeoutMs) + command spacing + settle waits
            + your own busReset/hardReset callback time
```

The full recovery ladder uses up to 13 I2C callbacks and one call each to
`busReset` and `hardReset`. Restoring cached settings adds up to 16 I2C
callbacks. At the default 50 ms timeout, the I2C portion alone can take
650 ms for `recover()` or 1450 ms for `resetAndRestore()`. Bound your own
reset callbacks. For an owner with a short tick or watchdog, use
`requestEnsureIdle()` to spread reconciliation across polls.

`readStatusWithModeRestore()` uses at most four I2C callbacks for Break,
the status command and read, then restart. Inspect `stopStatus`,
`statusReadStatus` and `restoreStatus` to locate a failure. `BUSY` alone
cannot identify the step. If admission or preflight prevents Break,
`modeInterrupted` stays false and `restored` stays true. An attempted
Break sets `modeInterrupted` even when its physical effect is uncertain.
If the stop fails, restart is skipped and `restoreStatus` stays OK.
Check `restored` to determine whether acquisition resumed after Break.

If your scheduler keeps 64-bit deadlines, pass the low 32 bits into
`JobRequest::deadlineMs`. The driver's comparisons are wrap-safe as long as the
deadline is within `INT32_MAX` milliseconds of the request.

## Transport Contract

Return the most specific error your backend can *prove*:

| Code | Meaning |
| --- | --- |
| `Err::I2C_NACK_ADDR` | address NACK |
| `Err::I2C_NACK_DATA` | data NACK |
| `Err::I2C_NACK_READ` | read-header NACK |
| `Err::I2C_TIMEOUT` | transfer timeout |
| `Err::I2C_BUS` | bus or arbitration error |
| `Err::I2C_ERROR` | anything the backend cannot distinguish |

Rules that matter in practice:

- The driver issues a command write, waits, then calls `i2cWriteRead()` with
  `txLen == 0`. Never implement a combined write+read with a repeated start.
- Do not advertise `TransportCapability::READ_HEADER_NACK` unless the backend
  really can distinguish a read-header NACK from every other failure. Arduino
  `Wire` cannot: a zero-length `requestFrom()` is ambiguous, so it must map to
  `Err::I2C_ERROR`.
- Callbacks must return within `timeoutMs`, must not block unbounded, and must
  not call back into the same driver instance.
- Before starting bus I/O, the adapter must ensure the backend's effective
  timeout is no longer than the supplied `timeoutMs`. For a shared Arduino
  `Wire` instance, configure its timeout once in the bus owner and reject an
  incompatible callback budget before bus access. Measuring elapsed time can
  detect an overrun, but cannot prevent one.
- Once bus I/O has started, report failures with the transport error family
  above. Reserve `INVALID_CONFIG` and `INVALID_PARAM` for checks that reject the
  callback before bus access; the driver intentionally excludes those codes
  from transport-health accounting.
- I2C transfer callbacks must not own or reconfigure bus pins, the reset pin, global bus
  timeouts, or any other bus-manager policy.

## Presence And Health

- `probe()` maps only `I2C_NACK_ADDR` to `DEVICE_NOT_FOUND`. The address did
  not respond during that probe. Data NACKs and read-header NACKs do not
  establish absence. A periodic Fetch Data read can NACK when no sample is ready.
- `DriverState::READY` is local health and admission state. It is not proof of
  presence, and not proof that the application's data is good.
- `hardwareStateValid()` is the separate question of whether the driver has
  verified the sensor's acquisition state. Passive `bind()` leaves it false.
- Only the application or bus manager should enable general-call reset.
  It is disabled by default. The direct `generalCallReset()` sends one timed
  write after command spacing and observes a bounded 3 ms reset wait.
  OK means the broadcast succeeded and settled. There is no target read.
  An ACK counts only as transport success and preserves any offline latch.
  A failed transfer increments both transport and logical failures once.
  Even a failed write may have reset devices. After a transfer attempt,
  including a failed settle wait, treat acquisition state as unverified.

SHT3x-DIS v6 (February 2019), §4.9 Table 15, specifies the reset byte
`0x06` at address `0x00`. NXP UM10204 rev. 7.0 (October 2021), §3.1.13,
explains that the controller cannot tell which devices acknowledged a
general call. If your application used a direct broadcast as proof of
target state, drive `requestEnsureIdle()` to completion as in step 3 or
require successful `recover()`.
When the recovery ladder uses a broadcast, it checks an addressed status
response, including CRC and command/checksum diagnostics, before succeeding.

## Pinning

Pin the reviewed immutable commit in production firmware:

```ini
lib_deps =
  https://github.com/janhavelka/SHT3x-main.git#<reviewed-full-commit-sha>
```

A release tag is only equivalent to a commit pin if you have verified which
commit that tag actually points at.
