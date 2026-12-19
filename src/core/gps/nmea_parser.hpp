// NMEA 0183 parser for GNSS receivers (LC29, ATGM336, GT-U7/NEO-6M).
// Platform-independent, no dynamic allocation, no stdio.
// Accepts GP and GN talkers. Parses GGA, RMC, GSA, GSV, GLL, VTG, PMTK, PQTM.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "core/common/types.hpp"

namespace figlicious::core {

enum class NmeaSentenceType : std::uint8_t {
  Unknown = 0,
  GGA,   // Fix data (time, pos, fix quality, sats, HDOP, altitude)
  RMC,   // Recommended minimum (time, status, pos, speed, course, date)
  GSA,   // DOP and active satellites
  GSV,   // Satellites in view
  GLL,   // Geographic position (legacy)
  VTG,   // Track made good and ground speed
  TXT,   // Text transmission (u-blox/status)
  PMTK,  // MediaTek proprietary (LC29 config)
  PQTM,  // Quectel proprietary (LC29/ATGM336)
};

struct NmeaFix {
  bool valid = false;           // RMC status 'A' AND GGA quality > 0
  double latitude = 0.0;        // degrees
  double longitude = 0.0;       // degrees
  double altitudeMeters = 0.0;  // from GGA
  double speedKnots = 0.0;      // from RMC
  double courseDegrees = 0.0;   // from RMC
  double hdop = 0.0;            // from GGA
  int satellites = 0;           // from GGA
  int fixQuality = 0;           // GGA: 0=invalid, 1=GPS, 2=DGPS, 4=RTK fixed, 5=RTK float
  char talker[3] = {};          // "GP" or "GN"
  std::uint16_t year = 0;
  std::uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
  SystemTime utc = SystemTime{}; // UTC from RMC date+time
};

struct NmeaStats {
  std::uint32_t sentencesTotal = 0;
  std::uint32_t sentencesValid = 0;
  std::uint32_t checksumErrors = 0;
  std::uint32_t parseErrors = 0;
  std::uint32_t ggaCount = 0, rmcCount = 0, gsaCount = 0, gsvCount = 0;
};

class NmeaParser final {
public:
  // Feed one complete NMEA line (with optional leading '$' and trailing '*XX').
  // Returns true if a merged fix was updated (GGA+RMC both present and valid).
  bool feed(std::string_view line, NmeaFix& outFix, NmeaStats& outStats);

  void reset();
  const NmeaStats& stats() const noexcept { return stats_; }

private:
  NmeaStats stats_;
  bool haveGga_ = false, haveRmc_ = false;
  NmeaFix pendingFix_;
  // Separate storage for GGA data (position, quality) to avoid RMC overwriting
  double ggaLatitude_ = 0.0;
  double ggaLongitude_ = 0.0;
  int ggaFixQuality_ = 0;
  int ggaSatellites_ = 0;
  double ggaHdop_ = 0.0;
  double ggaAltitude_ = 0.0;
  SystemTime ggaUtc_ = SystemTime{};
  SystemTime lastUtc_{};

  bool parseGGA(std::string_view, NmeaFix&);
  bool parseRMC(std::string_view, NmeaFix&);
  bool parseGSA(std::string_view, NmeaFix&);
  bool parseGSV(std::string_view, NmeaFix&);

  static std::uint8_t checksum(std::string_view);  // XOR of chars between $ and *
  static double parseDMS(std::string_view, char hemisphere);
  static std::optional<SystemTime> parseDateTimeUTC(std::string_view date, std::string_view time);
  static std::string_view getField(std::string_view, std::size_t index);
  static bool parseUint(std::string_view, unsigned& out, unsigned min, unsigned max);
  static bool parseDouble(std::string_view, double& out, double min, double max);
};

} // namespace figlicious::core