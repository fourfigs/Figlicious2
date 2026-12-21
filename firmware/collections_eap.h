#ifndef COLLECTIONS_EAP_H
#define COLLECTIONS_EAP_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 EAPOL/PMKID Capture Module
// 4-way handshake capture with on-device PMKID extraction
// Outputs: hashcat .hc22000 + standard PCAP to SD card
// Created: 2026-02-16
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

namespace figlicious::bsp {
class Display;
class Touch;
}

namespace CollectionsEap {

// Initialize — shows AP scan/selection screen
void setup();

// Main loop — handles capture + UI
void loop();

// Check if user requested exit
bool isExitRequested();

// Cleanup — stop promiscuous, release WiFi
void cleanup();

// Attach the display and touch drivers owned by main.cpp.
// Call before setup().
void setDisplay(figlicious::bsp::Display& display);
void setTouch(figlicious::bsp::Touch& touch);

}  // namespace CollectionsEap

#endif // COLLECTIONS_EAP_H
