// NMEA 0183 parser implementation
#include "src/core/gps/nmea_parser.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace figlicious::core {

// Find the nth comma-separated field
std::string_view NmeaParser::getField(std::string_view line, std::size_t index) {
  std::size_t start = 0;
  for (std::size_t i = 0; i <= index; ++i) {
    if (i == index) {
      std::size_t end = line.find(',', start);
      if (end == std::string_view::npos) end = line.size();
      return line.substr(start, end - start);
    }
    start = line.find(',', start);
    if (start == std::string_view::npos) return {};
    ++start;
  }
  return {};
}

// Parse NMEA checksum (XOR of all chars between $ and *)
std::uint8_t NmeaParser::checksum(std::string_view line) {
  std::uint8_t cs = 0;
  for (char c : line) cs ^= static_cast<std::uint8_t>(c);
  return cs;
}

// Parse DDMM.MMMM or DDDMM.MMMM format to decimal degrees
double NmeaParser::parseDMS(std::string_view dms, char hemisphere) {
  if (dms.empty()) return 0.0;
  std::size_t dot = dms.find('.');
  if (dot == std::string_view::npos) return 0.0;
  std::size_t degEnd = (dot >= 2) ? dot - 2 : 0;
  double degrees = 0.0;
  if (degEnd > 0) {
    // Must copy to null-terminated string for strtod
    std::string degStr(dms.substr(0, degEnd));
    degrees = std::strtod(degStr.c_str(), nullptr);
  }
  std::string minStr(dms.substr(degEnd));
  double minutes = std::strtod(minStr.c_str(), nullptr);
  double result = degrees + minutes / 60.0;
  if (hemisphere == 'S' || hemisphere == 'W') result = -result;
  return result;
}

// Parse NMEA date (DDMMYY) and time (HHMMSS.ss) to SystemTime (UTC)
std::optional<SystemTime> NmeaParser::parseDateTimeUTC(std::string_view date, std::string_view time) {
  if (date.size() < 6 || time.size() < 6) return std::nullopt;
  
  unsigned day = 0, month = 0, year = 0;
  unsigned hour = 0, min = 0, sec = 0;
  
  if (!parseUint(date.substr(0, 2), day, 1, 31)) return std::nullopt;
  if (!parseUint(date.substr(2, 2), month, 1, 12)) return std::nullopt;
  if (!parseUint(date.substr(4, 2), year, 0, 99)) return std::nullopt;
  if (!parseUint(time.substr(0, 2), hour, 0, 23)) return std::nullopt;
  if (!parseUint(time.substr(2, 2), min, 0, 59)) return std::nullopt;
  if (!parseUint(time.substr(4, 2), sec, 0, 60)) return std::nullopt;  // allow leap second
  
  std::tm tm = {};
  tm.tm_year = static_cast<int>(year) + 100;  // 2000-2099
  tm.tm_mon = static_cast<int>(month) - 1;
  tm.tm_mday = static_cast<int>(day);
  tm.tm_hour = static_cast<int>(hour);
  tm.tm_min = static_cast<int>(min);
  tm.tm_sec = static_cast<int>(sec);
  tm.tm_isdst = 0;
  
  std::time_t t = std::mktime(&tm);
  if (t == -1) return std::nullopt;
  return SystemTime(std::chrono::system_clock::from_time_t(t));
}

// Bounded unsigned integer parsing
bool NmeaParser::parseUint(std::string_view s, unsigned& out, unsigned min, unsigned max) {
  if (s.empty()) return false;
  char* end = nullptr;
  unsigned long val = std::strtoul(s.data(), &end, 10);
  if (end != s.data() + s.size()) return false;
  if (val < min || val > max) return false;
  out = static_cast<unsigned>(val);
  return true;
}

// Bounded double parsing
bool NmeaParser::parseDouble(std::string_view s, double& out, double min, double max) {
  if (s.empty()) return false;
  char* end = nullptr;
  double val = std::strtod(s.data(), &end);
  if (end != s.data() + s.size()) return false;
  if (val < min || val > max) return false;
  out = val;
  return true;
}

// Bounded parsers (file-scope for use in methods)
namespace {
bool parseUint(std::string_view s, unsigned& out, unsigned min, unsigned max) {
  if (s.empty()) return false;
  char* end = nullptr;
  unsigned long val = std::strtoul(s.data(), &end, 10);
  if (end != s.data() + s.size()) return false;
  if (val < min || val > max) return false;
  out = static_cast<unsigned>(val);
  return true;
}

bool parseDouble(std::string_view s, double& out, double min, double max) {
  if (s.empty()) return false;
  char* end = nullptr;
  double val = std::strtod(s.data(), &end);
  if (end != s.data() + s.size()) return false;
  if (val < min || val > max) return false;
  out = val;
  return true;
}
} // namespace

bool NmeaParser::feed(std::string_view line, NmeaFix& outFix, NmeaStats& outStats) {
  stats_.sentencesTotal++;
  outStats = stats_;

  while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
  while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);
  if (line.empty()) {
    stats_.parseErrors++;
    return false;
  }

  std::size_t star = line.find('*');
  std::string_view sentence = line;
  std::string_view providedCs;
  if (star != std::string_view::npos) {
    sentence = line.substr(0, star);
    providedCs = line.substr(star + 1);
    if (providedCs.size() >= 2) {
      // NMEA checksum is hexadecimal
      std::string_view csHex = providedCs.substr(0, 2);
      char* end = nullptr;
      unsigned long val = std::strtoul(csHex.data(), &end, 16);
      if (end != csHex.data() + csHex.size() || val > 255) {
        stats_.checksumErrors++;
        return false;
      }
      unsigned expected = static_cast<unsigned>(val);
      // Remove leading $ before checksum calculation (NMEA checksum is XOR of chars BETWEEN $ and *)
      std::string_view forChecksum = sentence;
      if (!forChecksum.empty() && forChecksum[0] == '$') forChecksum.remove_prefix(1);
      std::uint8_t calc = checksum(forChecksum);
      if (static_cast<unsigned>(calc) != expected) {
        stats_.checksumErrors++;
        return false;
      }
    }
  }

  if (!sentence.empty() && sentence[0] == '$') sentence.remove_prefix(1);

  if (sentence.size() < 5) {
    stats_.parseErrors++;
    return false;
  }
  std::string_view talker = sentence.substr(0, 2);
  std::string_view type = sentence.substr(2, 3);  // GPGGA -> GGA starts at index 2



  if (talker != "GP" && talker != "GN") {
    return false;
  }

  // Remove talker+type+comma prefix (e.g., "GPGGA,") before parsing fields
  // sentence format: "GPGGA,123519,4807.038,N,..."
  // After removing prefix: "123519,4807.038,N,..."
  std::size_t firstComma = sentence.find(',');
  if (firstComma != std::string_view::npos) {
    sentence.remove_prefix(firstComma + 1);
  }

  bool fixUpdated = false;

  if (type == "GGA") {
    stats_.ggaCount++;
    haveGga_ = parseGGA(sentence, pendingFix_);
    if (haveGga_) {
      std::memcpy(pendingFix_.talker, talker.data(), 2);
      pendingFix_.talker[2] = 0;
    }
  } else if (type == "RMC") {
    stats_.rmcCount++;
    haveRmc_ = parseRMC(sentence, pendingFix_);
    if (haveRmc_) {
      std::memcpy(pendingFix_.talker, talker.data(), 2);
      pendingFix_.talker[2] = 0;
    }
  } else if (type == "GSA") {
    stats_.gsaCount++;
    parseGSA(sentence, pendingFix_);
  } else if (type == "GSV") {
    stats_.gsvCount++;
    parseGSV(sentence, pendingFix_);
  }

  stats_.sentencesValid++;

  if (haveGga_ && haveRmc_) {
    bool ggaValid = ggaFixQuality_ > 0;
    bool rmcValid = pendingFix_.valid;
    
    if (ggaValid && rmcValid) {
      // Merge GGA (position, quality, sats, HDOP, altitude) with RMC (time, validity, speed, course, date)
      NmeaFix merged = pendingFix_;  // Start with RMC's data (time, valid, speed, course, date)
      // Override with GGA's position and quality data
      merged.latitude = ggaLatitude_;
      merged.longitude = ggaLongitude_;
      merged.fixQuality = ggaFixQuality_;
      merged.satellites = ggaSatellites_;
      merged.hdop = ggaHdop_;
      merged.altitudeMeters = ggaAltitude_;
      // Keep RMC's time/date (already in pendingFix_.utc from parseRMC)
      outFix = merged;
      outFix.utc = pendingFix_.utc;
      fixUpdated = true;
    }
    haveGga_ = false;
    haveRmc_ = false;
  }

  outStats = stats_;
  return fixUpdated;
}

void NmeaParser::reset() {
  stats_ = NmeaStats{};
  haveGga_ = false;
  haveRmc_ = false;
  pendingFix_ = NmeaFix{};
  ggaLatitude_ = 0.0;
  ggaLongitude_ = 0.0;
  ggaFixQuality_ = 0;
  ggaSatellites_ = 0;
  ggaHdop_ = 0.0;
  ggaAltitude_ = 0.0;
  ggaUtc_ = SystemTime{};
  lastUtc_ = SystemTime{};
}

bool NmeaParser::parseGGA(std::string_view line, NmeaFix& fix) {
  std::string_view time = getField(line, 0);
  std::string_view lat = getField(line, 1);
  std::string_view ns = getField(line, 2);
  std::string_view lon = getField(line, 3);
  std::string_view ew = getField(line, 4);
  std::string_view qual = getField(line, 5);
  std::string_view sats = getField(line, 6);
  std::string_view hdop = getField(line, 7);
  std::string_view alt = getField(line, 8);

  if (time.empty() || lat.empty() || lon.empty() || qual.empty()) return false;

  unsigned q = 0;
  if (!parseUint(qual, q, 0, 8)) return false;
  fix.fixQuality = static_cast<int>(q);
  ggaFixQuality_ = static_cast<int>(q);

  if (!sats.empty()) {
    unsigned sat = 0;
    if (parseUint(sats, sat, 0, 99)) {
      fix.satellites = static_cast<int>(sat);
      ggaSatellites_ = static_cast<int>(sat);
    }
  }

  double h = 0.0;
  if (!hdop.empty() && parseDouble(hdop, h, 0.0, 99.9)) {
    fix.hdop = h;
    ggaHdop_ = h;
  }

  double a = 0.0;
  if (!alt.empty() && parseDouble(alt, a, -1000.0, 100000.0)) {
    fix.altitudeMeters = a;
    ggaAltitude_ = a;
  }

  char nsChar = ns.empty() ? 'N' : ns[0];
  char ewChar = ew.empty() ? 'E' : ew[0];
  fix.latitude = parseDMS(lat, nsChar);
  fix.longitude = parseDMS(lon, ewChar);
  ggaLatitude_ = fix.latitude;
  ggaLongitude_ = fix.longitude;

  if (time.size() >= 6) {
    unsigned h = 0, m = 0, s = 0;
    parseUint(time.substr(0, 2), h, 0, 23);
    parseUint(time.substr(2, 2), m, 0, 59);
    parseUint(time.substr(4, 2), s, 0, 60);
    fix.hour = static_cast<std::uint8_t>(h);
    fix.minute = static_cast<std::uint8_t>(m);
    fix.second = static_cast<std::uint8_t>(s);
  }
  return true;
}

bool NmeaParser::parseRMC(std::string_view line, NmeaFix& fix) {
  std::string_view time = getField(line, 0);
  std::string_view status = getField(line, 1);
  std::string_view lat = getField(line, 2);
  std::string_view ns = getField(line, 3);
  std::string_view lon = getField(line, 4);
  std::string_view ew = getField(line, 5);
  std::string_view speed = getField(line, 6);
  std::string_view course = getField(line, 7);
  std::string_view date = getField(line, 8);

  if (time.empty() || status.empty() || lat.empty() || lon.empty() || date.empty()) return false;

  fix.valid = (status[0] == 'A');

  double s = 0.0;
  if (!speed.empty() && parseDouble(speed, s, 0.0, 2000.0)) fix.speedKnots = s;

  double c = 0.0;
  if (!course.empty() && parseDouble(course, c, 0.0, 360.0)) fix.courseDegrees = c;

  char nsChar = ns.empty() ? 'N' : ns[0];
  char ewChar = ew.empty() ? 'E' : ew[0];
  fix.latitude = parseDMS(lat, nsChar);
  fix.longitude = parseDMS(lon, ewChar);

  auto utc = parseDateTimeUTC(date, time);
  if (utc) {
    fix.utc = *utc;
    unsigned y = 0, m = 0, d = 0;
    if (parseUint(date.substr(4, 2), y, 0, 99)) fix.year = 2000 + static_cast<std::uint16_t>(y);
    if (parseUint(date.substr(2, 2), m, 1, 12)) fix.month = static_cast<std::uint8_t>(m);
    if (parseUint(date.substr(0, 2), d, 1, 31)) fix.day = static_cast<std::uint8_t>(d);
  }
  return true;
}

bool NmeaParser::parseGSA(std::string_view line, NmeaFix& fix) {
  // $GPGSA,A,3,xx,xx,xx,xx,xx,xx,xx,xx,xx,xx,xx,xx,x.x,x.x,x.x*hh
  // Could parse PDOP/HDOP/VDOP and active satellite PRNs here
  (void)line; (void)fix;
  return true;
}

bool NmeaParser::parseGSV(std::string_view line, NmeaFix& fix) {
  // $GPGSV,3,1,12,xx,xx,xxx,xx,...*hh
  // Could parse satellites in view details here
  (void)line; (void)fix;
  return true;
}

} // namespace figlicious::core