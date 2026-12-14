// Headless Wi-Fi station link contract and reconnection test harness.
//
// Evidence: the slices contain the station scanner and APSTA setup logs but no
// station-connect, disconnect, or reconnect-test workflow. Everything below is
// [INFERRED]: a small contract a backend implements with its own radio stack,
// plus a deterministic state machine that cycles connect -> hold -> drop ->
// reconnect and reports whether the link came back.
//
// The harness performs no radio I/O itself and never logs the passphrase.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/common/clock.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

enum class WifiLinkState : std::uint8_t {
  Idle = 0,
  Connecting,
  Connected,
  Disconnected,
  Failed,
  Fault,
};

inline std::string_view toString(WifiLinkState state) noexcept {
  switch (state) {
    case WifiLinkState::Connecting:
      return "connecting";
    case WifiLinkState::Connected:
      return "connected";
    case WifiLinkState::Disconnected:
      return "disconnected";
    case WifiLinkState::Failed:
      return "failed";
    case WifiLinkState::Fault:
      return "fault";
    case WifiLinkState::Idle:
      break;
  }
  return "idle";
}

struct WifiConnectRequest {
  std::string ssid{};
  // Sensitive. The core never logs or copies this into status structures.
  std::string passphrase{};
  std::optional<MacAddress> bssid{};
  std::optional<std::uint8_t> channel{};
};

struct WifiLinkInfo {
  MacAddress bssid{};
  MacAddress station{};
  std::string ssid{};
  std::uint8_t channel{0};
  int8_t rssiDbm{0};
  SystemTime connectedAt{};
};

enum class WifiLinkEventKind : std::uint8_t {
  Connected = 0,
  Disconnected,
  ConnectFailed,
};

inline std::string_view toString(WifiLinkEventKind kind) noexcept {
  switch (kind) {
    case WifiLinkEventKind::Connected:
      return "connected";
    case WifiLinkEventKind::Disconnected:
      return "disconnected";
    case WifiLinkEventKind::ConnectFailed:
      return "connect-failed";
  }
  return "unknown";
}

struct WifiLinkEvent {
  WifiLinkEventKind kind{WifiLinkEventKind::Connected};
  WifiLinkInfo link{};
  Status status{};
  SystemTime at{};
};

using WifiLinkEventCallback = std::function<void(const WifiLinkEvent&)>;

// Implemented outside the core by the radio glue (ESP-IDF, host simulator).
class IWifiStationLink {
 public:
  virtual ~IWifiStationLink() = default;

  virtual Status connect(const WifiConnectRequest& request) = 0;
  virtual Status disconnect() = 0;
  virtual WifiLinkState state() const = 0;
  virtual WifiLinkInfo link() const = 0;

  // Backends should report asynchronous link changes here. Implementations
  // may ignore it if their connect/disconnect calls are synchronous.
  virtual void setEventCallback(WifiLinkEventCallback callback) {
    (void)callback;
  }
};

inline constexpr std::size_t kReconnectMaxPassphraseBytes = 64;
inline constexpr std::uint32_t kReconnectMaxCycles = 1000;
inline constexpr std::uint32_t kReconnectMaxAttempts = 100;
// [INFERRED] Upper bound on retry delay; keeps the state machine from waiting
// for a caller-supplied value that can never be reached in a test run.
inline constexpr std::int64_t kReconnectMaxDelayMs = 24LL * 60LL * 60LL * 1000LL;

struct ReconnectTestConfig {
  WifiConnectRequest request{};
  // Completed connect -> hold -> drop cycles required to pass.
  std::uint32_t cycles{3};
  // Attempts allowed inside one cycle before the cycle is failed.
  std::uint32_t maxAttemptsPerCycle{5};
  Milliseconds connectTimeout{15000};
  Milliseconds retryDelay{2000};
  // How long to stay connected before forcing a drop. Ignored when
  // forceDrop is false.
  Milliseconds holdTime{5000};
  bool forceDrop{true};
};

enum class ReconnectPhase : std::uint8_t {
  Idle = 0,
  Connecting,
  WaitingRetry,
  Connected,
  Passed,
  Failed,
};

inline std::string_view toString(ReconnectPhase phase) noexcept {
  switch (phase) {
    case ReconnectPhase::Connecting:
      return "connecting";
    case ReconnectPhase::WaitingRetry:
      return "waiting-retry";
    case ReconnectPhase::Connected:
      return "connected";
    case ReconnectPhase::Passed:
      return "passed";
    case ReconnectPhase::Failed:
      return "failed";
    case ReconnectPhase::Idle:
      break;
  }
  return "idle";
}

struct ReconnectStats {
  std::uint64_t attempts{0};
  std::uint64_t connects{0};
  std::uint64_t connectFailures{0};
  std::uint64_t timeouts{0};
  std::uint64_t disconnects{0};
  std::uint64_t cyclesStarted{0};
  std::uint64_t cyclesCompleted{0};
  std::uint64_t cyclesFailed{0};
  Milliseconds totalConnected{0};
};

struct ReconnectStatus {
  bool running{false};
  ReconnectPhase phase{ReconnectPhase::Idle};
  std::uint32_t cycle{0};
  ReconnectStats stats{};
  WifiLinkState linkState{WifiLinkState::Idle};
  std::optional<Error> lastError{};
};

inline Status validateReconnectConfig(const ReconnectTestConfig& config) {
  if (config.request.ssid.empty()) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect SSID is empty");
  }
  if (!isValidSsid(config.request.ssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect SSID exceeds 32 octets");
  }
  if (config.request.passphrase.size() > kReconnectMaxPassphraseBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect passphrase exceeds bound");
  }
  if (config.request.bssid.has_value() &&
      !isUsableWifiAddress(*config.request.bssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect BSSID is not usable");
  }
  if (config.request.channel.has_value() &&
      !isValidWifiChannel(*config.request.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect channel is out of range");
  }
  if (config.cycles == 0 || config.cycles > kReconnectMaxCycles) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect cycle count is out of range");
  }
  if (config.maxAttemptsPerCycle == 0 ||
      config.maxAttemptsPerCycle > kReconnectMaxAttempts) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect attempt count is out of range");
  }
  if (config.connectTimeout.count() <= 0) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect connect timeout must be positive");
  }
  if (config.retryDelay.count() < 0 ||
      config.retryDelay.count() > kReconnectMaxDelayMs) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect retry delay is out of range");
  }
  if (config.holdTime.count() < 0 ||
      config.holdTime.count() > kReconnectMaxDelayMs) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "reconnect hold time is out of range");
  }
  return Status::ok();
}

// Drives an IWifiStationLink through repeated connect/hold/drop cycles.
//
// The owner must call tick() periodically (or whenever the link state may have
// changed) so timeouts and the next attempt are scheduled. Events from the
// backend are also accepted through onEvent(); callbacks are installed on
// start(). When the test reaches Passed/Failed from inside a backend callback,
// the callback is detached on the next tick() (or on stop()/destruction).
// onEvent() is not thread-safe; serialise it with tick() the way the rest of
// the core is driven.
class ReconnectTester final {
 public:
  ReconnectTester(IWifiStationLink* link, IClock* clock, ILogSink* log = nullptr)
      : link_(link), clock_(clock), log_(log) {}

  ~ReconnectTester() {
    if (link_ != nullptr) {
      link_->setEventCallback(nullptr);
    }
  }

  Status start(const ReconnectTestConfig& config) {
    if (link_ == nullptr) {
      return Status::fail(ErrorCode::NotReady, "no Wi-Fi station backend");
    }
    if (clock_ == nullptr) {
      return Status::fail(ErrorCode::NotReady, "no clock");
    }
    if (running_) {
      return Status::fail(ErrorCode::Busy, "reconnect test already running");
    }
    if (auto valid = validateReconnectConfig(config); !valid.isOk()) {
      return valid;
    }

    config_ = config;
    stats_ = ReconnectStats{};
    lastError_.reset();
    cycle_ = 1;
    attemptInCycle_ = 0;
    running_ = true;
    stats_.cyclesStarted = 1;
    phase_ = ReconnectPhase::Connecting;
    clearCallbackPending_ = false;
    link_->setEventCallback([this](const WifiLinkEvent& event) {
      onEvent(event);
    });
    logLine("reconnect test started");
    beginAttempt();
    return Status::ok();
  }

  Status stop() {
    if (!running_) {
      requestClearCallback();
      return Status::ok();
    }
    if (phase_ == ReconnectPhase::Connected) {
      stats_.totalConnected += elapsed(connectedAt_, clock_->nowMonotonic());
    }
    running_ = false;
    phase_ = ReconnectPhase::Idle;
    if (link_ != nullptr) {
      (void)link_->disconnect();
      requestClearCallback();
    }
    logLine("reconnect test stopped");
    return Status::ok();
  }

  void onEvent(const WifiLinkEvent& event) {
    ++dispatchDepth_;
    switch (event.kind) {
      case WifiLinkEventKind::Connected:
        handleConnected(event.link);
        break;
      case WifiLinkEventKind::Disconnected:
        handleDisconnected();
        break;
      case WifiLinkEventKind::ConnectFailed:
        attemptFailed(event.status.isOk()
                          ? Status::fail(ErrorCode::RadioFailure,
                                         "link reported connect failure")
                          : event.status,
                      false);
        break;
    }
    --dispatchDepth_;
  }

  // Advances timeouts and the retry schedule. Safe to call while stopped; a
  // stopped tester still services a deferred callback detach.
  void tick() {
    servicePendingClear();
    if (!running_ || link_ == nullptr || clock_ == nullptr) {
      return;
    }
    const SteadyTime now = clock_->nowMonotonic();

    // Reconcile backends that changed state without invoking the callback.
    if (phase_ == ReconnectPhase::Connecting &&
        link_->state() == WifiLinkState::Connected) {
      handleConnected(link_->link());
    }
    if (phase_ == ReconnectPhase::Connected &&
        link_->state() == WifiLinkState::Disconnected) {
      handleDisconnected();
    }

    switch (phase_) {
      case ReconnectPhase::Connecting:
        if (now >= deadline_) {
          (void)link_->disconnect();
          attemptFailed(
              Status::fail(ErrorCode::Timeout, "connect attempt timed out"),
              true);
        }
        break;
      case ReconnectPhase::Connected:
        if (config_.forceDrop && now >= dropAt_) {
          (void)link_->disconnect();
          if (link_->state() != WifiLinkState::Connected) {
            handleDisconnected();
          }
        }
        break;
      case ReconnectPhase::WaitingRetry:
        if (now >= readyAt_) {
          beginAttempt();
        }
        break;
      default:
        break;
    }
    servicePendingClear();
  }

  bool running() const noexcept { return running_; }
  ReconnectPhase phase() const noexcept { return phase_; }

  ReconnectStatus status() const {
    ReconnectStatus out;
    out.running = running_;
    out.phase = phase_;
    out.cycle = cycle_;
    out.stats = stats_;
    out.linkState = link_ != nullptr ? link_->state() : WifiLinkState::Idle;
    out.lastError = lastError_;
    return out;
  }

 private:
  static Milliseconds elapsed(SteadyTime from, SteadyTime to) {
    if (to <= from) {
      return Milliseconds{0};
    }
    return std::chrono::duration_cast<Milliseconds>(to - from);
  }

  void beginAttempt() {
    phase_ = ReconnectPhase::Connecting;
    attemptInCycle_ += 1;
    stats_.attempts += 1;
    deadline_ = clock_->nowMonotonic() + config_.connectTimeout;
    const Status status = link_->connect(config_.request);
    if (!status.isOk()) {
      attemptFailed(status, false);
    }
  }

  void scheduleRetry() {
    phase_ = ReconnectPhase::WaitingRetry;
    readyAt_ = clock_->nowMonotonic() + config_.retryDelay;
  }

  void handleConnected(const WifiLinkInfo& info) {
    (void)info;
    if (!running_ || phase_ != ReconnectPhase::Connecting) {
      return;
    }
    phase_ = ReconnectPhase::Connected;
    stats_.connects += 1;
    connectedAt_ = clock_->nowMonotonic();
    if (config_.forceDrop) {
      dropAt_ = connectedAt_ + config_.holdTime;
    }
    logLine("link connected");
  }

  void handleDisconnected() {
    if (!running_ || phase_ != ReconnectPhase::Connected) {
      return;
    }
    stats_.disconnects += 1;
    stats_.totalConnected += elapsed(connectedAt_, clock_->nowMonotonic());
    logLine("link disconnected");
    completeCycle();
  }

  void completeCycle() {
    stats_.cyclesCompleted += 1;
    if (cycle_ >= config_.cycles) {
      finish(true);
      return;
    }
    cycle_ += 1;
    stats_.cyclesStarted += 1;
    attemptInCycle_ = 0;
    scheduleRetry();
  }

  void attemptFailed(const Status& status, bool timeout) {
    if (!running_ || phase_ != ReconnectPhase::Connecting) {
      return;
    }
    if (timeout) {
      stats_.timeouts += 1;
    } else {
      stats_.connectFailures += 1;
    }
    lastError_ = status.error;
    logLine(timeout ? "connect attempt timed out" : "connect attempt failed");

    if (attemptInCycle_ >= config_.maxAttemptsPerCycle) {
      stats_.cyclesFailed += 1;
      finish(false);
      return;
    }
    scheduleRetry();
  }

  void finish(bool passed) {
    running_ = false;
    phase_ = passed ? ReconnectPhase::Passed : ReconnectPhase::Failed;
    if (link_ != nullptr) {
      (void)link_->disconnect();
      requestClearCallback();
    }
    logLine(passed ? "reconnect test passed" : "reconnect test failed");
  }

  // Detaching the link callback from inside that callback would destroy the
  // callable while it runs, so defer until the owning loop calls tick()/stop().
  void requestClearCallback() {
    if (link_ == nullptr) {
      return;
    }
    if (dispatchDepth_ > 0) {
      clearCallbackPending_ = true;
      return;
    }
    clearCallbackPending_ = false;
    link_->setEventCallback(nullptr);
  }

  void servicePendingClear() {
    if (clearCallbackPending_ && dispatchDepth_ == 0) {
      clearCallbackPending_ = false;
      if (link_ != nullptr) {
        link_->setEventCallback(nullptr);
      }
    }
  }

  void logLine(const char* message) {
    if (log_ != nullptr) {
      LogRecord record;
      record.level = LogLevel::Info;
      record.category = LogCategory::Wifi;
      record.message = message;
      log_->write(record);
    }
  }

  IWifiStationLink* link_{nullptr};
  IClock* clock_{nullptr};
  ILogSink* log_{nullptr};
  ReconnectTestConfig config_{};
  ReconnectStats stats_{};
  ReconnectPhase phase_{ReconnectPhase::Idle};
  std::optional<Error> lastError_{};
  bool running_{false};
  std::uint32_t cycle_{0};
  std::uint32_t attemptInCycle_{0};
  std::uint32_t dispatchDepth_{0};
  bool clearCallbackPending_{false};
  SteadyTime deadline_{};
  SteadyTime readyAt_{};
  SteadyTime connectedAt_{};
  SteadyTime dropAt_{};
};

// Host/test backend. The connect plan is consumed in order; once it is empty
// every attempt succeeds. Set autoRespond=false to model a backend that never
// completes a connect (used to exercise the timeout path).
class SimulatedWifiStationLink final : public IWifiStationLink {
 public:
  void setConnectPlan(std::vector<bool> plan) {
    plan_ = std::move(plan);
    nextPlan_ = 0;
  }

  void setAutoRespond(bool value) { autoRespond_ = value; }

  void setLinkInfo(const WifiLinkInfo& info) { info_ = info; }

  std::uint64_t connectCalls() const noexcept { return connectCalls_; }

  bool hasEventCallback() const noexcept {
    return static_cast<bool>(callback_);
  }

  Status connect(const WifiConnectRequest& request) override {
    if (state_ == WifiLinkState::Connected) {
      return Status::fail(ErrorCode::Busy, "simulated link is already up");
    }
    ++connectCalls_;
    state_ = WifiLinkState::Connecting;

    bool success = true;
    if (nextPlan_ < plan_.size()) {
      success = plan_[nextPlan_++];
    }
    if (!autoRespond_) {
      return Status::ok();
    }

    if (success) {
      info_.ssid = request.ssid;
      if (request.bssid.has_value()) {
        info_.bssid = *request.bssid;
      }
      if (request.channel.has_value()) {
        info_.channel = *request.channel;
      }
      state_ = WifiLinkState::Connected;
      emit(WifiLinkEventKind::Connected, Status::ok());
    } else {
      state_ = WifiLinkState::Disconnected;
      emit(WifiLinkEventKind::ConnectFailed,
           Status::fail(ErrorCode::RadioFailure,
                        "simulated connect failure"));
    }
    return Status::ok();
  }

  Status disconnect() override {
    if (state_ == WifiLinkState::Connected) {
      state_ = WifiLinkState::Disconnected;
      emit(WifiLinkEventKind::Disconnected, Status::ok());
    } else if (state_ == WifiLinkState::Connecting) {
      state_ = WifiLinkState::Disconnected;
    }
    return Status::ok();
  }

  // Test hook: models an external drop while connected.
  void simulateDrop() {
    if (state_ == WifiLinkState::Connected) {
      state_ = WifiLinkState::Disconnected;
      emit(WifiLinkEventKind::Disconnected, Status::ok());
    }
  }

  WifiLinkState state() const override { return state_; }
  WifiLinkInfo link() const override { return info_; }

  void setEventCallback(WifiLinkEventCallback callback) override {
    callback_ = std::move(callback);
  }

 private:
  void emit(WifiLinkEventKind kind, const Status& status) {
    // Copy the callback: listeners (including ReconnectTester) may clear it
    // from inside the callback.
    const WifiLinkEventCallback callback = callback_;
    if (callback) {
      WifiLinkEvent event;
      event.kind = kind;
      event.link = info_;
      event.status = status;
      callback(event);
    }
  }

  WifiLinkState state_{WifiLinkState::Idle};
  WifiLinkInfo info_{};
  std::vector<bool> plan_{};
  std::size_t nextPlan_{0};
  bool autoRespond_{true};
  std::uint64_t connectCalls_{0};
  WifiLinkEventCallback callback_{};
};

}  // namespace figlicious::core
