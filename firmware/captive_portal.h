#ifndef CAPTIVE_PORTAL_H
#define CAPTIVE_PORTAL_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Captive Portal (Pure ESP-IDF — Minimal Stub)
// Credential harvesting portal — stub implementation.
// Full port of wifi_fixeruppers::CaptivePortal is pending.
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

namespace CaptivePortal {

// Initialize captive portal module
void setup();

// Main loop function
void loop();

// Start the captive portal attack
void startPortal();

// Stop the captive portal attack
void stopPortal();

// Check if portal is active
bool isPortalActive();

// Set SSID for the fake AP
void setSSID(const char* ssid);

// Get current SSID
const char* getSSID();

// Get credential count
int getCredentialCount();

// Check if user requested exit
bool isExitRequested();

// Cleanup
void cleanup();

// Attach display/touch (for future UI)
void setDisplay(void* display);
void setTouch(void* touch);

}  // namespace CaptivePortal

#endif // CAPTIVE_PORTAL_H
