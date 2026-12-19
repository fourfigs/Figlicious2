#ifndef GOOD_KARMA_H
#define GOOD_KARMA_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Good Karma Module
// Probe request listener + rogue AP responder
// Created: 2026-02-16
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <Arduino.h>

namespace GoodKarma {

// Initialize — starts probe collection
void setup();

// Main loop — handles collection + attack
void loop();

// Check if user requested exit
bool isExitRequested();

// Cleanup — stop WiFi, release resources
void cleanup();

}  // namespace GoodKarma

#endif // GOOD_KARMA_H
