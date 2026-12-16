#include "app/good_karma.hpp"

#include "app/radios.hpp"

namespace figlicious::app {
namespace {

constexpr std::uint8_t kHopChannels[] = {1, 6, 11, 2, 3, 4, 5, 7,
                                         8, 9, 10, 12, 13};
constexpr std::size_t kHopChannelCount =
    sizeof(kHopChannels) / sizeof(kHopChannels[0]);
constexpr std::uint32_t kHopIntervalMs = 500;

}  // namespace

void GoodKarmaService::beginCollection() {
  if (collecting_) return;
  const auto status = radio_.startProbeCapture();
  if (!status.isOk()) return;
  engine_.beginCollection();
  collecting_ = true;
  hopIndex_ = 0;
  lastHopMs_ = 0;
}

void GoodKarmaService::endCollection() {
  if (!collecting_) return;
  radio_.stopProbeCapture();
  collecting_ = false;
}

core::Status GoodKarmaService::start() {
  if (attacking_) {
    (void)toggleAttack();
  }
  endCollection();
  engine_.reset();
  const auto status = radio_.startProbeCapture();
  if (!status.isOk()) {
    return status;
  }
  engine_.beginCollection();
  collecting_ = true;
  hopIndex_ = 0;
  lastHopMs_ = 0;
  return core::Status::ok();
}

core::Status GoodKarmaService::stop() {
  core::Status status = core::Status::ok();
  if (attacking_) {
    status = radio_.stopRogueAp();
    attacking_ = false;
  }
  endCollection();
  engine_.reset();
  return status;
}

core::Status GoodKarmaService::select(std::size_t index) {
  return engine_.select(index);
}

core::Status GoodKarmaService::toggleAttack() {
  if (attacking_) {
    const auto status = radio_.stopRogueAp();
    attacking_ = false;
    engine_.stopAttack();
    beginCollection();
    return status;
  }

  const core::GoodKarmaEntry* entry = engine_.selectedEntry();
  if (entry == nullptr) {
    return core::Status::fail(core::ErrorCode::NotReady,
                              "select a probed SSID first");
  }

  endCollection();
  const auto status = radio_.startRogueAp(entry->ssid, entry->channel);
  if (!status.isOk()) {
    beginCollection();
    return status;
  }
  engine_.startAttack();
  attacking_ = true;
  return core::Status::ok();
}

void GoodKarmaService::observeProbe(
    const core::WifiProbeObservation& probe) {
  if (!collecting_ || attacking_) return;
  (void)engine_.observeProbe(probe);
}

void GoodKarmaService::tick(std::uint32_t nowMs) {
  if (!collecting_ || attacking_) return;
  if (lastHopMs_ != 0 && nowMs - lastHopMs_ < kHopIntervalMs) return;
  lastHopMs_ = nowMs;
  hopIndex_ = static_cast<std::uint8_t>((hopIndex_ + 1) % kHopChannelCount);
  (void)radio_.setChannel(kHopChannels[hopIndex_]);
}

}  // namespace figlicious::app
