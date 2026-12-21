idf_component_register(
  SRCS
    "main.cpp"
    "diagnostics.cpp"
    "app/radios.cpp"
    "bsp/backlight.cpp"
    "bsp/display.cpp"
    "bsp/gnss_cyd2usb.cpp"
    "bsp/gps_module.cpp"
    "bsp/ldr.cpp"
    "bsp/rgb_led.cpp"
    "bsp/sd_card.cpp"
    "bsp/touch.cpp"
    "ui/app_screen.cpp"
    "ui/smoke_screen.cpp"
    "../../src/core/gps/nmea_parser.cpp"
  INCLUDE_DIRS "." "../../src" ".."
  REQUIRES
    driver
    bt
    esp_event
    esp_netif
    esp_timer
    esp_wifi
    esp_adc
    esp_lcd
    esp_rom
    fatfs
    freertos
    nvs_flash
    sdmmc
    vfs
)

if(FIGLICIOUS_ARDUINO_COMPAT)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE
    FIGLICIOUS_ARDUINO_COMPAT=1
    FIGLICIOUS_CYD_VARIANT=2
    FIGLICIOUS_CYD_INVERT_COLORS=0
  )
  target_link_libraries(${COMPONENT_LIB} PRIVATE idf::arduino_foundation)
  target_sources(${COMPONENT_LIB} PRIVATE
    "../good_karma.cpp"
    "../wifi_fixeruppers.cpp"
  )
endif()

target_sources(${COMPONENT_LIB} PRIVATE
  "../collections_eap.cpp"
  "../good_karma.cpp"
  "../utils.cpp"
  "../touch_buttons.cpp"
  "../captive_portal.cpp"
)
