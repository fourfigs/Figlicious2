#ifndef CYD_CONFIG_H
#define CYD_CONFIG_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 CYD Display Configuration
// Screen dimensions and layout constants for the ESP32-2432S028 CYD family.
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

// Icon bar layout (top status/navigation bar)
#define ICON_BAR_TOP     24
#define ICON_BAR_Y       40
#define ICON_BAR_H       32
#define ICON_BAR_BOTTOM  72

// Graph/content area padding
#define GRAPH_PADDED_W   300
#define CONTENT_INNER_W  280

// SD card chip select pin
#define SD_CS 5

// Scale helpers for adaptive UI across panel sizes
#define SCALE_X(v) ((v) * SCREEN_WIDTH  / 320)
#define SCALE_Y(v) ((v) * SCREEN_HEIGHT / 240)
#define SCALE_W(v) ((v) * SCREEN_WIDTH  / 320)
#define SCALE_H(v) ((v) * SCREEN_HEIGHT / 240)

#endif // CYD_CONFIG_H
