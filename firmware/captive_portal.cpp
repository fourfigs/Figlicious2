// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Captive Portal (Pure ESP-IDF — Minimal Stub)
// Full port of wifi_fixeruppers::CaptivePortal is pending.
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include "captive_portal.h"

#include <cstring>

#include "esp_log.h"

namespace {

constexpr const char* kTag = "CAPTIVE_PORTAL";

char gSSID[33] = {};
bool gPortalActive = false;
bool gExitRequested = false;

}  // namespace

namespace CaptivePortal {

void setup() {
    ESP_LOGW(kTag, "CaptivePortal::setup() — STUB (full port pending)");
    gPortalActive = false;
    gExitRequested = false;
}

void loop() {
    // Stub — no-op until full port
    (void)0;
}

void startPortal() {
    ESP_LOGW(kTag, "CaptivePortal::startPortal() — STUB (full port pending)");
    gPortalActive = true;
}

void stopPortal() {
    ESP_LOGW(kTag, "CaptivePortal::stopPortal() — STUB (full port pending)");
    gPortalActive = false;
}

bool isPortalActive() {
    return gPortalActive;
}

void setSSID(const char* ssid) {
    if (ssid) {
        std::strncpy(gSSID, ssid, sizeof(gSSID) - 1);
        gSSID[sizeof(gSSID) - 1] = '\0';
    }
    ESP_LOGI(kTag, "CaptivePortal SSID set to: %s", gSSID);
}

const char* getSSID() {
    return gSSID;
}

int getCredentialCount() {
    return 0;
}

bool isExitRequested() {
    return gExitRequested;
}

void cleanup() {
    ESP_LOGW(kTag, "CaptivePortal::cleanup() — STUB (full port pending)");
    gPortalActive = false;
    gExitRequested = false;
}

void setDisplay(void* /*display*/) {
    // Stub — no-op
}

void setTouch(void* /*touch*/) {
    // Stub — no-op
}

}  // namespace CaptivePortal
