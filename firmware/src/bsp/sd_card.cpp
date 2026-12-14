#include "bsp/sd_card.hpp"

#include <cstdio>
#include <cstring>

#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"

namespace figlicious::bsp {
namespace {
constexpr const char* kTag = "CYD-SD";
}

SdCard::~SdCard() { deinit(); }

esp_err_t SdCard::init(const board::SdPins& pins) {
  if (card_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (pins.spi.sck < 0 || pins.spi.mosi < 0 || pins.spi.miso < 0 ||
      pins.cs < 0) {
    return ESP_ERR_INVALID_ARG;
  }

  spi_bus_config_t bus = {};
  bus.mosi_io_num = pins.spi.mosi;
  bus.miso_io_num = pins.spi.miso;
  bus.sclk_io_num = pins.spi.sck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4000;

  esp_err_t err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "SPI3 init failed: %s", esp_err_to_name(err));
    return err;
  }
  bus_initialized_ = true;

  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI3_HOST;

  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.host_id = SPI3_HOST;
  slot.gpio_cs = static_cast<gpio_num_t>(pins.cs);

  esp_vfs_fat_sdmmc_mount_config_t mount = {};
  mount.format_if_mount_failed = false;
  mount.max_files = 5;
  mount.allocation_unit_size = 16 * 1024;

  err = esp_vfs_fat_sdspi_mount(kMountPoint, &host, &slot, &mount, &card_);
  if (err != ESP_OK) {
    ESP_LOGW(kTag, "SD mount failed: %s (no card?)", esp_err_to_name(err));
    card_ = nullptr;
    spi_bus_free(SPI3_HOST);
    bus_initialized_ = false;
    return err;
  }

  const sdmmc_card_t* info = card_;
  ESP_LOGI(kTag, "SD mounted at %s: %.8s, %llu KiB", kMountPoint,
           info->cid.name,
           static_cast<unsigned long long>(info->csd.capacity) *
               static_cast<unsigned long long>(info->csd.sector_size) / 1024ULL);
  return ESP_OK;
}

void SdCard::deinit() {
  if (card_ != nullptr) {
    esp_vfs_fat_sdcard_unmount(kMountPoint, card_);
    card_ = nullptr;
  }
  if (bus_initialized_) {
    spi_bus_free(SPI3_HOST);
    bus_initialized_ = false;
  }
}

esp_err_t SdCard::writeTestFile(const char* text) {
  if (card_ == nullptr || text == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  FILE* file = std::fopen(kTestPath, "w");
  if (file == nullptr) {
    ESP_LOGE(kTag, "cannot open %s for write", kTestPath);
    return ESP_FAIL;
  }
  const int written = std::fprintf(file, "%s\n", text);
  std::fclose(file);
  if (written < 0) {
    return ESP_FAIL;
  }

  char verify[128] = {};
  esp_err_t err = readTestFile(verify, sizeof(verify));
  if (err != ESP_OK) {
    return err;
  }
  if (std::strcmp(verify, text) != 0) {
    ESP_LOGE(kTag, "read-back mismatch: wrote \"%s\", read \"%s\"", text,
             verify);
    return ESP_FAIL;
  }
  ESP_LOGI(kTag, "wrote and read back: %s", verify);
  return ESP_OK;
}

esp_err_t SdCard::readTestFile(char* out, std::size_t out_size) {
  if (card_ == nullptr || out == nullptr || out_size == 0) {
    return ESP_ERR_INVALID_STATE;
  }
  FILE* file = std::fopen(kTestPath, "r");
  if (file == nullptr) {
    return ESP_ERR_NOT_FOUND;
  }
  if (std::fgets(out, static_cast<int>(out_size), file) == nullptr) {
    std::fclose(file);
    return ESP_FAIL;
  }
  std::fclose(file);

  const std::size_t len = std::strlen(out);
  if (len > 0 && out[len - 1] == '\n') {
    out[len - 1] = '\0';
  }
  return ESP_OK;
}

}  // namespace figlicious::bsp
