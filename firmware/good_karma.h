#ifndef GOOD_KARMA_H
#define GOOD_KARMA_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Good Karma Module (Pure ESP-IDF)
// Probe request listener + rogue AP responder
// Created: 2026-02-16
//
// Phase 1: COLLECT — sniff probe requests, build SSID pool
// Phase 2: ATTACK — spawn matching rogue AP, harvest credentials
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

namespace figlicious::bsp {
class Display;
class Touch;
}

namespace GoodKarma {

// Initialize — starts probe collection
void setup();

// Main loop — handles collection + attack
void loop();

// Check if user requested exit
bool isExitRequested();

// Cleanup — stop WiFi, release resources
void cleanup();

// Attach the display and touch drivers owned by main.cpp.
// Call before setup().
void setDisplay(figlicious::bsp::Display& display);
void setTouch(figlicious::bsp::Touch& touch);

}  // namespace GoodKarma

#endif // GOOD_KARMA_H
