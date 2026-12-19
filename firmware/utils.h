#ifndef UTILS_H
#define UTILS_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Utilities - Display Helpers
// Minimal support header for Good Karma module
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <Arduino.h>
#include "cyd_config.h"
#include "touch_buttons.h"
#include "nosifer_font.h"

// External TFT object
extern class TFT_eSPI tft;

// Display helper functions
void clearScreen();
void drawStatusBar();
void drawTitleBar(const char* title);
void drawMenuItem(int y, const char* text, bool selected);
void drawProgressBar(int x, int y, int width, int height, int percent, uint16_t color);
void drawCenteredText(int y, const char* text, uint16_t color, int size);

// Glitch text - chromatic aberration with Nosifer horror font
void drawGlitchText(int y, const char* text, const GFXfont* font);
void drawGlitchTitle(int y, const char* text);
void drawGlitchStatus(int y, const char* text, uint16_t color);

// String utilities
String truncateString(const String& str, int maxChars);
String formatFrequency(float mhz);
String formatRSSI(int rssi);

// Timing utilities
String getElapsedTimeString(uint32_t startMillis);

// EEPROM / storage helpers
void saveSettings();
void loadSettings();
void applyColorOrder();
void applyColorMode(uint8_t mode);

// Debug helpers
void printHeapStatus();
void printSystemInfo();

#endif // UTILS_H
