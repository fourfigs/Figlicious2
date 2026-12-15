#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace figlicious::app {

struct BleFields {
  std::string name{};
  bool remoteIdServiceData{false};
  bool malformed{false};
};

// Parse only the advertising fields used by production. UUID 0xFFFA is a
// signal; this function does not decode or infer an aircraft identity.
inline BleFields decodeBleFields(const std::uint8_t* bytes, std::size_t size) {
  BleFields out;
  if (bytes == nullptr && size != 0) { out.malformed = true; return out; }
  for (std::size_t i = 0; i < size;) {
    const std::uint8_t length = bytes[i];
    if (length == 0) break;
    if (length > size - i - 1) { out.malformed = true; break; }
    const auto type = bytes[i + 1];
    const auto* data = bytes + i + 2;
    const std::size_t payload = length - 1;
    if ((type == 0x08 || type == 0x09) && payload <= 31)
      out.name.assign(reinterpret_cast<const char*>(data), payload);
    if (type == 0x16 && payload >= 2 && data[0] == 0xfa && data[1] == 0xff)
      out.remoteIdServiceData = true;
    i += length + 1;
  }
  return out;
}
}  // namespace figlicious::app
