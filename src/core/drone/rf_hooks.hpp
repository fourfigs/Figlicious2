// RF backend hooks for CC1101 and NRF24.
//
// Evidence:
//   0x117ec "[CC1101] PA module enabled - TX_EN/RX_EN pins active"
//   0x11821 "[CC1101] PA module disabled - standard mode"
//   0x11f2a "[INIT] CC1101 PA module - TX_EN/RX_EN pins initialized (RX mode)"
//   0x62390 "[WARDRIVING] PA module pins restored to OUTPUT LOW"
//   0x11d53 "[INIT] NRF24 check: STATUS=0x%02X SETUP_AW=0x%02X"
//   0x11d8d "[INIT] WARNING: NRF24 not found on compiled pins!"
//   0x11e2e "NRF24 pins: CE=%d CSN=%d"
//   0x39c5c "[BLEJAM] NRF24 INIT OK - isPVariant: %d, chipConnected: %d"
//   0x39c98 "[BLEJAM] CE=GPIO%d, CSN=GPIO%d, SPI: SCK=%d MISO=%d MOSI=%d"
//   0x368b9 "[BLEJAM] Core 0: SPI + NRF24 initialized, CW carrier active, isPVariant=%d"
//   0x3d9ad "[DRONE-JAM] GFSK NOISE active, isPVariant=%d"
//   0x3d9db "[DRONE-JAM] CW carrier active, isPVariant=%d"
//
// The core never assigns GPIO numbers. BoardConfig carries optional,
// caller-supplied pins; the backend decides whether they are usable.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include "core/common/config.hpp"
#include "core/common/result.hpp"
#include "core/drone/drone_types.hpp"

namespace figlicious::core {

enum class RfChip : std::uint8_t {
  Unknown = 0,
  Nrf24,
  Cc1101,
};

enum class RfTxMode : std::uint8_t {
  Off = 0,
  GfskNoise,
  CwCarrier,
};

inline std::string_view toString(RfChip chip) noexcept {
  switch (chip) {
    case RfChip::Nrf24:
      return "nrf24";
    case RfChip::Cc1101:
      return "cc1101";
    case RfChip::Unknown:
      break;
  }
  return "unknown";
}

struct RfStatus {
  RfChip chip{RfChip::Unknown};
  bool initialized{false};
  bool chipConnected{false};
  // Evidence: "isPVariant" is logged for NRF24.
  bool isPVariant{false};
  // Evidence: CC1101 PA module enabled/disabled states.
  bool paEnabled{false};
  bool rxActive{false};
  bool txActive{false};
  RfTxMode txMode{RfTxMode::Off};
  std::optional<std::uint16_t> channel{};
  // Evidence: "[WARDRIVING] PA module pins restored to OUTPUT LOW" (0x62390).
  // The backend owns the pin mapping; this only records that the restore ran.
  // Default false: until a backend confirms it, the pins are not known low.
  bool paPinsRestoredLow{false};
};

using Nrf24FrameSink = std::function<void(const Nrf24Frame&)>;

class IRfBackend {
 public:
  virtual ~IRfBackend() = default;

  // board pins are optional; a backend may fail with InvalidArgument or
  // Unsupported when they are absent rather than guessing values.
  virtual Status init(const BoardConfig& board) = 0;

  virtual Status startRx(std::uint16_t channel) = 0;
  virtual Status stopRx() = 0;

  // NRF24 channel hook. startRx also carries a channel; this is the explicit
  // re-tune path used by presence/channel workflows. [INFERRED]
  virtual Status setChannel(std::uint16_t channel) {
    (void)channel;
    return Status::fail(ErrorCode::Unsupported,
                        "RF backend does not expose channel control");
  }

  // Evidence: "[WARDRIVING] PA module pins restored to OUTPUT LOW" (0x62390).
  // Backends that drive TX_EN/RX_EN must restore both low on teardown.
  virtual Status restorePaPinsLow() {
    return Status::fail(ErrorCode::Unsupported,
                        "RF backend does not expose PA pin restore");
  }

  // NRF24 presence hook. A backend that cannot detect the chip reports false
  // rather than guessing. Evidence: "[INIT] WARNING: NRF24 not found on
  // compiled pins!" (0x11d8d).
  virtual bool present() const { return status().chipConnected; }

  // Drone Jelly output modes. Both are evidenced by the [DRONE-JAM] logs.
  virtual Status startGfskNoise(std::uint16_t channel) = 0;
  virtual Status startCwCarrier(std::uint16_t channel) = 0;
  virtual Status stopTx() = 0;

  // Evidence covers both enabled and disabled PA states. The backend maps the
  // boolean onto whatever TX_EN/RX_EN wiring the integrator supplied.
  virtual Status setPaEnabled(bool enabled) = 0;

  virtual RfStatus status() const = 0;
};

// Minimal reference backend: records the requested state and reports it.
// It performs no radio I/O and claims no chip detection.
class SimulatedRfBackend final : public IRfBackend {
 public:
  Status init(const BoardConfig&) override {
    status_.initialized = true;
    return Status::ok();
  }

  Status startRx(std::uint16_t channel) override {
    status_.rxActive = true;
    status_.channel = channel;
    return Status::ok();
  }

  Status stopRx() override {
    status_.rxActive = false;
    return Status::ok();
  }

  Status setChannel(std::uint16_t channel) override {
    status_.channel = channel;
    return Status::ok();
  }

  Status restorePaPinsLow() override {
    status_.txActive = false;
    status_.txMode = RfTxMode::Off;
    status_.paEnabled = false;
    status_.paPinsRestoredLow = true;
    return Status::ok();
  }

  Status startGfskNoise(std::uint16_t channel) override {
    status_.txActive = true;
    status_.txMode = RfTxMode::GfskNoise;
    status_.channel = channel;
    return Status::ok();
  }

  Status startCwCarrier(std::uint16_t channel) override {
    status_.txActive = true;
    status_.txMode = RfTxMode::CwCarrier;
    status_.channel = channel;
    return Status::ok();
  }

  Status stopTx() override {
    status_.txActive = false;
    status_.txMode = RfTxMode::Off;
    return Status::ok();
  }

  Status setPaEnabled(bool enabled) override {
    status_.paEnabled = enabled;
    status_.paPinsRestoredLow = !enabled;
    return Status::ok();
  }

  RfStatus status() const override { return status_; }

 private:
  RfStatus status_{};
};

// [INFERRED] RAII helper for the observed teardown requirement that PA pins be
// restored to OUTPUT LOW (0x62390). It never names a GPIO: the backend owns
// the mapping. Construct it around any PA-enabled workflow so a fault path
// still restores low.
class RfPaRestoreGuard final {
 public:
  explicit RfPaRestoreGuard(IRfBackend* backend) noexcept : backend_(backend) {}
  ~RfPaRestoreGuard() { (void)restore(); }

  RfPaRestoreGuard(const RfPaRestoreGuard&) = delete;
  RfPaRestoreGuard& operator=(const RfPaRestoreGuard&) = delete;

  Status restore() {
    if (backend_ == nullptr) {
      return Status::ok();
    }
    return backend_->restorePaPinsLow();
  }

 private:
  IRfBackend* backend_{nullptr};
};

}  // namespace figlicious::core
