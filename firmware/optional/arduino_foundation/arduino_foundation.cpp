#include "arduino_foundation.hpp"

#include "Arduino.h"
#include "esp_arduino_version.h"
#include "esp_log.h"

// The ESP-IDF BLE adapter owns the controller, even before it starts.
extern "C" bool btInUse(void) { return true; }

namespace figlicious::app {

void initializeArduino() {
  initArduino();
  ESP_LOGI("FIG2", "Arduino-ESP32 %s initialized", ESP_ARDUINO_VERSION_STR);
}

}  // namespace figlicious::app
