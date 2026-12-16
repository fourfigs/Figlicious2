// Figlicious2 host Wi-Fi survey helper.
// Uses CoreWLAN so the live bridge can show real SSIDs, channels, RSSI and
// security instead of redacted system_profiler output. Runs only on macOS.

import Foundation
import CoreWLAN

func bandName(_ band: CWChannelBand?) -> String {
  guard let band = band else { return "Unknown" }
  switch band {
  case .band2GHz: return "2.4 GHz"
  case .band5GHz: return "5 GHz"
  case .band6GHz: return "6 GHz"
  default: return "Unknown"
  }
}

func widthName(_ width: CWChannelWidth?) -> String {
  guard let width = width else { return "Unknown" }
  switch width {
  case .width20MHz: return "20 MHz"
  case .width40MHz: return "40 MHz"
  case .width80MHz: return "80 MHz"
  case .width160MHz: return "160 MHz"
  default: return "Unknown"
  }
}

func securityName(_ network: CWNetwork) -> String {
  var parts: [String] = []
  if network.supportsSecurity(.none) { parts.append("Open") }
  if network.supportsSecurity(.wpaPersonal) || network.supportsSecurity(.wpaPersonalMixed) { parts.append("WPA") }
  if network.supportsSecurity(.wpa2Personal) { parts.append("WPA2") }
  if network.supportsSecurity(.wpa3Personal) { parts.append("WPA3") }
  if network.supportsSecurity(.wpa2Enterprise) { parts.append("WPA2-Enterprise") }
  if network.supportsSecurity(.wpa3Enterprise) { parts.append("WPA3-Enterprise") }
  if parts.isEmpty { parts.append("Secured") }
  return parts.joined(separator: "/")
}

func securityName(_ security: CWSecurity?) -> String {
  guard let security = security else { return "Unknown" }
  switch security {
  case .none: return "Open"
  case .wpaPersonal, .wpaPersonalMixed: return "WPA"
  case .wpa2Personal: return "WPA2"
  case .wpa3Personal: return "WPA3"
  case .wpa2Enterprise: return "WPA2-Enterprise"
  case .wpa3Enterprise: return "WPA3-Enterprise"
  default: return "Secured"
  }
}

func isoNow() -> String {
  let formatter = ISO8601DateFormatter()
  formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
  return formatter.string(from: Date())
}

let client = CWWiFiClient.shared()

func scanOnce() -> [String: Any] {
  guard let iface = client.interface() else {
    return [
      "ok": false,
      "error": "No Wi-Fi interface available",
      "scanned_at": isoNow(),
      "networks": []
    ]
  }

  let current: [String: Any] = [
    "ssid": iface.ssid() ?? "",
    "bssid": iface.bssid() ?? "",
    "rssi": iface.rssiValue(),
    "noise": iface.noiseMeasurement(),
    "channel": iface.wlanChannel()?.channelNumber ?? 0,
    "band": bandName(iface.wlanChannel()?.channelBand),
    "width": widthName(iface.wlanChannel()?.channelWidth),
    "security": securityName(iface.security()),
    "tx_rate": iface.transmitRate()
  ]

  do {
    let networks = try iface.scanForNetworks(withSSID: nil)
    var rows: [[String: Any]] = []
    for network in networks {
      var row: [String: Any] = [
        "ssid": network.ssid ?? "",
        "bssid": network.bssid ?? "",
        "rssi": network.rssiValue,
        "noise": network.noiseMeasurement,
        "channel": network.wlanChannel?.channelNumber ?? 0,
        "band": bandName(network.wlanChannel?.channelBand),
        "width": widthName(network.wlanChannel?.channelWidth),
        "security": securityName(network)
      ]
      row["hidden"] = (network.ssid ?? "").isEmpty
      rows.append(row)
    }
    rows.sort { a, b in
      let ar = a["rssi"] as? Int ?? -100
      let br = b["rssi"] as? Int ?? -100
      if ar != br { return ar > br }
      let asid = a["ssid"] as? String ?? ""
      let bsid = b["ssid"] as? String ?? ""
      return asid.localizedCaseInsensitiveCompare(bsid) == .orderedAscending
    }
    return [
      "ok": true,
      "scanned_at": isoNow(),
      "current": current,
      "networks": rows
    ]
  } catch {
    return [
      "ok": false,
      "error": String(describing: error),
      "scanned_at": isoNow(),
      "current": current,
      "networks": []
    ]
  }
}

func emit(_ payload: [String: Any]) {
  let data = try! JSONSerialization.data(withJSONObject: payload, options: [.sortedKeys])
  print(String(data: data, encoding: .utf8)!)
  fflush(stdout)
}

let arguments = CommandLine.arguments
let loop = arguments.contains("--loop")
var interval = 8.0
if let index = arguments.firstIndex(of: "--interval"), index + 1 < arguments.count {
  interval = max(1.0, Double(arguments[index + 1]) ?? 8.0)
}

if loop {
  while true {
    emit(scanOnce())
    Thread.sleep(forTimeInterval: interval)
  }
} else {
  emit(scanOnce())
}
