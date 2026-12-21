#ifndef GPS_H
#define GPS_H

// Figlicious2 GPS processing bridge.
//
// Drives bsp::gpsUpdate() to poll the GnssCyd2Usb receiver, translates the
// legacy GPSData into the core::GpsFix model, and feeds a core::GpsMonitor
// (and thus wardriver_) with fix / no-fix / char stats.
//
// Intended to be called periodically from the app task (currently the GNSS
// polling task in main.cpp) in place of the old Runtime::processGnss().

#pragma once

#include <cstdint>

namespace figlicious::core {
class GpsMonitor;
}  // namespace figlicious::core

namespace figlicious {

// Poll the gps_module singleton and update the given monitor.
// Returns true if GPS hardware is present and responding.
bool processGnss(core::GpsMonitor& monitor);

}  // namespace figlicious

#endif  // GPS_H
