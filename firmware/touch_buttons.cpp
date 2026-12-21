// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Figlicious2 Touch Button Implementation (Pure ESP-IDF)
// Built on top of bsp::Touch (XPT2046 resistive touch driver)
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

#include "touch_buttons.h"
#include "cyd_config.h"

#include "bsp/display.hpp"
#include "bsp/touch.hpp"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr const char* kTag = "TOUCH_BTN";

// Touch thresholds
constexpr uint32_t kTouchDebounceMs = 30;
constexpr uint32_t kTouchHoldThresholdMs = 600;
constexpr uint32_t kTouchRepeatMs = 150;
constexpr uint16_t kTouchPressureMin = 100;

// Touch zones — screen regions that map to logical buttons.
// Coordinates are in screen space (after touch->screen mapping).
struct TouchZone {
    ButtonID id;
    int x1, y1, x2, y2;
};

// Default touch zones for a 320x240 portrait screen.
// These can be adjusted per board variant.
static const TouchZone kTouchZones[] = {
    { BTN_UP,     0,   0,   SCREEN_WIDTH,  SCREEN_HEIGHT / 3 },
    { BTN_DOWN,   0,   SCREEN_HEIGHT * 2 / 3, SCREEN_WIDTH, SCREEN_HEIGHT },
    { BTN_SELECT, SCREEN_WIDTH / 3, SCREEN_HEIGHT / 3, SCREEN_WIDTH * 2 / 3, SCREEN_HEIGHT * 2 / 3 },
    { BTN_BACK,   0,   0,   60, 60 },
};
static constexpr int kNumTouchZones = sizeof(kTouchZones) / sizeof(kTouchZones[0]);

figlicious::bsp::Display* gDisplay = nullptr;
figlicious::bsp::Touch*   gTouch   = nullptr;

ButtonState  gButtonStates[BTN_COUNT] = {};
uint32_t     gButtonPressTime[BTN_COUNT] = {};
uint32_t     gLastUpdateTime = 0;
uint32_t     gLastRepeatTime = 0;
ButtonEvent  gCurrentEvent = {BTN_NONE, BTN_STATE_IDLE, 0, 0, 0, 0};
bool         gInitialized = false;

}  // namespace

// Raw touch access using bsp::Touch
bool getTouchPoint(uint16_t* x, uint16_t* y) {
    if (!gTouch || !gTouch->ready() || !gDisplay) return false;
    figlicious::bsp::Touch::Sample s = gTouch->read();
    if (!s.pressed) return false;
    int sx = 0, sy = 0;
    if (gTouch->mapToScreen(s, gDisplay->width(), gDisplay->height(), &sx, &sy)) {
        *x = static_cast<uint16_t>(sx);
        *y = static_cast<uint16_t>(sy);
        return true;
    }
    return false;
}

void waitForTouchRelease() {
    if (!gTouch) return;
    for (int i = 0; i < 100; ++i) {
        figlicious::bsp::Touch::Sample s = gTouch->read();
        if (!s.pressed) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void touchButtonsSetup(figlicious::bsp::Display& display, figlicious::bsp::Touch& touch) {
    gDisplay = &display;
    gTouch   = &touch;

    for (int i = 0; i < BTN_COUNT; i++) {
        gButtonStates[i] = BTN_STATE_IDLE;
        gButtonPressTime[i] = 0;
    }

    gCurrentEvent.button = BTN_NONE;
    gCurrentEvent.state = BTN_STATE_IDLE;
    gInitialized = true;

    ESP_LOGI(kTag, "Touch buttons initialized");
}

void touchButtonsUpdate() {
    if (!gInitialized) return;

    uint32_t now = esp_timer_get_time() / 1000ULL;

    // Debounce check
    if (now - gLastUpdateTime < kTouchDebounceMs) {
        return;
    }
    gLastUpdateTime = now;

    // Clear event from previous frame
    gCurrentEvent.button = BTN_NONE;
    gCurrentEvent.state = BTN_STATE_IDLE;

    // Peek at touch without consuming
    uint16_t touchX = 0, touchY = 0;
    ButtonID touchedButton = BTN_NONE;

    if (getTouchPoint(&touchX, &touchY)) {
        touchedButton = BTN_NONE;
        for (int i = 0; i < kNumTouchZones; i++) {
            if (touchX >= kTouchZones[i].x1 && touchX <= kTouchZones[i].x2 &&
                touchY >= kTouchZones[i].y1 && touchY <= kTouchZones[i].y2) {
                touchedButton = kTouchZones[i].id;
                break;
            }
        }
        gCurrentEvent.x = touchX;
        gCurrentEvent.y = touchY;
    }

    // Hardware BOOT button (GPIO0) — check via GPIO input level
    // Note: On most ESP32 boards, GPIO0 is the BOOT button (active low when pressed)
    // We check it here as a fallback input source.
    // The actual GPIO read is done by the caller via buttonPressed(BTN_BOOT)
    // if they wire it separately. Here we just track touch-zone buttons.

    // Update button states for touch-zone buttons
    for (int i = 1; i < BTN_COUNT; i++) {  // Skip BTN_NONE
        ButtonID btn = static_cast<ButtonID>(i);
        bool isPressed = (btn == touchedButton);

        switch (gButtonStates[i]) {
            case BTN_STATE_IDLE:
                if (isPressed) {
                    gButtonStates[i] = BTN_STATE_PRESSED;
                    gButtonPressTime[i] = now;
                    gCurrentEvent.button = btn;
                    gCurrentEvent.state = BTN_STATE_PRESSED;
                    gCurrentEvent.pressTime = now;
                    gCurrentEvent.holdTime = 0;
                }
                break;

            case BTN_STATE_PRESSED:
                if (isPressed) {
                    if (now - gButtonPressTime[i] > kTouchHoldThresholdMs) {
                        gButtonStates[i] = BTN_STATE_HELD;
                        gCurrentEvent.button = btn;
                        gCurrentEvent.state = BTN_STATE_HELD;
                        gCurrentEvent.holdTime = now - gButtonPressTime[i];
                    }
                } else {
                    gButtonStates[i] = BTN_STATE_RELEASED;
                    gCurrentEvent.button = btn;
                    gCurrentEvent.state = BTN_STATE_RELEASED;
                    gCurrentEvent.holdTime = now - gButtonPressTime[i];
                }
                break;

            case BTN_STATE_HELD:
                if (isPressed) {
                    if (now - gLastRepeatTime > kTouchRepeatMs) {
                        gCurrentEvent.button = btn;
                        gCurrentEvent.state = BTN_STATE_HELD;
                        gCurrentEvent.holdTime = now - gButtonPressTime[i];
                        gLastRepeatTime = now;
                    }
                } else {
                    gButtonStates[i] = BTN_STATE_RELEASED;
                    gCurrentEvent.button = btn;
                    gCurrentEvent.state = BTN_STATE_RELEASED;
                    gCurrentEvent.holdTime = now - gButtonPressTime[i];
                }
                break;

            case BTN_STATE_RELEASED:
                gButtonStates[i] = BTN_STATE_IDLE;
                break;
        }
    }
}

ButtonEvent touchButtonsGetEvent() {
    return gCurrentEvent;
}

bool buttonPressed(ButtonID btn) {
    if (btn == BTN_NONE || btn >= BTN_COUNT) return false;
    return gButtonStates[btn] == BTN_STATE_PRESSED;
}

bool buttonHeld(ButtonID btn) {
    if (btn == BTN_NONE || btn >= BTN_COUNT) return false;
    return gButtonStates[btn] == BTN_STATE_HELD;
}

bool buttonReleased(ButtonID btn) {
    if (btn == BTN_NONE || btn >= BTN_COUNT) return false;
    return gButtonStates[btn] == BTN_STATE_RELEASED;
}

bool isBackButtonTapped() {
    return buttonPressed(BTN_BACK);
}
