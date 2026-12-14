// Structured logging sink. Nothing here writes to a display, TFT, touch layer,
// or physical button. Integrators forward records to serial, SD, BLE, or a host.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/clock.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

enum class LogLevel : std::uint8_t {
  Trace = 0,
  Debug,
  Info,
  Warn,
  Error,
  Critical,
};

enum class LogCategory : std::uint8_t {
  Core = 0,
  Wifi,
  Ble,
  Signet,
  Drone,
  Gps,
  Export,
  Guard,
  Radio,
  Storage,
};

struct LogRecord {
  SystemTime utc{};
  SteadyTime monotonic{};
  LogLevel level{LogLevel::Info};
  LogCategory category{LogCategory::Core};
  std::string message{};
};

class ILogSink {
 public:
  virtual ~ILogSink() = default;
  virtual void write(const LogRecord& record) = 0;
};

class NullLogSink final : public ILogSink {
 public:
  void write(const LogRecord&) override {}
};

class CallbackLogSink final : public ILogSink {
 public:
  using Callback = std::function<void(const LogRecord&)>;

  explicit CallbackLogSink(Callback callback) : callback_(std::move(callback)) {}

  void write(const LogRecord& record) override {
    if (callback_) {
      callback_(record);
    }
  }

 private:
  Callback callback_;
};

// Non-owning multicast. The core never assumes records are consumed
// synchronously by a particular transport.
class LogBus final {
 public:
  void addSink(ILogSink* sink) {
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

  void removeSink(ILogSink* sink) {
    for (auto it = sinks_.begin(); it != sinks_.end(); ++it) {
      if (*it == sink) {
        sinks_.erase(it);
        return;
      }
    }
  }

  void emit(const LogRecord& record) const {
    for (auto* sink : sinks_) {
      if (sink != nullptr) {
        sink->write(record);
      }
    }
  }

  void log(LogLevel level, LogCategory category, std::string message,
           const IClock& clock) const {
    LogRecord record;
    record.utc = clock.nowUtc();
    record.monotonic = clock.nowMonotonic();
    record.level = level;
    record.category = category;
    record.message = std::move(message);
    emit(record);
  }

 private:
  std::vector<ILogSink*> sinks_{};
};

}  // namespace figlicious::core
