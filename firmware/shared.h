#ifndef SHARED_H
#define SHARED_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Shared Definitions
// Color palette and screen dimensions
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include "cyd_config.h"

// Theme colors (uint16_t RGB565)
extern uint16_t FIGLICIOUS_MAGENTA;   // Primary (selected items)
extern uint16_t FIGLICIOUS_HOTPINK;   // Accents
extern uint16_t FIGLICIOUS_BRIGHT;    // Highlights
extern uint16_t FIGLICIOUS_VIOLET;    // Accent color
extern uint16_t FIGLICIOUS_CYAN;      // Text color
extern uint16_t FIGLICIOUS_GREEN;     // Secondary accent

// Fixed colors — never change with color mode
const uint16_t FIGLICIOUS_DARK   = 0x2841;  // Dark backgrounds
const uint16_t FIGLICIOUS_BLACK  = 0x0000;  // Pure black
const uint16_t FIGLICIOUS_GUNMETAL = 0x18E3; // Gunmetal gray

// Legacy color mappings (macros follow theme changes at runtime)
#define SHREDDY_TEAL    FIGLICIOUS_MAGENTA
#define SHREDDY_PINK    FIGLICIOUS_MAGENTA
#define SHREDDY_BLACK   FIGLICIOUS_BLACK
#define SHREDDY_BLUE    FIGLICIOUS_MAGENTA
#define SHREDDY_PURPLE  FIGLICIOUS_VIOLET
#define SHREDDY_GREEN   FIGLICIOUS_GREEN
#define SHREDDY_GUNMETAL FIGLICIOUS_GUNMETAL

#define ORANGE          FIGLICIOUS_MAGENTA
const uint16_t GRAY = 0x8410;
#define BLUE            FIGLICIOUS_MAGENTA
const uint16_t RED = 0xF800;
#define GREEN           FIGLICIOUS_GREEN
const uint16_t BLACK = 0x0000;
const uint16_t WHITE = 0xFFFF;
const uint16_t LIGHT_GRAY = 0xC618;
const uint16_t DARK_GRAY = FIGLICIOUS_GUNMETAL;

// TFT color defines
#define TFT_DARKBLUE  0x3166
#define TFT_LIGHTBLUE FIGLICIOUS_MAGENTA
#define TFTWHITE      0xFFFF
#define TFT_GRAY      0x8410
#define SELECTED_ICON_COLOR FIGLICIOUS_MAGENTA

// Menu state variables
extern bool in_sub_menu;
extern bool feature_active;
extern bool submenu_initialized;
extern bool is_main_menu;
extern bool feature_exit_requested;

// CYD-specific state
extern bool gps_enabled;
extern bool gps_has_fix;

// Screen dimensions (from cyd_config.h)
// SCREEN_WIDTH and SCREEN_HEIGHT are already defined in cyd_config.h

// Status bar height
#define STATUS_BAR_HEIGHT 0

#endif // SHARED_H
