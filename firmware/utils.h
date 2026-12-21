#ifndef UTILS_H
#define UTILS_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Utilities - Display Helpers (Pure ESP-IDF)
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "cyd_config.h"
#include "henny_penny_font.h"
#include "icon.h"

namespace figlicious::bsp {
class Display;
}

// Theme colors (RGB565). Defined in utils.cpp.
extern uint16_t FIGLICIOUS_MAGENTA;
extern uint16_t FIGLICIOUS_HOTPINK;
extern uint16_t FIGLICIOUS_BRIGHT;
extern uint16_t FIGLICIOUS_VIOLET;
extern uint16_t FIGLICIOUS_CYAN;
extern uint16_t FIGLICIOUS_GREEN;

const uint16_t FIGLICIOUS_DARK   = 0x2841;
const uint16_t FIGLICIOUS_BLACK  = 0x0000;
const uint16_t FIGLICIOUS_GUNMETAL = 0x18E3;

// Display helper functions — take a Display& so they don't depend on a global tft.
void clearScreen(figlicious::bsp::Display& display);
void drawStatusBar(figlicious::bsp::Display& display);
void drawTitleBar(figlicious::bsp::Display& display, const char* title);
void drawMenuItem(figlicious::bsp::Display& display, int y, const char* text, bool selected);
void drawProgressBar(figlicious::bsp::Display& display, int x, int y, int width,
                     int height, int percent, uint16_t color);
void drawCenteredText(figlicious::bsp::Display& display, int y, const char* text,
                      uint16_t color, int size);
void drawGlitchText(figlicious::bsp::Display& display, int y, const char* text);
void drawGlitchTitle(figlicious::bsp::Display& display, int y, const char* text);
void drawGlitchStatus(figlicious::bsp::Display& display, int y, const char* text,
                      uint16_t color);

// String utilities (no Arduino String)
int truncateString(char* out, std::size_t out_size, const char* str, int maxChars);
void formatFrequency(char* out, std::size_t out_size, float mhz);
void formatRSSI(char* out, std::size_t out_size, int rssi);
void getElapsedTimeString(char* out, std::size_t out_size, uint32_t startMillis);

// EEPROM / storage helpers — now NVS-based
void saveSettings();
void loadSettings();
void applyColorOrder();
void applyColorMode(uint8_t mode);

// Debug helpers
void printHeapStatus();
void printSystemInfo();

#endif // UTILS_H
