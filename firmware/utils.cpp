// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Utility Functions Implementation (Pure ESP-IDF)
// Button handling, display helpers, common utilities
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include "utils.h"
#include "bsp/display.hpp"
#include "bsp/color.hpp"

// STATUS_BAR_HEIGHT was previously provided by shared.h; define it here to
// avoid pulling in the shared.h color redefinitions.
#ifndef STATUS_BAR_HEIGHT
#define STATUS_BAR_HEIGHT 0
#endif

#include <cstdio>
#include <cstring>
#include <ctime>
#include <cinttypes>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_private/esp_clk.h"
#include "nvs_flash.h"
#include "nvs.h"

namespace {

constexpr const char* kTag = "UTILS";
constexpr const char* kNvsNamespace = "figlicious";

// NVS settings keys
constexpr const char* kKeyMagic      = "magic";
constexpr const char* kKeyBrightness = "bright";
constexpr const char* kKeyTimeout    = "timeout";
constexpr const char* kKeyColorSwap  = "colorswap";
constexpr const char* kKeyTouchCal   = "touchcal";
constexpr const char* kKeyRotation   = "rotation";
constexpr const char* kKeyInverted   = "inverted";
constexpr const char* kKeyColorMode  = "colormode";
constexpr const char* kKeyPinEnabled = "pinenabled";
constexpr const char* kKeyDevicePin  = "devicepin";
constexpr const char* kKeyDisclaimer = "disclaimer";
constexpr const char* kKeyBlueTeam   = "blueteam";

constexpr uint16_t kSettingsMagic = 0xCD09;

}  // namespace

// Theme color storage (matches legacy utils.cpp defaults).
// Defined at global scope to satisfy the extern declarations in utils.h and
// be usable across translation units.
uint16_t FIGLICIOUS_MAGENTA = 0x041F;
uint16_t FIGLICIOUS_HOTPINK = 0xF81F;
uint16_t FIGLICIOUS_BRIGHT  = 0xF81F;
uint16_t FIGLICIOUS_VIOLET  = 0x780F;
uint16_t FIGLICIOUS_CYAN    = 0xF81F;
uint16_t FIGLICIOUS_GREEN   = 0x780F;

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// DISPLAY HELPERS
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

void clearScreen(figlicious::bsp::Display& display) {
    display.fillScreen(FIGLICIOUS_BLACK);
}

void drawStatusBar(figlicious::bsp::Display& display) {
    display.fillRect(0, 0, SCREEN_WIDTH, 24, FIGLICIOUS_DARK);
    display.drawText(5, 4, "FIGLICIOUS", FIGLICIOUS_MAGENTA, FIGLICIOUS_DARK, 1);
}

void drawTitleBar(figlicious::bsp::Display& display, const char* title) {
    display.fillRect(0, STATUS_BAR_HEIGHT + 1, SCREEN_WIDTH, 25, FIGLICIOUS_DARK);
    display.drawText(5, STATUS_BAR_HEIGHT + 5, title, FIGLICIOUS_HOTPINK, FIGLICIOUS_DARK, 2);
    display.fillRect(0, STATUS_BAR_HEIGHT + 26, SCREEN_WIDTH, 1, FIGLICIOUS_VIOLET);
}

void drawMenuItem(figlicious::bsp::Display& display, int y, const char* text, bool selected) {
    if (selected) {
        display.fillRect(0, y, SCREEN_WIDTH, 24, FIGLICIOUS_MAGENTA);
        display.drawText(10, y + 4, text, FIGLICIOUS_BLACK, FIGLICIOUS_MAGENTA, 2);
    } else {
        display.fillRect(0, y, SCREEN_WIDTH, 24, FIGLICIOUS_BLACK);
        display.drawText(10, y + 4, text, FIGLICIOUS_MAGENTA, FIGLICIOUS_BLACK, 2);
    }
}

void drawProgressBar(figlicious::bsp::Display& display, int x, int y, int width,
                     int height, int percent, uint16_t color) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    display.drawRect(x, y, width, height, FIGLICIOUS_MAGENTA);
    int fillWidth = ((width - 2) * percent) / 100;
    if (fillWidth > 0) {
        display.fillRect(x + 1, y + 1, fillWidth, height - 2, color);
    }
    if (fillWidth < width - 2) {
        display.fillRect(x + 1 + fillWidth, y + 1, width - 2 - fillWidth, height - 2, FIGLICIOUS_BLACK);
    }
}

void drawCenteredText(figlicious::bsp::Display& display, int y, const char* text,
                      uint16_t color, int size) {
    int charWidth = 6 * size;
    int textWidth = static_cast<int>(std::strlen(text)) * charWidth;
    int x = (SCREEN_WIDTH - textWidth) / 2;
    if (x < 0) x = 0;
    display.drawText(x, y, text, color, FIGLICIOUS_BLACK, static_cast<uint8_t>(size));
}

void drawGlitchText(figlicious::bsp::Display& display, int y, const char* text) {
    // Chromatic aberration: shadow + main
    display.drawText(11, y + 1, text, FIGLICIOUS_BLACK, FIGLICIOUS_BLACK, 2);
    display.drawText(10, y, text, FIGLICIOUS_MAGENTA, FIGLICIOUS_BLACK, 2);
}

void drawGlitchTitle(figlicious::bsp::Display& display, int y, const char* text) {
    drawGlitchText(display, y, text);
}

void drawGlitchStatus(figlicious::bsp::Display& display, int y, const char* text,
                      uint16_t color) {
    int w = static_cast<int>(std::strlen(text)) * 12;
    int x = (SCREEN_WIDTH - w) / 2;
    if (x < 0) x = 0;
    display.drawText(x, y, text, color, FIGLICIOUS_BLACK, 2);
}

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// STRING UTILITIES
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

int truncateString(char* out, std::size_t out_size, const char* str, int maxChars) {
    int len = static_cast<int>(std::strlen(str));
    if (len <= maxChars) {
        std::strncpy(out, str, out_size - 1);
        out[out_size - 1] = '\0';
        return len;
    }
    int trunc = maxChars - 2;
    if (trunc < 0) trunc = 0;
    std::strncpy(out, str, static_cast<std::size_t>(trunc));
    out[trunc] = '.';
    out[trunc + 1] = '.';
    out[trunc + 2] = '\0';
    return trunc + 2;
}

void formatFrequency(char* out, std::size_t out_size, float mhz) {
    std::snprintf(out, out_size, "%.2f MHz", mhz);
}

void formatRSSI(char* out, std::size_t out_size, int rssi) {
    std::snprintf(out, out_size, "%d dBm", rssi);
}

void getElapsedTimeString(char* out, std::size_t out_size, uint32_t startMillis) {
    uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
    uint32_t elapsed = (now - startMillis) / 1000;
    if (elapsed < 60) {
        std::snprintf(out, out_size, "%" PRIu32 "s", elapsed);
    } else if (elapsed < 3600) {
        std::snprintf(out, out_size, "%" PRIu32 "m %" PRIu32 "s", elapsed / 60, elapsed % 60);
    } else {
        std::snprintf(out, out_size, "%" PRIu32 "h %" PRIu32 "m", elapsed / 3600, (elapsed % 3600) / 60);
    }
}

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// NVS SETTINGS
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

static nvs_handle_t openNvs(nvs_open_mode_t mode) {
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNvsNamespace, mode, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "nvs_open failed: %s", esp_err_to_name(err));
    }
    return handle;
}

void saveSettings() {
    nvs_handle_t handle = openNvs(NVS_READWRITE);
    if (!handle) return;

    nvs_set_u16(handle, kKeyMagic, kSettingsMagic);
    nvs_set_u8(handle, kKeyBrightness, 255);
    nvs_set_u16(handle, kKeyTimeout, 60);
    nvs_set_u8(handle, kKeyColorSwap, 0);
    nvs_set_u8(handle, kKeyTouchCal, 0);
    nvs_set_u8(handle, kKeyRotation, 0);
    nvs_set_u8(handle, kKeyInverted, 0);
    nvs_set_u8(handle, kKeyColorMode, 0);
    nvs_set_u8(handle, kKeyPinEnabled, 0);
    nvs_set_u16(handle, kKeyDevicePin, 0);
    nvs_set_u8(handle, kKeyDisclaimer, 0);
    nvs_set_u8(handle, kKeyBlueTeam, 0);

    esp_err_t err = nvs_commit(handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "nvs_commit failed: %s", esp_err_to_name(err));
    }
    nvs_close(handle);
}

void loadSettings() {
    nvs_handle_t handle = openNvs(NVS_READONLY);
    if (!handle) {
        saveSettings();
        return;
    }

    uint16_t magic = 0;
    esp_err_t err = nvs_get_u16(handle, kKeyMagic, &magic);
    if (err != ESP_OK || magic != kSettingsMagic) {
        nvs_close(handle);
        saveSettings();
        return;
    }

    nvs_close(handle);
}

void applyColorOrder() {
    // ESP-IDF bsp::Display handles MADCTL/rotation internally.
    // No-op here — color order is set at display init time.
}

void applyColorMode(uint8_t mode) {
    switch (mode) {
        case 1:
            FIGLICIOUS_MAGENTA = 0x067F;
            FIGLICIOUS_HOTPINK = 0xFFE0;
            FIGLICIOUS_BRIGHT  = 0xFFE0;
            FIGLICIOUS_VIOLET  = 0x067F;
            FIGLICIOUS_CYAN    = 0xFFE0;
            FIGLICIOUS_GREEN   = 0x067F;
            break;
        case 2:
            FIGLICIOUS_MAGENTA = 0x07FF;
            FIGLICIOUS_HOTPINK = 0xFFFF;
            FIGLICIOUS_BRIGHT  = 0xFFFF;
            FIGLICIOUS_VIOLET  = 0x07FF;
            FIGLICIOUS_CYAN    = 0xFFFF;
            FIGLICIOUS_GREEN   = 0x07E0;
            break;
        default:
            FIGLICIOUS_MAGENTA = 0x041F;
            FIGLICIOUS_HOTPINK = 0xF81F;
            FIGLICIOUS_BRIGHT  = 0xF81F;
            FIGLICIOUS_VIOLET  = 0x780F;
            FIGLICIOUS_CYAN    = 0xF81F;
            FIGLICIOUS_GREEN   = 0x780F;
            break;
    }
}

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// DEBUG HELPERS
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

void printHeapStatus() {
    ESP_LOGI(kTag, "Free heap: %u bytes", esp_get_free_heap_size());
    ESP_LOGI(kTag, "Min free heap: %u bytes", esp_get_minimum_free_heap_size());
}

void printSystemInfo() {
    ESP_LOGI(kTag, "================ SYSTEM INFO ================");
    ESP_LOGI(kTag, "Screen: %dx%d", SCREEN_WIDTH, SCREEN_HEIGHT);
    ESP_LOGI(kTag, "CPU Freq: %u MHz", esp_clk_cpu_freq() / 1000000);
    ESP_LOGI(kTag, "Free heap: %u bytes", esp_get_free_heap_size());
    ESP_LOGI(kTag, "SDK: %s", esp_get_idf_version());
    ESP_LOGI(kTag, "=============================================");
}
