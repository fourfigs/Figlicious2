#ifndef GOOD_KARMA_H
#define GOOD_KARMA_H

//{~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~{GOOD KARMA}~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~}
// Figlicious2 - Good Karma Module
// listener + AP responder
// Created: 2026-12-18
//{~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~{GOOD KARMA}~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~}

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
