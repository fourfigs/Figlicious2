#ifndef HENNY_PENNY_FONT_H
#define HENNY_PENNY_FONT_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Henny Penny Font - Display Font
// Replaces Nosifer_Regular10pt7b in CollectionsEap (pure ESP-IDF port)
// GFXfont-compatible font declaration
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

// GFXfont-compatible font declaration (defined by TFT_eSPI / Adafruit_GFX)
// Provided as extern so &HennyPenny_Regular10pt7b resolves in collections_eap.cpp.
extern const struct {
  const uint8_t  *bitmap;   // Glyph bitmaps, consolidated into one array
  uint16_t        first;    // First ASCII char
  uint16_t        last;     // Last ASCII char
  uint8_t         yAdvance; // Max y advance (spacing)
} HennyPenny_Regular10pt7b;

#endif // HENNY_PENNY_FONT_H
