// Error/status primitives. No exceptions are required by the core.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace figlicious::core {

enum class ErrorCode : std::uint8_t {
  None = 0,
  InvalidArgument,
  Unsupported,
  NotReady,
  Busy,
  Timeout,
  AllocationFailed,
  LowHeap,
  RadioFailure,
  GuardDenied,
  ExportFailed,
  CorruptData,
  NotFound,
  Unknown,
};

struct Error {
  ErrorCode code{ErrorCode::None};
  std::string detail{};

  bool ok() const noexcept { return code == ErrorCode::None; }
};

struct Status {
  Error error{};

  Status() = default;
  explicit Status(Error value) : error(std::move(value)) {}

  static Status ok() noexcept { return Status{}; }
  static Status fail(ErrorCode code, std::string detail = {}) {
    return Status(Error{code, std::move(detail)});
  }

  bool isOk() const noexcept { return error.ok(); }
  explicit operator bool() const noexcept { return isOk(); }
};

// Result<T> is used only where a value is produced. Status is used for
// command-style calls. Both are allocation-friendly for host tests; embedded
// builds may replace the sink/index implementations with static storage.
template <typename T>
class Result {
 public:
  Result(T value) : value_(std::move(value)) {}
  explicit Result(Error error) : error_(std::move(error)) {}

  static Result ok(T value) { return Result(std::move(value)); }
  static Result fail(ErrorCode code, std::string detail = {}) {
    return Result(Error{code, std::move(detail)});
  }

  bool hasValue() const noexcept { return value_.has_value(); }
  explicit operator bool() const noexcept { return hasValue(); }

  T& value() { return *value_; }
  const T& value() const { return *value_; }
  T&& take() { return std::move(*value_); }
  const Error& error() const noexcept { return error_; }

 private:
  std::optional<T> value_;
  Error error_{};
};

}  // namespace figlicious::core
