#ifndef NOSIFER_FONT_H
#define NOSIFER_FONT_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Nosifer Font - Dripping Horror Display Font
// Minimal declaration for Good Karma module compatibility
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

// GFXfont-compatible font declaration (defined by TFT_eSPI / Adafruit_GFX)
// Provided as extern so &Nosifer_Regular10pt7b resolves in good_karma.cpp.
extern const struct {
  const uint8_t  *bitmap;   // Glyph bitmaps, consolidated into one array
  uint16_t        first;    // First ASCII char
  uint16_t        last;     // Last ASCII char
  uint8_t         yAdvance; // Max y advance (spacing)
} Nosifer_Regular10pt7b;

#endif // NOSIFER_FONT_H
