#ifndef TOUCH_BUTTONS_H
#define TOUCH_BUTTONS_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Touch Button Handler
// Minimal support header for Good Karma module
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include "cyd_config.h"

// Button identifiers
enum ButtonID {
    BTN_NONE = 0,
    BTN_UP,
    BTN_DOWN,
    BTN_LEFT,
    BTN_RIGHT,
    BTN_SELECT,
    BTN_BACK,
    BTN_BOOT,       // Hardware BOOT button (GPIO0)
    BTN_COUNT
};

// External TFT object (defined in main sketch / bsp)
extern class TFT_eSPI tft;

// Initialization
void touchButtonsSetup();

// Core functions - call in loop()
void touchButtonsUpdate();
ButtonEvent touchButtonsGetEvent();

// Simple button checks - for direct polling
bool buttonPressed(ButtonID btn);
bool buttonHeld(ButtonID btn);
bool buttonReleased(ButtonID btn);

// Button event structure
struct ButtonEvent {
    ButtonID button;
    int state;        // 0=idle, 1=pressed, 2=held, 3=released
    uint16_t x;
    uint16_t y;
    uint32_t pressTime;
    uint32_t holdTime;
};

// Raw touch access
bool getTouchPoint(uint16_t *x, uint16_t *y);
void waitForTouchRelease();

// Compatibility aliases
inline void initButtons() { touchButtonsSetup(); }
inline void updateButtons() { touchButtonsUpdate(); }

#endif // TOUCH_BUTTONS_H
