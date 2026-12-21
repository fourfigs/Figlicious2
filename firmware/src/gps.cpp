// Figlicious2 GPS processing bridge.
//
// Polls bsp::gpsModuleUpdate() to read the GNSS receiver, translates
// bsp::GPSData into core::GpsFix, and updates a core::GpsMonitor so that
// wardriver_ (and the UI snapshot) stay in sync with live GPS state.

#include "gps.h"

#include "bsp/gps_module.hpp"
#include "core/gps/gps.hpp"

namespace figlicious {

bool processGnss(core::GpsMonitor& monitor) {
    if (!bsp::gpsInitSilent()) {
        // No GPS hardware detected / not responding.
        monitor.onNoFix(core::GpsNoFixEvent{
            core::GpsNoFixReason::NoReceiver,
            core::SystemTime{},
            "gps module not responding",
        });
        return false;
    }

    // Run one poll cycle against the gps_module singleton.
    bsp::gpsUpdate();

    const auto data = bsp::gpsGetData();
    const auto status = bsp::gpsGetStatus();

    core::GpsFix fix{};
    fix.valid = data.valid;
    fix.latitude = data.latitude;
    fix.longitude = data.longitude;
    fix.altitudeMeters = data.altitude;
    fix.quality.hdop = static_cast<float>(data.hdop);
    fix.quality.satellites = data.satellites;
    fix.quality.valid = data.valid;
    fix.quality.hdop = static_cast<float>(data.hdop);

    switch (status) {
        case bsp::GPS_FIX_3D:
            fix.type = core::GpsFixType::ThreeD;
            break;
        case bsp::GPS_FIX_2D:
            fix.type = core::GpsFixType::TwoD;
            break;
        case bsp::GPS_SEARCHING:
        default:
            fix.type = core::GpsFixType::None;
            break;
    }

    if (fix.valid && fix.hasCoordinates()) {
        monitor.onFix(fix);
    } else {
        monitor.onNoFix(core::GpsNoFixEvent{
            core::GpsNoFixReason::WaitingForSatellites,
            core::SystemTime{},
            "no valid fix",
        });
    }

    return true;
}

}  // namespace figlicious
