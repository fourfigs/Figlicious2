// Figlicious2 host BLE survey helper.
// Performs a short CoreBluetooth scan and prints nearby advertisements.
// Empty output is a valid result: it means no advertisements were received.

import Foundation
import CoreBluetooth

func isoNow() -> String {
  let formatter = ISO8601DateFormatter()
  formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
  return formatter.string(from: Date())
}

final class Scanner: NSObject, CBCentralManagerDelegate {
  var central: CBCentralManager!
  var devices: [String: [String: Any]] = [:]
  var stateName = "unknown"
  var authorizationName = "unknown"
  var finished = false

  override init() {
    super.init()
    central = CBCentralManager(delegate: self, queue: nil)
  }

  func centralManagerDidUpdateState(_ central: CBCentralManager) {
    stateName = String(describing: central.state)
    authorizationName = String(describing: CBManager.authorization)
    if central.state == .poweredOn {
      central.scanForPeripherals(withServices: nil, options: [
        CBCentralManagerScanOptionAllowDuplicatesKey: false
      ])
    }
  }

  func centralManager(
    _ central: CBCentralManager,
    didDiscover peripheral: CBPeripheral,
    advertisementData: [String: Any],
    rssi RSSI: NSNumber
  ) {
    let localName = advertisementData[CBAdvertisementDataLocalNameKey] as? String
    let services = (advertisementData[CBAdvertisementDataServiceUUIDsKey] as? [CBUUID])?
      .map { $0.uuidString } ?? []
    let connectable = advertisementData[CBAdvertisementDataIsConnectable] as? Bool ?? false
    var device: [String: Any] = [
      "id": peripheral.identifier.uuidString,
      "name": peripheral.name ?? localName ?? "",
      "address": peripheral.identifier.uuidString,
      "rssi": RSSI.intValue,
      "connectable": connectable,
      "services": services,
      "seen_at": isoNow()
    ]
    if let tx = advertisementData[CBAdvertisementDataTxPowerLevelKey] as? NSNumber {
      device["tx_power"] = tx.intValue
    }
    devices[peripheral.identifier.uuidString] = device
  }

  func finish() {
    if finished { return }
    finished = true
    if central.state == .poweredOn { central.stopScan() }
    let rows = devices.values.sorted { a, b in
      let ar = a["rssi"] as? Int ?? -100
      let br = b["rssi"] as? Int ?? -100
      return ar > br
    }
    let payload: [String: Any] = [
      "ok": central.state == .poweredOn,
      "scanned_at": isoNow(),
      "state": stateName,
      "authorization": authorizationName,
      "devices": rows
    ]
    let data = try! JSONSerialization.data(withJSONObject: payload, options: [.sortedKeys])
    print(String(data: data, encoding: .utf8)!)
    exit(0)
  }
}

let scanner = Scanner()
DispatchQueue.main.asyncAfter(deadline: .now() + 5.0) {
  scanner.finish()
}
RunLoop.main.run()
