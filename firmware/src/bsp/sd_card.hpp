// microSD card on the CYD's VSPI pins (GPIO18/19/23/5).
#pragma once

#include <cstddef>

#include "board/board_profile.hpp"
#include "esp_err.h"
#include "sdmmc_cmd.h"

namespace figlicious::bsp {

class SdCard {
 public:
  static constexpr const char* kMountPoint = "/sdcard";
  static constexpr const char* kTestPath = "/sdcard/figlicious_bringup.txt";

  SdCard() = default;
  ~SdCard();
  SdCard(const SdCard&) = delete;
  SdCard& operator=(const SdCard&) = delete;

  esp_err_t init(const board::SdPins& pins);
  void deinit();
  bool ready() const { return card_ != nullptr; }

  esp_err_t writeTestFile(const char* text);
  esp_err_t readTestFile(char* out, std::size_t out_size);

 private:
  sdmmc_card_t* card_{nullptr};
  bool bus_initialized_{false};
};

}  // namespace figlicious::bsp
