#ifndef GPS_MODULE_H
#define GPS_MODULE_H

// Figlicious2 GPS Module
// Wraps the ESP-IDF GnssCyd2Usb / NmeaParser infrastructure with the
// legacy gps_module.h API for backward compatibility.
// Hardware: GNSS receiver via UART (CYD2USB HaleHound wiring: GPIO1 RX)
// Created: 2026-02-19

#pragma once

#include <cstdint>
#include <string>

#include "core/gps/nmea_parser.hpp"
#include "bsp/gnss_cyd2usb.hpp"

namespace figlicious::bsp {

// GPS status enum (matches legacy API)
enum GPSStatus {
    GPS_NO_MODULE,      // GPS not detected / not responding
    GPS_SEARCHING,      // GPS active but no fix yet
    GPS_FIX_2D,         // 2D fix (lat/lng only, no altitude)
    GPS_FIX_3D          // 3D fix (full position with altitude)
};

// GPS data structure (matches legacy API)
struct GPSData {
    bool valid = false;             // GPS has fix
    double latitude = 0.0;          // Decimal degrees
    double longitude = 0.0;         // Decimal degrees
    double altitude = 0.0;          // Meters
    double speed = 0.0;             // km/h
    double course = 0.0;            // Degrees (0-360)
    int satellites = 0;             // Number of satellites
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    uint32_t age = 0;               // Age of last fix in ms
    double hdop = 0.0;              // Horizontal dilution of precision
};

// Initialize GPS module - call once at startup
bool gpsSetup();

// Headless init — same init as gpsSetup() but draws NOTHING.
// Returns true if GPS found, false if no module detected.
bool gpsInitSilent();

// Update GPS data from serial (call frequently)
void gpsUpdate();

// Check if GPS has valid fix
bool gpsHasFix();

// Get current GPS data
GPSData gpsGetData();

// Get formatted location string for logging
// Format: "lat,lon" with 6 decimal places
std::string gpsGetLocationString();

// Get formatted timestamp from GPS
// Format: "YYYY-MM-DD HH:MM:SS"
std::string gpsGetTimestamp();

// Check if GPS data is fresh (within timeout)
bool gpsIsFresh();

// Get GPS status (NO_MODULE, SEARCHING, FIX_2D, FIX_3D)
GPSStatus gpsGetStatus();

// Get number of satellites in view
uint8_t gpsGetSatellites();

// Stop GPS (release UART)
void gpsStop();

}  // namespace figlicious::bsp

#endif // GPS_MODULE_H