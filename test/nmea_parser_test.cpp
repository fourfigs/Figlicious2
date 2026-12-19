// Host test for NMEA parser
#include "src/core/gps/nmea_parser.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using figlicious::core::NmeaFix;
using figlicious::core::NmeaParser;
using figlicious::core::NmeaStats;

std::vector<std::string> readLines(const std::string& path) {
  std::vector<std::string> lines;
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

void runTest(const std::string& name, const std::string& path,
             bool expectFix, int expectQuality, int expectSats,
             double expectLat, double expectLon,
             int expectChecksumErrors, int expectParseErrors,
             int& failed) {
  NmeaParser parser;
  NmeaFix fix;
  NmeaStats stats;
  bool anyFix = false;

  auto lines = readLines(path);
  for (const auto& l : lines) {
    if (l.empty()) continue;
    NmeaFix tmpFix;
    NmeaStats tmpStats;
    bool result = parser.feed(l, tmpFix, tmpStats);
    if (result) {
      anyFix = true;
      fix = tmpFix;
      stats = tmpStats;
    }
    stats = tmpStats;
  }

  bool pass = true;
  if (anyFix != expectFix) { std::cout << "  FAIL: fix presence mismatch\n"; pass = false; }
  if (expectFix && fix.fixQuality != expectQuality) { std::cout << "  FAIL: quality mismatch\n"; pass = false; }
  if (expectFix && fix.satellites != expectSats) { std::cout << "  FAIL: sats mismatch\n"; pass = false; }
  if (stats.checksumErrors != expectChecksumErrors) { std::cout << "  FAIL: checksum errors mismatch\n"; pass = false; }
  if (stats.parseErrors != expectParseErrors) { std::cout << "  FAIL: parse errors mismatch\n"; pass = false; }

  std::cout << "  RESULT: " << (pass ? "PASS" : "FAIL") << "\n\n";
  if (!pass) failed++;
}

int main() {
  std::string base = "firmware/test/nmea_fixtures/";
  int failed = 0;

  runTest("GT-U7 3D Fix",        base + "nmea_gt_u7_3d_fix.txt",       true,  1,  8, 48.1173, 11.51667, 0, 0, failed);
  runTest("GT-U7 No Fix",        base + "nmea_gt_u7_no_fix.txt",       false, 0,  0, 0, 0, 0, 0, failed);
  runTest("LC29 GNSS 3D Fix",    base + "nmea_lc29_gnss_3d.txt",       true,  1, 12, 48.1173, 11.51667, 0, 0, failed);
  runTest("LC29 GGA Only",       base + "nmea_lc29_gga_only.txt",      false, 1, 12, 0, 0, 0, 0, failed);
  runTest("ATGM336 Mixed",       base + "nmea_atgm336_mixed.txt",      true,  1, 10, 48.1173, 11.51668, 0, 0, failed);
  runTest("Checksum Errors",     base + "nmea_checksum_errors.txt",    false, 0,  0, 0, 0, 5, 0, failed);
  runTest("Empty File",          base + "nmea_empty.txt",              false, 0,  0, 0, 0, 0, 0, failed);

  std::cout << "=== SUMMARY: " << (failed == 0 ? "ALL PASSED" : "FAILURES: " + std::to_string(failed)) << " ===\n";
  return failed > 0 ? 1 : 0;
}
