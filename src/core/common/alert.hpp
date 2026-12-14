// Alerts are structured events, not UI banners. A consumer may render, store,
// or forward them, but the core contains no rendering code.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/log.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

enum class AlertSeverity : std::uint8_t {
  Info = 0,
  Notice,
  Warning,
  Critical,
};

enum class AlertKind : std::uint8_t {
  SessionStarted = 0,
  SessionStopped,
  GpsFixAcquired,
  GpsFixLost,
  GpsNoFix,
  LowHeap,
  WifiRadioFault,
  BleRadioFault,
  DroneDetected,
  DroneFault,
  RemoteIdSeen,
  TrackerFollowing,
  FlockDetected,
  OffensiveStarted,
  OffensiveStopped,
  GuardDenied,
  ExportFailed,
  StorageFault,
  Unknown,
};

struct Alert {
  AlertKind kind{AlertKind::Unknown};
  AlertSeverity severity{AlertSeverity::Info};
  SystemTime at{};
  LogCategory source{LogCategory::Core};
  std::string subject{};
  std::string detail{};
};

class IAlertSink {
 public:
  virtual ~IAlertSink() = default;
  virtual void publish(const Alert& alert) = 0;
};

class NullAlertSink final : public IAlertSink {
 public:
  void publish(const Alert&) override {}
};

class CallbackAlertSink final : public IAlertSink {
 public:
  using Callback = std::function<void(const Alert&)>;

  explicit CallbackAlertSink(Callback callback) : callback_(std::move(callback)) {}

  void publish(const Alert& alert) override {
    if (callback_) {
      callback_(alert);
    }
  }

 private:
  Callback callback_;
};

class AlertBus final {
 public:
  void addSink(IAlertSink* sink) {
    if (sink == nullptr) {
      return;
    }
    for (const auto* existing : sinks_) {
      if (existing == sink) {
        return;
      }
    }
    sinks_.push_back(sink);
  }

  void removeSink(IAlertSink* sink) {
    for (auto it = sinks_.begin(); it != sinks_.end(); ++it) {
      if (*it == sink) {
        sinks_.erase(it);
        return;
      }
    }
  }

  void publish(const Alert& alert) const {
    for (auto* sink : sinks_) {
      if (sink != nullptr) {
        sink->publish(alert);
      }
    }
  }

 private:
  std::vector<IAlertSink*> sinks_{};
};

}  // namespace figlicious::core
