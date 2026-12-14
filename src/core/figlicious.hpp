// FIGlicious2 headless core umbrella header.
//
// This tree is UI-free: it contains no display, LVGL/TFT, touch, or physical
// button code. Integrators supply radio, GPS, storage, clock, logging, alert,
// and export backends. See EVIDENCE.md for the source of each feature claim.
#pragma once

#include "core/ble/ble_custom_db.hpp"
#include "core/ble/ble_radio.hpp"
#include "core/ble/ble_subsystem.hpp"
#include "core/ble/ble_types.hpp"
#include "core/ble/card_scanner.hpp"
#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/config.hpp"
#include "core/common/guard.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/common/version.hpp"
#include "core/dedup.hpp"
#include "core/drone/drone_deauth.hpp"
#include "core/drone/drone_detect.hpp"
#include "core/drone/drone_hunter.hpp"
#include "core/drone/drone_jelly.hpp"
#include "core/drone/drone_rid.hpp"
#include "core/drone/drone_types.hpp"
#include "core/drone/rf_hooks.hpp"
#include "core/export.hpp"
#include "core/gps/gps.hpp"
#include "core/signet/signet.hpp"
#include "core/wardriver.hpp"
#include "core/wifi/wifi_eapol.hpp"
#include "core/wifi/wifi_radio.hpp"
#include "core/wifi/wifi_reconnect.hpp"
#include "core/wifi/wifi_subsystem.hpp"
#include "core/wifi/wifi_types.hpp"
