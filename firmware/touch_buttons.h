#ifndef TOUCH_BUTTONS_H
#define TOUCH_BUTTONS_H

// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Touch Button Handler (Pure ESP-IDF)
// Built on top of bsp::Touch (XPT2046 resistive touch driver)
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include <cstdint>

namespace figlicious::bsp {
class Touch;
class Display;
}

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

enum ButtonState {
    BTN_STATE_IDLE = 0,
    BTN_STATE_PRESSED,
    BTN_STATE_HELD,
    BTN_STATE_RELEASED
};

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

// Initialize touch buttons — call once with the display and touch drivers
void touchButtonsSetup(figlicious::bsp::Display& display, figlicious::bsp::Touch& touch);

// Core functions — call in loop()
void touchButtonsUpdate();
ButtonEvent touchButtonsGetEvent();

// Simple button checks — for direct polling
bool buttonPressed(ButtonID btn);
bool buttonHeld(ButtonID btn);
bool buttonReleased(ButtonID btn);
bool isBackButtonTapped();

// Compatibility aliases
inline void initButtons() { /* touchButtonsSetup called explicitly */ }
inline void updateButtons() { touchButtonsUpdate(); }

#endif // TOUCH_BUTTONS_H
