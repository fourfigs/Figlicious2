#ifndef RESOURCE_GATHER_H
#define RESOURCE_GATHER_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 EAPOL/PMKID Capture Module
// 4-way handshake capture with on-device PMKID extraction
// Outputs: hashcat .hc22000 + standard PCAP to SD card
// Created: 2026-02-16
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <Arduino.h>

namespace ResourceGather {

// Initialize — shows AP scan/selection screen
void setup();

// Main loop — handles capture + UI
void loop();

// Check if user requested exit
bool isExitRequested();

// Cleanup — stop promiscuous, release WiFi
void cleanup();

}  // namespace ResourceGather

#endif // RESOURCE_GATHER_H
