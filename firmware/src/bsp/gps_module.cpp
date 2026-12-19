// Figlicious2 GPS Module Implementation
// Wraps GnssCyd2Usb / NmeaParser with the legacy gps_module.h API.
// Created: 2026-02-19

#include "bsp/gps_module.hpp"

#include <cstring>
#include <ctime>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace figlicious::bsp {

namespace {

constexpr const char* kTag = "GPS_MODULE";
constexpr uint32_t kGpsTimeoutMs = 30000;  // Consider GPS stale after 30s

// Singleton instance
GnssCyd2Usb* g_gnss = nullptr;
GPSData g_data{};
bool g_initialized = false;
uint32_t g_last_fix_ms = 0;

GPSStatus stateToGpsStatus(GnssCyd2Usb::State state) {
    switch (state) {
        case GnssCyd2Usb::State::Disabled:
        case GnssCyd2Usb::State::NoReceiver:
            return GPS_NO_MODULE;
        case GnssCyd2Usb::State::DetectingBaud:
        case GnssCyd2Usb::State::ReceivingNoFix:
            return GPS_SEARCHING;
        case GnssCyd2Usb::State::Fix2D:
            return GPS_FIX_2D;
        case GnssCyd2Usb::State::Fix3D:
            return GPS_FIX_3D;
    }
    return GPS_NO_MODULE;
}

void updateDataFromFix() {
    if (!g_gnss) return;
    const auto& fix = g_gnss->lastFix();

    g_data.valid = fix.valid;
    g_data.latitude = fix.latitude;
    g_data.longitude = fix.longitude;
    g_data.altitude = fix.altitudeMeters;
    g_data.hdop = fix.hdop;
    g_data.satellites = fix.satellites;
    g_data.year = fix.year;
    g_data.month = fix.month;
    g_data.day = fix.day;
    g_data.hour = fix.hour;
    g_data.minute = fix.minute;
    g_data.second = fix.second;
    g_data.age = fix.utc == core::SystemTime{} ? 0 : g_last_fix_ms;

    if (g_data.valid) {
        g_last_fix_ms = 0;
    } else {
        g_last_fix_ms += 100;  // approximate, updated by caller
    }
}

} // namespace

bool gpsSetup() {
    if (g_initialized) return true;
    g_gnss = new GnssCyd2Usb(GnssCyd2Usb::Config{});
    if (g_gnss->begin() != ESP_OK) {
        ESP_LOGE(kTag, "GNSS initialization failed");
        delete g_gnss;
        g_gnss = nullptr;
        return false;
    }
    g_initialized = true;
    ESP_LOGI(kTag, "GPS module initialized");
    return true;
}

bool gpsInitSilent() {
    return gpsSetup();
}

void gpsUpdate() {
    if (!g_gnss || !g_initialized) return;
    g_gnss->poll();
    updateDataFromFix();
}

bool gpsHasFix() {
    return g_data.valid;
}

GPSData gpsGetData() {
    return g_data;
}

std::string gpsGetLocationString() {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6f,%.6f", g_data.latitude, g_data.longitude);
    return std::string(buf);
}

std::string gpsGetTimestamp() {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  g_data.year, g_data.month, g_data.day,
                  g_data.hour, g_data.minute, g_data.second);
    return std::string(buf);
}

bool gpsIsFresh() {
    return g_data.valid && g_last_fix_ms < kGpsTimeoutMs;
}

GPSStatus gpsGetStatus() {
    if (!g_gnss) return GPS_NO_MODULE;
    return stateToGpsStatus(g_gnss->state());
}

uint8_t gpsGetSatellites() {
    return static_cast<uint8_t>(g_data.satellites);
}

void gpsStop() {
    if (g_gnss) {
        g_gnss->end();
        delete g_gnss;
        g_gnss = nullptr;
    }
    g_initialized = false;
}

} // namespace figlicious::bsp