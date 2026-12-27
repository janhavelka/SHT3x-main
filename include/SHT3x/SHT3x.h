/// @file SHT3x.h
/// @brief Main driver class for SHT3x
#pragma once

#include <cstddef>
#include <cstdint>
#include "SHT3x/Status.h"
#include "SHT3x/Config.h"
#include "SHT3x/CommandTable.h"
#include "SHT3x/Version.h"

namespace SHT3x {

/// Local driver health/admission state, not proof of device presence.
enum class DriverState : uint8_t {
  UNINIT,    ///< bind()/begin() not called or end() called
  READY,     ///< Operational, consecutiveFailures == 0
  DEGRADED,  ///< 1 <= consecutiveFailures < offlineThreshold
  OFFLINE    ///< consecutiveFailures >= offlineThreshold
};

/// Measurement result (float)
struct Measurement {
  float temperatureC = 0.0f; ///< Temperature in Celsius
  float humidityPct = 0.0f;  ///< Relative humidity in percent
};

/// Raw measurement values
struct RawSample {
  uint16_t rawTemperature = 0; ///< Raw temperature (16-bit)
  uint16_t rawHumidity = 0;    ///< Raw humidity (16-bit)
};

/// Fixed-point converted values (no float)
struct CompensatedSample {
  int32_t tempC_x100 = 0;       ///< Temperature * 100 (e.g., 2534 = 25.34 degC)
  uint32_t humidityPct_x100 = 0; ///< Humidity * 100 (e.g., 4234 = 42.34 %RH)
};

/// Fixed-point measurement in milli-units (no float).
struct MeasurementMilli {
  int32_t temperatureMilliCelsius = 0; ///< Temperature in milli-degrees Celsius
  int32_t humidityMilliPercent = 0;     ///< Relative humidity in milli-percent
};

/// Rounding policy for integer milli-unit conversions.
enum class MilliRounding : uint8_t {
  NEAREST = 0,        ///< Round scaled values to the nearest milli-unit
  TRUNCATE_SCALED = 1 ///< Truncate the positive scaled ratio before the temperature offset
};

/// Cooperative operation kind.
enum class JobType : uint8_t {
  NONE = 0,
  MEASUREMENT,
  ENSURE_IDLE
};

/// Public cooperative operation phase for progress and fault provenance.
enum class JobPhase : uint8_t {
  IDLE = 0,
  SINGLE_SHOT_COMMAND,
  SINGLE_SHOT_CONVERSION,
  SINGLE_SHOT_READ,
  PERIODIC_FETCH_COMMAND,
  PERIODIC_READ,
  ENSURE_BREAK_COMMAND,
  ENSURE_BREAK_WAIT,
  ENSURE_RESET_COMMAND,
  ENSURE_RESET_WAIT,
  ENSURE_STATUS_COMMAND,
  ENSURE_STATUS_READ
};

/// Terminal or active cooperative operation outcome.
enum class JobOutcome : uint8_t {
  NONE = 0,
  ACTIVE,
  SUCCEEDED,
  FAILED,
  CANCELLED,
  TIMED_OUT
};

/// Observable physical effect left by a completed or cancelled job.
enum class JobEffect : uint8_t {
  NONE = 0,
  RESULT_MAY_BE_PENDING,
  DEVICE_STATE_CHANGED,
  DEVICE_STATE_INDETERMINATE
};

/// Caller identity and optional absolute deadline for an owner-safe job.
/// @note deadlineMs uses the same wrapping millisecond timebase as pollJob().
///       Keep deadlines within INT32_MAX milliseconds of the request time.
struct JobRequest {
  uint32_t requestId = 0; ///< Nonzero caller identity
  uint32_t deadlineMs = 0; ///< Absolute wrapping deadline when hasDeadline is true
  bool hasDeadline = false; ///< Enforce deadline before each poll step
};

/// Local cancellation reason. Cancellation never performs I2C.
enum class CancelReason : uint8_t {
  REQUESTED = 0,
  DEADLINE_EXPIRED
};

/// Result from one bounded cooperative-job polling step.
struct PollJobResult {
  Status status = Status::Error(Err::MEASUREMENT_NOT_READY, "No poll job active"); ///< Current job status
  uint8_t instructionsUsed = 0; ///< Number of I2C instructions executed
  bool active = false;          ///< True while a cooperative job remains pending
  bool completed = false;       ///< True when this step completed a sample
  bool terminal = false;        ///< True exactly once, on the poll/cancel call that terminates the job
  uint32_t requestId = 0;       ///< Caller identity, zero when no correlated job result is emitted
  JobType type = JobType::NONE; ///< Operation kind for this result
  JobPhase phase = JobPhase::IDLE; ///< Phase that produced this result
  JobOutcome outcome = JobOutcome::NONE; ///< Active or terminal outcome
  JobEffect effect = JobEffect::NONE; ///< Possible physical effect at this result
};

/// Parsed status register
struct StatusRegister {
  uint16_t raw = 0;            ///< Raw 16-bit status register value
  bool alertPending = false;   ///< Bit 15, alert pending; cleared by clearStatus()
  bool heaterOn = false;       ///< Bit 13, heater status; not cleared by clearStatus()
  bool rhAlert = false;        ///< Bit 11, humidity alert event; cleared by clearStatus()
  bool tAlert = false;         ///< Bit 10, temperature alert event; cleared by clearStatus()
  bool resetDetected = false;  ///< Bit 4, reset detected; cleared by clearStatus()
  bool commandError = false;   ///< Bit 1, last command rejected; not cleared by clearStatus()
  bool writeCrcError = false;  ///< Bit 0, last write payload CRC failed; not cleared by clearStatus()
};

/// Snapshot of driver configuration and state
struct SettingsSnapshot {
  bool initialized = false;                                   ///< True after bind()/begin() succeeds
  DriverState state = DriverState::UNINIT;                   ///< Current driver state
  uint8_t i2cAddress = 0x44;                                 ///< Active 7-bit I2C address
  uint32_t i2cTimeoutMs = 50;                                ///< Active I2C timeout
  uint8_t offlineThreshold = 5;                              ///< Failure threshold for OFFLINE
  bool hasNowMsHook = false;                                 ///< True when Config::nowMs is provided
  Mode mode = Mode::SINGLE_SHOT;                              ///< Active acquisition mode
  Repeatability repeatability = Repeatability::HIGH_REPEATABILITY; ///< Cached repeatability setting
  PeriodicRate periodicRate = PeriodicRate::MPS_1;            ///< Cached periodic rate
  ClockStretching clockStretching = ClockStretching::STRETCH_DISABLED; ///< Cached clock-stretching policy
  bool periodicActive = false;                                ///< True if periodic or ART mode is currently running
  bool measurementPending = false;                            ///< A measurement request has been issued but not read yet
  bool measurementReady = false;                              ///< Cached sample is ready to read
  bool hasSample = false;                                     ///< True after at least one sample has been captured
  Status lastMeasurementStatus = Status::Error(Err::MEASUREMENT_NOT_READY,
                                               "Measurement not ready"); ///< Last measurement-path status
  uint32_t measurementReadyMs = 0;                            ///< Deadline/timestamp associated with the pending sample
  uint32_t sampleTimestampMs = 0;                             ///< Timestamp of the last successful sample
  uint32_t missedSamples = 0;                                 ///< Best-effort periodic sensor outputs not fetched
  StatusRegister status = {};                                 ///< Parsed status-register snapshot when available
  bool statusValid = false;                                   ///< True if status was read successfully for this snapshot
  Status statusReadStatus = Status::Error(Err::UNSUPPORTED, "Status not read"); ///< Result of the status-read attempt

  // v1.7 additions stay append-only for aggregate initialization compatibility.
  HealthPolicy healthPolicy = HealthPolicy::LATCH_OFFLINE;   ///< Health admission policy
  bool hardwareStateValid = false;                            ///< True when typed reconciliation verified acquisition state
};

/// Result for status reads that may temporarily stop periodic/ART acquisition.
/// An unbound driver or active job leaves both modes at their defaults and
/// reports the rejection in statusReadStatus before attempting any step.
struct StatusReadSnapshot {
  StatusRegister status = {};                                 ///< Parsed status register when statusValid is true
  bool statusValid = false;                                   ///< True if the status read succeeded
  Status stopStatus = Status::Ok();                           ///< Break and settle result, OK if skipped
  Status statusReadStatus = Status::Error(Err::UNSUPPORTED, "Status not read"); ///< Read result or admission error, UNSUPPORTED after a failed stop
  Status restoreStatus = Status::Ok();                        ///< Restart result, OK if skipped. Check restored for the outcome.
  Mode initialMode = Mode::SINGLE_SHOT;                       ///< Mode observed before the operation
  Mode finalMode = Mode::SINGLE_SHOT;                         ///< Mode after all attempted steps
  bool modeInterrupted = false;                               ///< Break transfer attempted. On failure the physical effect may be uncertain.
  bool restored = true;                                       ///< True when no restore was needed or restore succeeded
};

/// Cached sensor settings for restore-after-reset (RAM only).
/// @note This is a write-through restore plan, not a live hardware snapshot.
///       Alert entries become valid only after successful driver writes; reads
///       from hardware do not populate this cache.
struct CachedSettings {
  Mode mode = Mode::SINGLE_SHOT;                              ///< Mode to restore after reset
  Repeatability repeatability = Repeatability::HIGH_REPEATABILITY; ///< Repeatability to restore
  PeriodicRate periodicRate = PeriodicRate::MPS_1;            ///< Periodic rate to restore
  ClockStretching clockStretching = ClockStretching::STRETCH_DISABLED; ///< Clock-stretching policy to restore
  bool heaterEnabled = false;                                 ///< Cached heater state
  bool alertValid[4] = {false, false, false, false};          ///< Per-limit validity flags for cached alert words
  uint16_t alertRaw[4] = {0, 0, 0, 0};                        ///< Cached raw alert-limit words by AlertLimitKind index
};

/// Alert limit selector
enum class AlertLimitKind : uint8_t {
  HIGH_SET = 0,   ///< High alert set threshold
  HIGH_CLEAR = 1, ///< High alert clear threshold
  LOW_CLEAR = 2,  ///< Low alert clear threshold
  LOW_SET = 3     ///< Low alert set threshold
};

/// Decoded alert limit
struct AlertLimit {
  uint16_t raw = 0;         ///< Packed 16-bit limit word
  float temperatureC = 0.0f; ///< Approximate temperature threshold
  float humidityPct = 0.0f;  ///< Approximate humidity threshold
};

/// SHT3x driver class.
///
/// APIs are not ISR-safe and the instance is not internally thread-safe.
/// Serialize access externally. Owner-safe bind/request/poll/cancel operations
/// do not spin and perform at most one transport callback per poll. Synchronous
/// convenience, advanced, and maintenance APIs remain bounded but may perform
/// multiple callbacks and cooperative waits. While any cooperative job is
/// active, synchronous/advanced I/O and configuration mutation APIs return BUSY;
/// finish or cancel the job before calling them.
class SHT3x {
public:
  SHT3x() = default;
  SHT3x(const SHT3x&) = delete;
  SHT3x& operator=(const SHT3x&) = delete;
  SHT3x(SHT3x&&) = delete;
  SHT3x& operator=(SHT3x&&) = delete;

  // =========================================================================
  // Lifecycle
  // =========================================================================

  /// Initialize the driver with configuration.
  /// @note Performs multiple bounded transactions: best-effort Break, soft
  ///       reset, status probe, and optional periodic/ART start from config.
  ///       This synchronous compatibility API can perform up to five transport
  ///       callbacks and bounded cooperative waits. External bus-owner tasks
  ///       should use bind() followed by requestEnsureIdle()/pollJob().
  /// @param config Configuration including transport callbacks
  /// @note Break and soft-reset reconciliation are attempted independently. A
  ///       clean CRC-valid status read proves communication, while
  ///       success requires at least one reconciliation command and its required
  ///       settle wait to succeed. Otherwise begin() returns the precise failure
  ///       and leaves the instance uninitialized.
  /// @return Status::Ok() on success, error otherwise
  Status begin(const Config& config);

  /// Validate and store configuration without touching I2C or waiting.
  /// @note This is the owner-safe lifecycle entry point. The device may be
  ///       absent. Use requestEnsureIdle() when destructive device-state
  ///       reconciliation is required. Because no hardware is touched, the
  ///       normalized active mode is SINGLE_SHOT even when config requested a
  ///       periodic mode; start that mode explicitly after reconciliation.
  ///       Returns BUSY rather than discarding an active job; cancel it first.
  ///       Invalid configuration leaves an existing idle binding unchanged.
  /// @param config Configuration including transport and timing callbacks.
  /// @return OK when the local binding is ready, BUSY for an active job, or a
  ///         configuration error. No return path performs I2C.
  Status bind(const Config& config);

  /// Process one pending cooperative-job step with a one-callback budget.
  /// @note This compatibility helper discards the detailed PollJobResult. Use
  ///       pollJob() when identity, provenance, cancellation, or terminal status
  ///       must be published by an external owner.
  /// @param nowMs Current timestamp from the same wrapping millisecond timebase
  ///              used by Config::nowMs
  void tick(uint32_t nowMs);

  /// Advance a pending cooperative job with a bounded I2C instruction budget.
  /// One command write or read-only measurement frame counts as one instruction.
  /// The current implementation deliberately uses at most one instruction per
  /// call even when maxInstructions is larger; zero performs no I2C. Waiting
  /// phases also perform no I2C.
  /// @note Cancellation is observed only between pollJob() calls. An injected
  ///       transport callback is externally bounded but atomic from the
  ///       driver's perspective and cannot be interrupted by cancelJob().
  ///       A deadline is an admission boundary: a callback admitted before it
  ///       expires may complete after it, and its validated result is retained.
  ///       A later poll starts no additional I2C and returns the timeout.
  /// @param nowMs Current timestamp from the Config::nowMs millisecond timebase.
  /// @param maxInstructions Maximum transport callbacks authorized for this poll.
  /// @param[out] result Active progress or exactly-once terminal provenance.
  /// @return IN_PROGRESS while active, the terminal job status on completion,
  ///         or a precondition/parameter error.
  Status pollJob(uint32_t nowMs, uint8_t maxInstructions, PollJobResult& result);

  /// Schedule bounded destructive reconciliation into single-shot idle state.
  /// @note The job performs at most four transport callbacks across polls:
  ///       Break, soft reset, status command, and status read. Wait phases use
  ///       zero I2C. request.requestId must be nonzero.
  /// @param request Nonzero owner identity and optional absolute deadline.
  /// @return IN_PROGRESS when scheduled, BUSY if a job is active, or a
  ///         parameter/precondition error. Scheduling performs no I2C.
  Status requestEnsureIdle(const JobRequest& request);

  /// Cancel the active cooperative job locally with zero I2C.
  /// @note The terminal result is returned exactly once by this call.
  ///       Measurement-job cancellation preserves previous cached sample data.
  ///       A possible unread single-shot result does not invalidate an otherwise
  ///       verified acquisition baseline.
  ///       An ensure-idle job that already completed reset may have cleared it.
  ///       Inspect effect for possible unread measurement data or
  ///       partial/indeterminate device state.
  ///       Invalid CancelReason values return INVALID_PARAM and leave the job active.
  /// @param reason Owner-supplied cancellation reason.
  /// @param[out] result Exactly-once terminal cancellation provenance.
  /// @return CANCELLED for a requested cancellation, TIMEOUT for deadline
  ///         expiry, MEASUREMENT_NOT_READY when none is active,
  ///         NOT_INITIALIZED before binding, or INVALID_PARAM for an unknown
  ///         reason. No path performs I2C.
  Status cancelJob(CancelReason reason, PollJobResult& result);

  /// Cancel an active measurement locally with zero I2C.
  /// @return CANCELLED when the measurement was cancelled,
  ///         MEASUREMENT_NOT_READY when no measurement job is active, or
  ///         NOT_INITIALIZED before binding.
  Status cancelMeasurement();

  /// End the local driver session.
  /// @note This clears runtime/session state and returns the instance to
  ///       UNINIT. It does not send Break, reset the sensor, or guarantee that
  ///       physical periodic/ART acquisition has stopped. Call stopPeriodic()
  ///       before end() when hardware acquisition state matters. Call
  ///       cancelJob() first if the owner must consume an active job's terminal
  ///       identity; end() is an explicit session teardown and emits no result.
  void end();

  /// Check if bind()/begin() completed successfully and end() has not been called.
  /// @return true while the driver has a valid local binding.
  bool isInitialized() const { return _initialized; }

  /// Get the active normalized configuration reference.
  /// @note The returned reference is owned by the driver and remains valid
  ///       until the next bind(), begin(), or end().
  /// @return Reference to the driver's normalized configuration.
  const Config& getConfig() const { return _config; }

  // =========================================================================
  // Diagnostics
  // =========================================================================

  /// Raw diagnostic presence check with no health tracking.
  /// @note Uses the status-register command path through raw transport wrappers.
  ///       This can issue I2C outside normal health accounting and is not an
  ///       online-state verdict. It returns BUSY during periodic/ART acquisition
  ///       because Read Status is not a Fetch Data command.
  /// @return Status::Ok() if device responds, BUSY during active periodic/ART,
  ///         or the precise diagnostic error otherwise.
  Status probe();

  /// Run the manual communication recovery ladder after bind()/begin().
  /// @note The full ladder uses at most 13 I2C callbacks and one call each
  ///       to busReset and hardReset. Recovery can discard measurement and
  ///       acquisition state. Success leaves the driver idle in SINGLE_SHOT.
  ///       When hardware state is unverified, a successful status probe proves
  ///       communication only; success then requires a Break/reset sequence or
  ///       a successful hard/general-call reset followed by validated status.
  ///       Interface reset alone does not prove acquisition stopped.
  ///       General-call reset is used only when explicitly enabled because it
  ///       affects all supporting devices on the bus. After a successful
  ///       broadcast, recovery checks the configured target's status once,
  ///       including its CRC and command/checksum diagnostics.
  ///       This is a synchronous maintenance convenience API. External owners
  ///       should normally schedule requestEnsureIdle() instead.
  /// @return OK after establishing verified idle state, error otherwise.
  Status recover();

  /// Recover communication and reset the driver's desired settings to defaults.
  /// @note This calls the recovery ladder, sets a safe single-shot baseline,
  ///       issues a soft reset even if the ladder's initial probe was sufficient,
  ///       then resets the local restore cache to sensor defaults. This ensures
  ///       heater and alert-limit hardware state is reset, not only the cache.
  /// @note If an admitted attempt fails after recovery begins, recovery may
  ///       already have changed acquisition state or the final reset may have
  ///       reached the sensor. The restore cache is left unchanged and
  ///       hardwareStateValid() is false, so callers must treat the physical
  ///       state as partial/indeterminate.
  /// @return OK after a recovered default single-shot state, or the first
  ///         recovery/reset failure.
  Status resetToDefaults();

  /// Recover communication and reapply cached settings.
  /// @note This calls the recovery ladder, sets a safe single-shot baseline,
  ///       then reapplies cached settings. The recovery ladder may stop after a
  ///       successful probe without issuing a sensor reset. A failure can leave
  ///       hardware partially restored while the returned Status identifies the step.
  /// @return OK after cached settings are restored, or the failing recovery or
  ///         restore-step status.
  Status resetAndRestore();

  // =========================================================================
  // Driver State
  // =========================================================================

  /// Get current driver state.
  /// @return Current local health/admission state.
  DriverState state() const { return _driverState; }

  /// Alias for state() used by shared diagnostics.
  /// @return Current local health/admission state.
  DriverState driverState() const { return state(); }

  /// Check the legacy local health/admission state.
  /// @note A true result is not proof of presence or verified hardware state;
  ///       passive bind() returns READY without I2C. OBSERVE_ONLY may still
  ///       authorize work while this returns false. Inspect operation results
  ///       and hardwareStateValid() for those separate facts.
  /// @return true for READY or DEGRADED local state.
  bool isOnline() const {
    return _driverState == DriverState::READY ||
           _driverState == DriverState::DEGRADED;
  }

  /// Check if periodic acquisition is currently active.
  /// @return true when the local mode is periodic or ART acquisition.
  bool isPeriodicActive() const { return _periodicActive; }

  /// True only after typed reconciliation established a known acquisition baseline.
  /// Raw/advanced command access, failed tracked transfers, accepted broadcast
  /// resets and incomplete ensure-idle mutations invalidate it. Cancelling a
  /// measurement whose result may still become pending preserves acquisition
  /// mode. To restore verification, successfully complete the job scheduled by
  /// requestEnsureIdle() or successfully call begin(), softReset(), recover(),
  /// resetToDefaults() or resetAndRestore().
  /// @return true when the driver has verified its acquisition-state baseline.
  bool hardwareStateValid() const { return _hardwareStateValid; }

  // =========================================================================
  // Health Tracking
  // =========================================================================

  /// Timestamp of last successful complete tracked logical operation after bind()/begin().
  /// @return Millisecond timestamp, or 0 when no tracked success exists.
  uint32_t lastOkMs() const { return _lastOkMs; }

  /// Timestamp of last failed tracked logical operation after bind()/begin().
  /// @return Millisecond timestamp, or 0 when no tracked failure exists.
  uint32_t lastErrorMs() const { return _lastErrorMs; }

  /// Timestamp of last tracked I2C attempt after bind()/begin().
  /// @note Includes broadcasts and proven or inferred periodic no-data
  ///       observations. Excludes raw probe() and callback preflight rejections.
  /// @return Millisecond timestamp, or 0 before the first tracked transfer.
  uint32_t lastBusActivityMs() const { return _lastBusActivityMs; }

  /// Most recent failed tracked logical-operation status.
  /// @note Includes transport, CRC, and sensor status-bit failures. Local
  ///       validation, admission, cancellation, and caller-deadline errors do
  ///       not replace this value.
  /// @return Most recent tracked logical failure, or OK before any such error.
  Status lastError() const { return _lastError; }

  /// Consecutive tracked logical-operation failures since last complete success.
  /// @return Saturating consecutive-failure count.
  uint8_t consecutiveFailures() const { return _consecutiveFailures; }

  /// Total tracked logical-operation failure count for the current driver session.
  /// @return Saturating logical-failure count.
  uint32_t totalFailures() const { return _totalFailures; }

  /// Total complete tracked logical-operation success count for the current driver session.
  /// @note A general-call ACK cannot identify the target and is excluded.
  /// @return Saturating logical-success count.
  uint32_t totalSuccess() const { return _totalSuccess; }

  /// Total successful tracked callbacks, including intermediate writes and broadcasts.
  /// @return Saturating successful-callback count.
  uint32_t transportSuccess() const { return _transportSuccess; }

  /// Total failed tracked transfers, including failed broadcasts.
  /// @note Excludes probe(), preflight rejections and periodic no-data events.
  ///       See totalNotReady() and totalInferredNotReady() for the latter.
  /// @return Saturating failed-callback count.
  uint32_t transportFailures() const { return _transportFailures; }

  /// Total CRC/checksum failures and sensor-reported command rejections.
  /// @note These are logical health failures but never transport failures.
  /// @return Saturating protocol-failure count.
  uint32_t protocolFailures() const { return _protocolFailures; }

  /// Total expected periodic read-header NACK/not-ready responses.
  /// @return Saturating expected-not-ready count.
  uint32_t totalNotReady() const { return _totalNotReady; }

  /// Total bounded no-data retries inferred from an ambiguous read failure.
  /// @note Used only when READ_HEADER_NACK is absent and a generic I2C_ERROR is
  ///       observed during the driver's periodic readiness window.
  /// @return Saturating inferred-not-ready count.
  uint32_t totalInferredNotReady() const { return _totalInferredNotReady; }

  /// Count of consecutive "not-ready" responses during periodic fetch.
  /// @return Saturating current periodic not-ready streak.
  uint32_t notReadyCount() const { return _notReadyCount; }

  // =========================================================================
  // Measurement API
  // =========================================================================

  /// Request or schedule a measurement.
  /// @note Performs zero I2C. pollJob() sends the command and later read as
  ///       distinct owner-budgeted steps.
  /// @return IN_PROGRESS if measurement started/scheduled, BUSY if already pending, or an error.
  Status requestMeasurement();

  /// Schedule a measurement correlated with caller identity and optional deadline.
  /// @param request Nonzero owner identity and optional absolute deadline.
  /// @return IN_PROGRESS when scheduled, BUSY if another job is active, or a
  ///         parameter/precondition error. Scheduling performs no I2C.
  Status requestMeasurement(const JobRequest& request);

  /// Check if measurement is ready to read.
  /// @return true when a new measurement event awaits getMeasurement().
  bool measurementReady() const { return _measurementReady; }

  /// Check if a measurement request is pending completion.
  /// @return true while a measurement job is active without a ready sample.
  bool measurementPending() const { return _measurementRequested && !_measurementReady; }

  /// True after at least one sample has been cached.
  /// @return true when raw and compensated sample caches are valid.
  bool hasSample() const { return _hasSample; }

  /// Most recent measurement-path result from request, tick, pollJob, or readout.
  /// @note Cached failures preserve the reported measurement code and detail
  ///       with driver-owned text.
  /// @return Cached measurement-path status.
  Status lastMeasurementStatus() const { return _lastMeasurementStatus; }

  /// Current measurement status derived from cached state.
  /// @return OK for a ready measurement, otherwise the cached measurement status.
  Status measurementStatus() const;

  /// Timestamp of last completed sample.
  /// @return Millisecond sample timestamp, or 0 if none has completed.
  uint32_t sampleTimestampMs() const { return _sampleTimestampMs; }

  /// Age of the last captured sample in milliseconds.
  /// @param nowMs Current monotonic timestamp in milliseconds
  /// @return `nowMs - sampleTimestampMs()` when a sample exists, otherwise 0
  uint32_t sampleAgeMs(uint32_t nowMs) const {
    return _hasSample ? (nowMs - _sampleTimestampMs) : 0;
  }

  /// Best-effort estimate of sensor outputs not fetched in periodic/ART mode.
  /// @note This includes samples skipped because the owner polls more slowly
  ///       than the configured acquisition cadence.
  /// @return Saturating estimate based on successful-fetch timing.
  uint32_t missedSamplesEstimate() const { return _missedSamples; }

  /// Get measurement result (float)
  /// Returns MEASUREMENT_NOT_READY if not available
  /// Clears ready flag after successful read
  /// @param[out] out Converted temperature and relative-humidity sample.
  /// @return OK when a ready event was consumed, otherwise the current
  ///         measurement or precondition status.
  Status getMeasurement(Measurement& out);

  /// Get last captured raw measurement values.
  /// @param[out] out Last cached raw temperature/humidity words
  /// @return Status::Ok() on success, NOT_INITIALIZED before binding, otherwise
  ///         the current measurementStatus() while no sample has been captured
  Status getRawSample(RawSample& out) const;

  /// Get last captured fixed-point converted values.
  /// @param[out] out Last cached fixed-point sample
  /// @return Status::Ok() on success, NOT_INITIALIZED before binding, otherwise
  ///         the current measurementStatus() while no sample has been captured
  Status getCompensatedSample(CompensatedSample& out) const;

  /// Get the last captured measurement in signed milli-units.
  /// @param[out] out Last cached temperature in milli-degrees Celsius and
  ///                 humidity in milli-percent relative humidity
  /// @return Status::Ok() on success, NOT_INITIALIZED before binding, otherwise
  ///         the current measurementStatus() while no sample has been captured
  Status getMeasurementMilli(MeasurementMilli& out) const;

  /// Get the last captured measurement using an explicit milli-unit rounding policy.
  /// @param[out] out Last cached temperature and humidity in milli-units
  /// @param rounding Integer conversion rounding policy
  /// @return Status::Ok() on success, INVALID_PARAM for an unknown policy,
  ///         NOT_INITIALIZED before binding, otherwise the current
  ///         measurementStatus() while no sample has been captured
  Status getMeasurementMilli(MeasurementMilli& out, MilliRounding rounding) const;

  // =========================================================================
  // Configuration
  // =========================================================================

  /// Set operating mode (SINGLE_SHOT, PERIODIC, ART).
  /// @note Switching into or out of periodic/ART can send Break and/or start
  ///       commands; cached mode is updated only after success.
  /// @param mode Requested operating mode.
  /// @return OK when applied, or a parameter/precondition/transport error.
  Status setMode(Mode mode);

  /// Get current operating mode.
  /// @param[out] out Receives the cached operating mode.
  /// @return OK when initialized, otherwise NOT_INITIALIZED.
  Status getMode(Mode& out) const;

  /// Get a snapshot of current settings/state without I2C.
  /// @param[out] out Receives cached configuration, state, and health fields.
  /// @return OK when initialized, otherwise NOT_INITIALIZED.
  Status getSettings(SettingsSnapshot& out) const;

  /// Get cached settings for restore-after-reset.
  /// @note This is the driver's desired restore plan, not a live sensor readback.
  /// @return Desired restore-plan snapshot.
  CachedSettings getCachedSettings() const { return _cachedSettings; }

  /// Check if cached settings are available.
  /// @return true when the restore-plan snapshot is valid.
  bool hasCachedSettings() const { return _hasCachedSettings; }

  /// Get a snapshot of settings/state and attempt a non-disruptive status read.
  /// statusValid is true only if the status read succeeds; statusReadStatus
  /// records the exact status-read result when it does not.
  /// @note During any active cooperative job, or in active periodic/ART mode,
  ///       the status read is not issued; the
  ///       snapshot returns OK with statusValid=false and statusReadStatus=BUSY.
  ///       In OFFLINE state under LATCH_OFFLINE, readSettings() returns BUSY.
  ///       OBSERVE_ONLY records the state but still authorizes the attempt.
  /// @param[out] out Receives cached settings and the status-read result.
  /// @return OK for a valid snapshot, or a precondition/admission error.
  Status readSettings(SettingsSnapshot& out);

  // =========================================================================
  // Low-Level Command Access
  // =========================================================================

  /// Issue one raw 16-bit command using the tracked transport path.
  /// @param command 16-bit SHT3x command constant from CommandTable.h
  /// @note Expert escape hatch. This bypasses high-level mode safety for
  ///       periodic/ART, so the caller owns datasheet command legality,
  ///       hardware desynchronization risk, local cache coherence, and any
  ///       status side effects. Stop periodic/ART before raw commands unless
  ///       the datasheet explicitly permits the command in the active mode.
  ///       Any attempted raw command invalidates hardwareStateValid().
  /// @return Status::Ok() on success, error otherwise
  Status writeCommand(uint16_t command);

  /// Issue one raw 16-bit command followed by a packed 16-bit data word.
  /// The CRC byte is computed internally.
  /// @param command 16-bit SHT3x command constant from CommandTable.h
  /// @param data Packed 16-bit payload word
  /// @note Expert escape hatch. This bypasses high-level mode safety for
  ///       periodic/ART, so the caller owns datasheet command legality,
  ///       hardware desynchronization risk, local cache coherence,
  ///       write-payload meaning, and status side effects. Stop periodic/ART before raw commands unless the
  ///       datasheet explicitly permits the command in the active mode.
  ///       Any attempted raw command invalidates hardwareStateValid().
  /// @return Status::Ok() on success, error otherwise
  Status writeCommandWithData(uint16_t command, uint16_t data);

  /// Issue a 16-bit command and read a raw response frame.
  /// The command spacing gate and health tracking still apply.
  /// @note Any attempted raw command invalidates hardwareStateValid(), even
  ///       when the returned frame is valid.
  /// @param command 16-bit SHT3x command constant from CommandTable.h
  /// @param out Read buffer
  /// @param len Number of bytes to read; SHT3x responses are limited to 6 bytes
  /// @param allowNoData Map a read-header NACK to MEASUREMENT_NOT_READY when supported
  /// @note Invalid buffers and oversized reads are rejected before any I2C command is sent.
  /// @note Expert escape hatch. This bypasses high-level mode safety for
  ///       periodic/ART, so the caller owns datasheet command legality,
  ///       response length, response CRC interpretation, and desynchronization
  ///       risk. Raw reads do not update local mode/heater/alert caches. Stop
  ///       periodic/ART before raw commands unless the datasheet explicitly
  ///       permits the command in the active mode.
  /// @return Status::Ok() on success, error otherwise
  Status readCommand(uint16_t command, uint8_t* out, size_t len,
                     bool allowNoData = false);

  /// Set measurement repeatability; active periodic mode is restarted and
  /// cached settings are updated only after the restart succeeds.
  /// @note ART uses a fixed command with no repeatability field, so an ART-mode
  ///       change updates only the desired restore plan and does not touch I2C.
  /// @note If stopping an active periodic mode succeeds but the restart
  ///       command fails, the sensor and driver are left in single-shot idle
  ///       while cached settings still describe the last fully applied plan.
  /// @param rep Requested repeatability.
  /// @return OK when applied, or a parameter/precondition/transport error.
  Status setRepeatability(Repeatability rep);

  /// Get current repeatability.
  /// @param[out] out Receives the cached repeatability.
  /// @return OK when initialized, otherwise NOT_INITIALIZED.
  Status getRepeatability(Repeatability& out) const;

  /// Set clock stretching mode for single-shot measurement commands.
  /// @note Periodic/ART modes cannot select stretching and use Fetch Data.
  ///       readSerialNumber() takes its own explicit stretch argument and
  ///       ignores this setting. The driver always waits the estimated
  ///       conversion time before reading, so this selects the command family
  ///       only and does not change driver timing.
  /// @param stretch Requested clock-stretching policy.
  /// @return OK when applied, or a parameter/precondition error.
  Status setClockStretching(ClockStretching stretch);

  /// Get current clock stretching mode.
  /// @param[out] out Receives the cached clock-stretching policy.
  /// @return OK when initialized, otherwise NOT_INITIALIZED.
  Status getClockStretching(ClockStretching& out) const;

  /// Set periodic rate; active periodic mode is restarted and cached settings
  /// are updated only after the restart succeeds.
  /// @note ART runs at its fixed vendor-defined cadence, so an ART-mode change
  ///       updates only the desired restore plan and does not touch I2C.
  /// @note If stopping an active periodic mode succeeds but the restart
  ///       command fails, the sensor and driver are left in single-shot idle
  ///       while cached settings still describe the last fully applied plan.
  /// @param rate Requested periodic measurement rate.
  /// @return OK when applied, or a parameter/precondition/transport error.
  Status setPeriodicRate(PeriodicRate rate);

  /// Get current periodic rate.
  /// @param[out] out Receives the cached periodic rate.
  /// @return OK when initialized, otherwise NOT_INITIALIZED.
  Status getPeriodicRate(PeriodicRate& out) const;

  /// Start periodic measurements.
  /// @note Sends one start command when idle. If already in periodic/ART, it
  ///       first sends Break and only updates cached settings after success.
  /// @param rate Requested periodic measurement rate.
  /// @param rep Requested repeatability.
  /// @return OK when periodic acquisition starts, or a parameter/precondition/
  ///         transport error.
  Status startPeriodic(PeriodicRate rate, Repeatability rep);

  /// Start ART (accelerated response time) mode.
  /// @note Sends one ART command when idle. If already in periodic/ART, it
  ///       first sends Break and only updates cached settings after success.
  /// @return OK when ART acquisition starts, or a precondition/transport error.
  Status startArt();

  /// Stop periodic/ART mode (Break).
  /// @note Sends one Break command when active. After Break is accepted, local
  ///       state is updated before the bounded 1 ms processing wait.
  /// @return OK when idle, or a precondition/transport error.
  Status stopPeriodic();

  // =========================================================================
  // Status / Heater / Resets
  // =========================================================================

  /// Read raw status register without clearing flags.
  /// @note Returns BUSY while any cooperative job or periodic/ART acquisition
  ///       is active. Use readStatusWithModeRestore()
  ///       when ALERT diagnosis is needed in periodic/ART modes.
  /// @param[out] raw Receives the CRC-validated raw status word.
  /// @return OK on success, BUSY while blocked by acquisition, CRC_MISMATCH for
  ///         an invalid frame, or a transport/precondition error.
  Status readStatus(uint16_t& raw);

  /// Read and parse status register without clearing flags.
  /// @note Returns BUSY while any cooperative job or periodic/ART acquisition
  ///       is active. Use readStatusWithModeRestore()
  ///       when ALERT diagnosis is needed in periodic/ART modes.
  /// @param[out] out Receives decoded status bits and the raw word.
  /// @return OK on success, BUSY while blocked by acquisition, CRC_MISMATCH for
  ///         an invalid frame, or a transport/precondition error.
  Status readStatus(StatusRegister& out);

  /// Read status, breaking and restoring periodic/ART mode when needed.
  /// @note In periodic/ART mode this attempts Break, a status command and
  ///       read, then a restart (at most four transport callbacks). An accepted
  ///       Break interrupts cadence. A refusal before the Break transfer
  ///       leaves modeInterrupted false and restored true. An attempted Break can
  ///       have an uncertain effect on failure. BUSY alone cannot identify
  ///       the failed step. Inspect stopStatus, statusReadStatus and restoreStatus.
  ///       Check statusValid before using the register and restored before
  ///       assuming acquisition resumed. The driver preserves read errors with
  ///       stable text across restart. If both steps fail, the restart error
  ///       takes precedence.
  /// @param[out] out Receives stop/read/restore provenance and decoded status.
  /// @return OK when status was read and the original mode is established, or
  ///         the failing stop/read/restore status.
  Status readStatusWithModeRestore(StatusReadSnapshot& out);

  /// Clear status flags. This is destructive for status bits 15, 11, 10, and 4.
  /// @note Returns BUSY while periodic/ART acquisition is active.
  /// @return OK when flags are cleared, or a precondition/transport error.
  Status clearStatus();

  /// Enable/disable heater.
  /// @note Use the heater for plausibility checks (SHT3x-DIS §4.10).
  ///       Self-heating affects temperature and humidity readings. Stop
  ///       periodic/ART before changing it. The driver reads status and
  ///       verifies the CRC after the command. Cached heater
  ///       state is updated only when no command/checksum rejection is reported
  ///       and the returned heater bit matches the requested state.
  /// @note If the heater command succeeds but status verification fails, the
  ///       physical heater may already have changed while the restore cache
  ///       remains unchanged; the returned error exposes that partial result.
  /// @param enable true to enable the heater, false to disable it.
  /// @return OK when applied, or a precondition/transport error.
  Status setHeater(bool enable);

  /// Read heater state from status register.
  /// @note Follows readStatus() restrictions in active periodic/ART mode.
  /// @param[out] enabled Receives the decoded heater state.
  /// @return Status returned by the underlying status-register read.
  Status readHeaterStatus(bool& enabled);

  /// Soft reset the device.
  /// @note Sends one reset command and waits the bounded reset delay. Returns
  ///       BUSY while periodic/ART is active. A pending single-shot conversion
  ///       is not preserved; on reset success pending measurement/sample state
  ///       is cleared, mode is set to SINGLE_SHOT, and the restore cache is not
  ///       automatically rewritten.
  /// @return OK after the reset delay, or a precondition/transport error.
  Status softReset();

  /// Interface reset sequence (SCL pulse recovery).
  /// @note Uses the application-provided bus reset callback. The callback must
  ///       be bounded, must not recursively call into the same SHT3x instance,
  ///       and must own any GPIO/SCL sequencing externally. Direct calls clear
  ///       pending/sample state on success. Every callback attempt invalidates
  ///       hardwareStateValid() and starts the tIDLE guard because a failed
  ///       callback may still have produced SCL edges. Callback failure is not
  ///       a tracked transport failure and success does not prove a sensor reset
  ///       occurred.
  /// @return Callback status, UNSUPPORTED when no callback is configured, or a
  ///         driver precondition error.
  Status interfaceReset();

  /// General call reset (bus-wide).
  /// @note May reset every supporting device on the bus and is therefore an
  ///       application/bus-manager decision guarded by Config::allowGeneralCallReset.
  ///       Disabled by default. Allows one timed write even while OFFLINE,
  ///       with command spacing and a bounded 3 ms reset wait. No target read.
  ///       An ACK counts as transport success only. It invalidates
  ///       hardwareStateValid() and leaves target health and any latch intact.
  ///       A failed transfer can still reset devices. A transfer or settle
  ///       failure leaves hardware state unverified.
  /// @return OK when the broadcast succeeded and settled. This clears local
  ///         measurement state, selects SINGLE_SHOT and retains cached settings.
  ///         Complete requestEnsureIdle() or recover() to verify the target.
  ///         Returns INVALID_CONFIG when disabled, or the precondition,
  ///         transfer or timing error on failure.
  Status generalCallReset();

  // =========================================================================
  // Serial Number
  // =========================================================================

  /// Read electronic identification code (serial number).
  /// @param[out] serial 32-bit serial/EIC value assembled from two CRC-checked words
  /// @param stretch Command family to use for this read
  /// @return Status::Ok() on success, BUSY when measurement or periodic/ART
  ///         activity blocks the read, CRC_MISMATCH on invalid CRC, or an I2C error.
  /// @note This proves a CRC-valid SHT3x serial/EIC transaction, not the exact
  ///       product grade or humidity accuracy.
  Status readSerialNumber(uint32_t& serial,
                          ClockStretching stretch = ClockStretching::STRETCH_DISABLED);

  // =========================================================================
  // Alert Limits
  // =========================================================================

  /// Read raw alert limit word.
  /// @note Alert mode is active during periodic acquisition, but alert-limit
  ///       commands are not documented as valid while periodic/ART is running.
  ///       This API returns BUSY in active periodic/ART mode.
  /// @param kind Alert-limit register to read.
  /// @param[out] value Receives the CRC-validated packed RH7/T9 word.
  /// @return Status::Ok() on success, CRC_MISMATCH on invalid response CRC, BUSY
  ///         when acquisition blocks access, or an I2C/precondition error.
  Status readAlertLimitRaw(AlertLimitKind kind, uint16_t& value);

  /// Read and decode alert limit.
  /// @note Returns BUSY in active periodic/ART mode.
  /// @param kind Alert-limit register to read.
  /// @param[out] out Receives raw and decoded alert-limit values.
  /// @return Status::Ok() on success or the status from readAlertLimitRaw().
  Status readAlertLimit(AlertLimitKind kind, AlertLimit& out);

  /// Write raw alert limit word (CRC is computed internally).
  /// @note Returns BUSY in active periodic/ART mode.
  /// @param kind Alert-limit register to write.
  /// @param value Packed RH7/T9 alert-limit word.
  /// @return Status::Ok() on success, COMMAND_FAILED or WRITE_CRC_ERROR when
  ///         status verification reports a sensor-side rejection, BUSY when
  ///         acquisition blocks access, or an I2C/precondition error.
  Status writeAlertLimitRaw(AlertLimitKind kind, uint16_t value);

  /// Encode and write alert limit from physical values.
  /// @note Returns BUSY in active periodic/ART mode.
  /// @param kind Alert-limit register to write.
  /// @param temperatureC Temperature threshold in degrees Celsius.
  /// @param humidityPct Relative-humidity threshold in percent.
  /// @return Status::Ok() on success, INVALID_PARAM for non-finite inputs, or
  ///         the status from writeAlertLimitRaw().
  Status writeAlertLimit(AlertLimitKind kind, float temperatureC, float humidityPct);

  /// Disable alerts by setting LowSet > HighSet.
  /// @note Multi-step operation: HIGH_SET is written before LOW_SET. If LOW_SET
  ///       fails, HIGH_SET may already be applied and cached.
  /// @return Status::Ok() only after both writes succeed; otherwise the first
  ///         failing write status is returned and partial hardware/cache state is possible.
  Status disableAlerts();

  // =========================================================================
  // Helpers
  // =========================================================================

  /// Encode alert limit word from physical values.
  /// @param temperatureC Temperature threshold in Celsius
  /// @param humidityPct Relative humidity threshold in percent
  /// @return Packed RH7/T9 alert-limit word
  /// @note Inputs are clamped to the SHT3x representable range. Non-finite
  ///       values are treated as invalid by writeAlertLimit().
  /// @note The Sensirion alert application-note reset-default labels
  ///       (80/60, 79/58, 22/-9, 20/-10 in RH%/degC order) encode to the
  ///       documented default raw words through this API as
  ///       encodeAlertLimit(60, 80) -> 0xCD33,
  ///       encodeAlertLimit(58, 79) -> 0xC92D,
  ///       encodeAlertLimit(-9, 22) -> 0x3869, and
  ///       encodeAlertLimit(-10, 20) -> 0x3466. Other values use reduced
  ///       RH7/T9 quantization.
  static uint16_t encodeAlertLimit(float temperatureC, float humidityPct);

  /// Decode alert limit word into physical values.
  /// @param limit Packed RH7/T9 alert-limit word
  /// @param[out] temperatureC Decoded approximate temperature in Celsius
  /// @param[out] humidityPct Decoded approximate relative humidity in percent
  /// @note Alert-limit packing is quantized, so decode is approximate.
  static void decodeAlertLimit(uint16_t limit, float& temperatureC, float& humidityPct);

  /// Convert raw temperature to Celsius (float)
  /// @param raw Raw 16-bit temperature word
  /// @return Temperature in Celsius
  static float convertTemperatureC(uint16_t raw);

  /// Convert raw humidity to percent (float)
  /// @param raw Raw 16-bit humidity word
  /// @return Relative humidity in percent
  static float convertHumidityPct(uint16_t raw);

  /// Convert raw temperature to Celsius * 100
  /// @param raw Raw 16-bit temperature word
  /// @return Temperature in centi-degrees Celsius
  static int32_t convertTemperatureC_x100(uint16_t raw);

  /// Convert raw humidity to percent * 100
  /// @param raw Raw 16-bit humidity word
  /// @return Relative humidity in centi-percent
  static uint32_t convertHumidityPct_x100(uint16_t raw);

  /// Convert raw temperature to signed milli-degrees Celsius.
  /// @param raw Raw 16-bit temperature word.
  /// @return Temperature rounded to nearest milli-degree Celsius.
  /// @note Uses a 64-bit intermediate and rounds to the nearest milli-degree.
  static int32_t convertTemperatureMilliCelsius(uint16_t raw);

  /// Convert raw temperature with an explicit integer rounding policy.
  /// @param raw Raw 16-bit temperature word.
  /// @param rounding Integer conversion rounding policy.
  /// @return Temperature in milli-degrees Celsius.
  static int32_t convertTemperatureMilliCelsius(uint16_t raw,
                                                MilliRounding rounding);

  /// Convert raw humidity to signed milli-percent relative humidity.
  /// @param raw Raw 16-bit humidity word.
  /// @return Relative humidity rounded to nearest milli-percent.
  /// @note Uses a 64-bit intermediate and rounds to the nearest milli-percent.
  static int32_t convertHumidityMilliPercent(uint16_t raw);

  /// Convert raw humidity with an explicit integer rounding policy.
  /// @param raw Raw 16-bit humidity word.
  /// @param rounding Integer conversion rounding policy.
  /// @return Relative humidity in milli-percent.
  static int32_t convertHumidityMilliPercent(uint16_t raw,
                                             MilliRounding rounding);

  // =========================================================================
  // Timing
  // =========================================================================

  /// Estimate max measurement time based on current repeatability,
  /// Config::lowVdd, and Config::singleShotMeasurementMarginMs.
  /// @return Measurement time in milliseconds
  uint32_t estimateMeasurementTimeMs() const;

private:
  // =========================================================================
  // Transport Wrappers
  // =========================================================================

  /// Raw I2C write-read (no health tracking)
  Status _i2cWriteReadRaw(const uint8_t* txBuf, size_t txLen,
                          uint8_t* rxBuf, size_t rxLen);

  /// Raw I2C write (no health tracking)
  Status _i2cWriteRaw(const uint8_t* buf, size_t len);

  /// Raw I2C write to alternate address (no health tracking)
  Status _i2cWriteRawAddr(uint8_t addr, const uint8_t* buf, size_t len);

  /// Tracked I2C write to an explicit address (updates health)
  Status _i2cWriteRawAddrTracked(uint8_t addr, const uint8_t* buf, size_t len,
                                 bool logicalComplete);

  Status _admitTrackedI2c() const;

  /// Tracked I2C write-read (updates health)
  Status _i2cWriteReadTracked(const uint8_t* txBuf, size_t txLen,
                              uint8_t* rxBuf, size_t rxLen,
                              bool logicalComplete = true);

  /// Tracked I2C write-read with optional no-data handling (updates health)
  Status _i2cWriteReadTrackedAllowNoData(const uint8_t* txBuf, size_t txLen,
                                         uint8_t* rxBuf, size_t rxLen,
                                         bool allowNoData,
                                         bool logicalComplete = true);

  /// Tracked I2C write (updates health)
  Status _i2cWriteTracked(const uint8_t* buf, size_t len,
                          bool logicalComplete = true);

  /// Return BUSY when normal operations try I2C while OFFLINE.
  Status _offlineStatus() const;

  // =========================================================================
  // Command Access
  // =========================================================================

  Status _writeCommand(uint16_t command, bool tracked, bool logicalComplete = true);
  Status _writeCommandNoDelay(uint16_t command, bool tracked, bool logicalComplete = true);
  Status _writeCommandWithData(uint16_t command, uint16_t data, bool tracked,
                               bool logicalComplete = true);
  Status _readAfterCommand(uint8_t* buf, size_t len, bool tracked,
                           bool allowNoData = false, bool logicalComplete = true);
  Status _readOnly(uint8_t* buf, size_t len, bool tracked,
                   bool allowNoData = false, bool logicalComplete = true);

  // =========================================================================
  // Health Management
  // =========================================================================

  /// Record one physical callback and, when requested, its logical completion.
  /// Called only from tracked transport wrappers.
  Status _updateHealth(const Status& st, bool logicalComplete = true);
  Status _completeLogicalOperation(const Status& st);
  void _reassertOfflineLatch();
  void _recordProtocolFailure(const Status& st, bool tracked);

  /// Record any bus activity (including expected NACK)
  void _recordBusActivity(uint32_t nowMs);

  // =========================================================================
  // Internal Helpers
  // =========================================================================

  uint32_t _periodicFetchMarginMs() const;
  uint32_t _notReadyWindowMs() const;
  uint32_t _periodicReadyMs(uint32_t nowMs) const;
  uint32_t _periodicRetryMs(uint32_t nowMs) const;
  bool _singleShotMeasurementPending() const;
  bool _jobActive() const { return _jobType != JobType::NONE; }
  uint32_t _allocateJobId();
  JobEffect _effectForPhase(JobPhase phase, bool ambiguous) const;
  void _clearJobState();
  bool _commandDelayElapsed() const;
  void _markCommandAttempt();
  Status _ensureCommandDelay();
  Status _waitMs(uint32_t delayMs);
  Status _readStatusRaw(uint16_t& raw, bool tracked,
                        bool logicalComplete = true);
  Status _readMeasurementRawNoDelay(RawSample& out, bool tracked, bool allowNoData);
  Status _enterPeriodic(PeriodicRate rate, Repeatability rep, bool art);
  Status _stopPeriodicInternal(bool* breakAttempted = nullptr);
  Status _applyCachedSettingsAfterReset();
  Status _admitRecoveryAttempt();
  Status _performRecoveryLadder();
  void _setSafeBaseline();
  void _setDefaultsToConfigAndCache();
  void _syncCacheFromConfig();

  static uint8_t _crc8(const uint8_t* data, size_t len);
  static uint16_t _commandForSingleShot(Repeatability rep, ClockStretching stretch);
  static uint16_t _commandForPeriodic(Repeatability rep, PeriodicRate rate);
  static uint16_t _commandForAlertRead(AlertLimitKind kind);
  static uint16_t _commandForAlertWrite(AlertLimitKind kind);
  static uint32_t _periodMsForRate(PeriodicRate rate);
  static bool _durationElapsed(uint32_t now, uint32_t start, uint32_t duration);
  static bool _timeElapsed(uint32_t now, uint32_t target);
  static void _parseStatusRegister(uint16_t raw, StatusRegister& out);

  // =========================================================================
  // State
  // =========================================================================

  Config _config;
  bool _initialized = false;
  DriverState _driverState = DriverState::UNINIT;

  // Health counters
  uint32_t _lastOkMs = 0;
  uint32_t _lastErrorMs = 0;
  uint32_t _lastBusActivityMs = 0;
  Status _lastError = Status::Ok();
  uint8_t _consecutiveFailures = 0;
  uint32_t _totalFailures = 0;
  uint32_t _totalSuccess = 0;
  uint32_t _transportFailures = 0;
  uint32_t _transportSuccess = 0;
  uint32_t _protocolFailures = 0;
  uint32_t _totalNotReady = 0;
  uint32_t _totalInferredNotReady = 0;
  bool _allowOfflineI2c = false;

  // Command timing
  uint32_t _lastCommandUs = 0;
  uint32_t _lastCommandMs = 0;
  bool _lastCommandValid = false;

  // Measurement state
  bool _measurementRequested = false;
  bool _measurementReady = false;
  bool _hasSample = false;
  JobPhase _measurementPhase = JobPhase::IDLE;
  JobType _jobType = JobType::NONE;
  uint32_t _jobRequestId = 0;
  uint32_t _nextJobId = 1;
  uint32_t _jobDeadlineMs = 0;
  bool _jobHasDeadline = false;
  JobEffect _jobEffect = JobEffect::NONE;
  uint32_t _jobWakeMs = 0;
  Status _lastMeasurementStatus = Status::Error(Err::MEASUREMENT_NOT_READY,
                                                "Measurement not ready");
  uint32_t _measurementReadyMs = 0;
  uint32_t _periodicStartMs = 0;
  uint32_t _lastFetchMs = 0;
  bool _lastFetchValid = false;
  uint32_t _periodMs = 0;
  uint32_t _sampleTimestampMs = 0;
  uint32_t _missedSamples = 0;
  uint32_t _missedRemainderMs = 0;
  uint32_t _notReadyStartMs = 0;
  bool _notReadyStartValid = false;
  uint32_t _notReadyCount = 0;
  uint32_t _lastRecoverMs = 0;
  bool _lastRecoverValid = false;

  CachedSettings _cachedSettings = {};
  bool _hasCachedSettings = false;

  RawSample _rawSample;
  CompensatedSample _compSample;
  Mode _mode = Mode::SINGLE_SHOT;
  bool _periodicActive = false;
  bool _hardwareStateValid = false;
};

} // namespace SHT3x
