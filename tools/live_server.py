#!/usr/bin/env python3
"""Figlicious2 live telemetry bridge.

Serves the static WebUI and a small localhost JSON API backed by real host
telemetry:

* Wi-Fi networks from CoreWLAN (SSID, RSSI, channel, band, security)
* Bluetooth devices known to the host (address, name, connected state)
* Battery, host storage, host identity and session counters
* Browser geolocation posted back by the WebUI for map/track data

The bridge never invents survey values. If a source is unavailable the API
reports that explicitly and the WebUI shows an unavailable/stale state.

Usage:
    python3 tools/live_server.py --port 8765

Then open http://127.0.0.1:8765/
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import urllib.parse
from collections import deque
from datetime import datetime, timezone
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ROOT = Path(__file__).resolve().parents[1]
WEB_DIR = ROOT / "web"
LIVE_DIR = ROOT / ".live"
SESSIONS_DIR = LIVE_DIR / "sessions"
MAPS_DIR = ROOT / "maps"
CSV_HEADER = [
    "timestamp",
    "ssid",
    "bssid",
    "rssi",
    "channel",
    "band",
    "width",
    "security",
    "hidden",
    "latitude",
    "longitude",
    "accuracy_m",
]


def now_iso() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except OSError:
        return ""


def run_command(cmd: List[str], timeout: float = 15.0) -> Tuple[int, str, str]:
    try:
        proc = subprocess.run(
            cmd,
            cwd=str(ROOT),
            capture_output=True,
            text=True,
            timeout=timeout,
        )
        return proc.returncode, proc.stdout, proc.stderr
    except (OSError, subprocess.TimeoutExpired) as exc:
        return 1, "", str(exc)


def sysctl(name: str) -> Optional[str]:
    rc, out, _ = run_command(["sysctl", "-n", name], timeout=5)
    if rc == 0:
        return out.strip()
    return None


def parse_battery() -> Dict[str, Any]:
    rc, out, _ = run_command(["pmset", "-g", "batt"], timeout=5)
    result: Dict[str, Any] = {
        "present": False,
        "percent": None,
        "charging": None,
        "remaining_min": None,
        "state": "unknown",
        "source": "pmset",
    }
    if rc != 0 or not out:
        return result
    match = re.search(r"(\d+)%;\s*([^;]+);", out)
    if not match:
        return result
    result["present"] = True
    result["percent"] = int(match.group(1))
    state = match.group(2).strip().lower()
    result["state"] = state
    result["charging"] = state in ("charging", "charged", "finishing charge", "ac attached")
    remaining = re.search(r"(\d+):(\d+)\s+remaining", out)
    if remaining:
        result["remaining_min"] = int(remaining.group(1)) * 60 + int(remaining.group(2))
    return result


def parse_storage() -> Dict[str, Any]:
    try:
        usage = shutil.disk_usage("/")
        percent = round((usage.used / usage.total) * 100, 1) if usage.total else 0
        return {
            "available": True,
            "path": "/",
            "total_bytes": usage.total,
            "used_bytes": usage.used,
            "free_bytes": usage.free,
            "percent": percent,
            "source": "host-volume",
        }
    except OSError as exc:
        return {
            "available": False,
            "path": "/",
            "error": str(exc),
            "source": "host-volume",
        }


def parse_network() -> Dict[str, Any]:
    ipv4 = ""
    rc, out, _ = run_command(["ifconfig", "en0"], timeout=5)
    if rc == 0:
        match = re.search(r"\n\s*inet\s+(\d+\.\d+\.\d+\.\d+)", out)
        if match:
            ipv4 = match.group(1)
    if not ipv4:
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.settimeout(0.5)
            sock.connect(("8.8.8.8", 80))
            ipv4 = sock.getsockname()[0]
            sock.close()
        except OSError:
            ipv4 = ""
    return {
        "interface": "en0",
        "ipv4": ipv4,
        "connected": bool(ipv4),
        "source": "host",
    }


def parse_host() -> Dict[str, Any]:
    boot = sysctl("kern.boottime") or ""
    boot_match = re.search(r"sec\s*=\s*(\d+)", boot)
    mem = sysctl("hw.memsize")
    try:
        memory_total = int(mem) if mem else None
    except ValueError:
        memory_total = None
    return {
        "hostname": socket.gethostname(),
        "os": f"{platform.system()} {platform.release()}",
        "arch": platform.machine(),
        "cpu_count": os.cpu_count(),
        "memory_total_bytes": memory_total,
        "boot_time": int(boot_match.group(1)) if boot_match else None,
        "python": platform.python_version(),
    }


def parse_bluetooth(text: str) -> Dict[str, Any]:
    devices: List[Dict[str, Any]] = []
    section: Optional[str] = None
    current: Optional[Dict[str, Any]] = None

    def flush() -> None:
        nonlocal current
        if current and current.get("address"):
            devices.append(current)
        current = None

    for raw_line in text.splitlines():
        line = raw_line.rstrip()
        stripped = line.strip()
        if stripped in ("Connected:", "Not Connected:"):
            flush()
            section = "connected" if stripped == "Connected:" else "known"
            continue
        if section is None:
            continue
        indent = len(line) - len(line.lstrip(" "))
        if indent == 10 and stripped.endswith(":") and not stripped.startswith("Address:"):
            flush()
            current = {
                "name": stripped[:-1].strip(),
                "address": "",
                "connected": section == "connected",
                "minor_type": "",
                "rssi": None,
                "source": "host-known",
            }
            continue
        if current is None:
            continue
        if stripped.startswith("Address:"):
            current["address"] = stripped.split(":", 1)[1].strip()
        elif stripped.startswith("Minor Type:"):
            current["minor_type"] = stripped.split(":", 1)[1].strip()
    flush()

    seen = set()
    unique: List[Dict[str, Any]] = []
    for device in devices:
        key = device["address"].upper()
        if not key or key in seen:
            continue
        seen.add(key)
        unique.append(device)
    unique.sort(key=lambda d: (not d["connected"], d["name"].lower()))
    return {
        "available": True,
        "source": "system_profiler-known",
        "state": "known-devices",
        "scanned_at": now_iso(),
        "devices": unique,
        "note": "Host-known Bluetooth devices. CoreBluetooth advertisement scanning is unavailable in this CLI context.",
    }


def parse_system_wifi() -> Dict[str, Any]:
    """Fallback Wi-Fi source. SSIDs may be redacted by macOS."""
    rc, out, _ = run_command(["system_profiler", "SPAirPortDataType"], timeout=20)
    if rc != 0 or not out:
        return {"ok": False, "error": "system_profiler unavailable", "networks": [], "scanned_at": now_iso()}

    networks: List[Dict[str, Any]] = []
    current: Dict[str, Any] = {}
    in_current = False
    in_other = False
    pending_name: Optional[str] = None

    for raw_line in out.splitlines():
        line = raw_line.strip()
        if line == "Current Network Information:":
            in_current = True
            in_other = False
            continue
        if line == "Other Local Wi-Fi Networks:":
            in_current = False
            in_other = True
            continue
        if line.endswith(":") and in_other and not line.startswith(("PHY Mode", "Channel", "Network Type", "Security", "Signal")):
            if pending_name is not None:
                networks.append(current)
            pending_name = line[:-1].strip()
            current = {
                "ssid": "" if pending_name in ("<redacted>", "") else pending_name,
                "bssid": "",
                "rssi": None,
                "noise": None,
                "channel": 0,
                "band": "Unknown",
                "width": "Unknown",
                "security": "",
                "hidden": pending_name in ("<redacted>", ""),
            }
            continue
        if line.startswith("Channel:"):
            match = re.search(r"(\d+)", line)
            if match:
                current["channel"] = int(match.group(1))
            if "2GHz" in line:
                current["band"] = "2.4 GHz"
            elif "5GHz" in line:
                current["band"] = "5 GHz"
            elif "6GHz" in line:
                current["band"] = "6 GHz"
            width = re.search(r"(\d+MHz)", line)
            if width:
                current["width"] = width.group(1)
        elif line.startswith("Security:"):
            security = line.split(":", 1)[1].strip()
            current["security"] = security
            current["open"] = security.lower() == "none"
        elif line.startswith("Signal / Noise:"):
            match = re.search(r"(-?\d+)\s*dBm\s*/\s*(-?\d+)", line)
            if match:
                current["rssi"] = int(match.group(1))
                current["noise"] = int(match.group(2))
    if pending_name is not None:
        networks.append(current)

    for index, network in enumerate(networks):
        if not network.get("ssid"):
            network["ssid"] = f"Hidden network {index + 1}"
            network["hidden"] = True

    return {
        "ok": True,
        "scanned_at": now_iso(),
        "current": {},
        "networks": networks,
        "source": "system_profiler",
        "warning": "macOS redacted SSIDs; CoreWLAN scanner was unavailable.",
    }


class BridgeState:
    def __init__(self) -> None:
        self._lock = threading.RLock()
        self._stop = threading.Event()
        self._threads: List[threading.Thread] = []
        self.started_monotonic = time.monotonic()
        self.started_epoch = time.time()
        self.session_id = datetime.now().strftime("live_%Y%m%d_%H%M%S")
        self.csv_name = f"session_{self.session_id}.csv"
        self.csv_path = SESSIONS_DIR / self.csv_name
        self.track_path = SESSIONS_DIR / f"track_{self.session_id}.csv"
        self._csv_file = None
        self._csv_writer = None
        self.wifi: Dict[str, Any] = {
            "ok": False,
            "scanned_at": None,
            "current": {},
            "networks": [],
            "source": "starting",
        }
        self.ble: Dict[str, Any] = {
            "available": True,
            "scanned_at": None,
            "state": "starting",
            "devices": [],
            "source": "starting",
        }
        self.battery = parse_battery()
        self.storage = parse_storage()
        self.network = parse_network()
        self.host = parse_host()
        self.latest_geo: Optional[Dict[str, Any]] = None
        self._geo_received = 0.0
        self.logs: deque = deque(maxlen=500)
        self._seen_wifi: Dict[str, Dict[str, Any]] = {}
        self._last_written: Dict[str, Tuple[int, float]] = {}
        self._observations = 0
        self._last_wifi_count = None
        self._last_wifi_log = 0.0
        self._last_ble_log = 0.0
        self._last_battery_state = None
        self._wifi_proc: Optional[subprocess.Popen] = None

    # -- lifecycle ---------------------------------------------------------

    def start(self) -> None:
        SESSIONS_DIR.mkdir(parents=True, exist_ok=True)
        self._csv_file = self.csv_path.open("a", newline="", encoding="utf-8")
        self._csv_writer = csv.writer(self._csv_file)
        if self.csv_path.stat().st_size == 0:
            self._csv_writer.writerow(CSV_HEADER)
            self._csv_file.flush()
        self.log("info", f"bridge started; session {self.session_id}")
        self.log("info", f"host {self.host.get('hostname')} / {self.host.get('os')}")
        self._spawn(self._wifi_loop, "wifi")
        self._spawn(self._ble_loop, "ble")
        self._spawn(self._system_loop, "system")
        self._save_session()

    def stop(self) -> None:
        self._stop.set()
        proc = self._wifi_proc
        if proc and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.kill()
        for thread in self._threads:
            thread.join(timeout=2)
        self._save_session(ended=True)
        if self._csv_file:
            try:
                self._csv_file.flush()
                self._csv_file.close()
            except OSError:
                pass
        self.log("info", "bridge stopped")

    def _spawn(self, target, name: str) -> None:
        thread = threading.Thread(target=target, name=f"figlicious-{name}", daemon=True)
        thread.start()
        self._threads.append(thread)

    # -- logging -----------------------------------------------------------

    def log(self, level: str, message: str) -> None:
        entry = {"t": now_iso(), "level": level, "msg": message}
        with self._lock:
            self.logs.append(entry)
        try:
            print(f"[{entry['t']}] {level.upper():5s} {message}", flush=True)
        except OSError:
            pass

    # -- Wi-Fi -------------------------------------------------------------

    def _wifi_loop(self) -> None:
        swift = shutil.which("swift")
        script = ROOT / "tools" / "wifi_scan.swift"
        if swift and script.exists():
            self._wifi_stream([swift, str(script), "--loop", "8"])
        else:
            self.log("warn", "Swift/CoreWLAN scanner unavailable; using system_profiler fallback")
            self._wifi_fallback()

    def _wifi_stream(self, cmd: List[str]) -> None:
        while not self._stop.is_set():
            try:
                proc = subprocess.Popen(
                    cmd,
                    cwd=str(ROOT),
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    text=True,
                    bufsize=1,
                )
                self._wifi_proc = proc
            except OSError as exc:
                self.log("error", f"Wi-Fi scanner failed to start: {exc}")
                self._stop.wait(5)
                continue

            self.log("info", "CoreWLAN scanner started")

            def drain_stderr(stream) -> None:
                for line in stream:
                    text = line.strip()
                    if text:
                        self.log("warn", f"wifi scanner: {text[:300]}")

            stderr_thread = threading.Thread(target=drain_stderr, args=(proc.stderr,), daemon=True)
            stderr_thread.start()

            for line in proc.stdout:
                if self._stop.is_set():
                    break
                text = line.strip()
                if not text.startswith("{"):
                    continue
                try:
                    payload = json.loads(text)
                except json.JSONDecodeError:
                    continue
                self._update_wifi(payload)
            proc.wait()
            stderr_thread.join(timeout=1)
            if self._stop.is_set():
                return
            self.log("warn", "CoreWLAN scanner exited; restarting in 5s")
            self._stop.wait(5)

    def _wifi_fallback(self) -> None:
        while not self._stop.is_set():
            self._update_wifi(parse_system_wifi())
            self._stop.wait(15)

    def _update_wifi(self, payload: Dict[str, Any]) -> None:
        with self._lock:
            self.wifi = payload
            if not payload.get("ok"):
                error = payload.get("error") or "scan failed"
                if time.time() - self._last_wifi_log > 10:
                    self.log("warn", f"Wi-Fi scan unavailable: {error}")
                    self._last_wifi_log = time.time()
                return
            networks = payload.get("networks") or []
            count = len(networks)
            if count != self._last_wifi_count or time.time() - self._last_wifi_log > 60:
                self.log("info", f"Wi-Fi scan: {count} network{'s' if count != 1 else ''} observed")
                self._last_wifi_count = count
                self._last_wifi_log = time.time()
            current = payload.get("current") or {}
            self.network = {
                **self.network,
                "connected": bool(current.get("ssid")) or bool(self.network.get("ipv4")),
                "ssid": current.get("ssid") or "",
                "bssid": current.get("bssid") or "",
                "rssi": current.get("rssi"),
                "noise": current.get("noise"),
                "channel": current.get("channel"),
                "band": current.get("band"),
                "width": current.get("width"),
                "security": current.get("security"),
                "tx_rate": current.get("tx_rate"),
            }
            for index, network in enumerate(networks):
                ssid = network.get("ssid") or f"Hidden {network.get('channel', index + 1)}"
                key = "|".join(
                    [
                        ssid,
                        str(network.get("channel") or ""),
                        network.get("bssid") or "",
                    ]
                )
                record = self._seen_wifi.get(key)
                if not record:
                    record = {
                        "ssid": ssid,
                        "bssid": network.get("bssid") or "",
                        "channel": network.get("channel"),
                        "band": network.get("band"),
                        "security": network.get("security"),
                        "first_seen": now_iso(),
                        "last_seen": now_iso(),
                        "rssi": network.get("rssi"),
                    }
                    self._seen_wifi[key] = record
                    self.log("info", f"discovered Wi-Fi {ssid} on {record.get('band')} ch {record.get('channel')}")
                else:
                    record["last_seen"] = now_iso()
                    record["rssi"] = network.get("rssi")
                self._write_csv_row(key, network, ssid)

    def _write_csv_row(self, key: str, network: Dict[str, Any], ssid: str) -> None:
        if not self._csv_writer:
            return
        rssi = network.get("rssi")
        try:
            rssi_value = int(rssi) if rssi is not None else None
        except (TypeError, ValueError):
            rssi_value = None
        previous = self._last_written.get(key)
        now = time.time()
        should_write = previous is None
        if previous and rssi_value is not None:
            should_write = should_write or abs(rssi_value - previous[0]) >= 5 or now - previous[1] >= 60
        if not should_write:
            return
        geo = self.latest_geo if time.monotonic() - self._geo_received <= 15 else {}
        self._csv_writer.writerow(
            [
                now_iso(),
                ssid,
                network.get("bssid") or "",
                rssi_value if rssi_value is not None else "",
                network.get("channel") or "",
                network.get("band") or "",
                network.get("width") or "",
                network.get("security") or "",
                "yes" if network.get("hidden") else "no",
                geo.get("lat", ""),
                geo.get("lon", ""),
                geo.get("accuracy", ""),
            ]
        )
        self._csv_file.flush()
        self._observations += 1
        if rssi_value is not None:
            self._last_written[key] = (rssi_value, now)
        else:
            self._last_written[key] = (-999, now)

    # -- Bluetooth ---------------------------------------------------------

    def _ble_loop(self) -> None:
        while not self._stop.is_set():
            rc, out, err = run_command(["system_profiler", "SPBluetoothDataType"], timeout=25)
            if rc == 0 and out:
                payload = parse_bluetooth(out)
                with self._lock:
                    previous = {d.get("address") for d in self.ble.get("devices", [])}
                    self.ble = payload
                    current = {d.get("address") for d in payload.get("devices", [])}
                    if previous != current or time.time() - self._last_ble_log > 120:
                        self.log("info", f"Bluetooth: {len(current)} host-known device{'s' if len(current) != 1 else ''}")
                        self._last_ble_log = time.time()
            else:
                if time.time() - self._last_ble_log > 30:
                    self.log("warn", f"Bluetooth query failed: {err.strip()[:200] or 'unknown error'}")
                    self._last_ble_log = time.time()
            self._stop.wait(30)

    # -- system ------------------------------------------------------------

    def _system_loop(self) -> None:
        while not self._stop.is_set():
            battery = parse_battery()
            storage = parse_storage()
            network = parse_network()
            with self._lock:
                self.battery = battery
                self.storage = storage
                self.network = {**self.network, **network}
                state = (battery.get("percent"), battery.get("charging"), battery.get("state"))
                if state != self._last_battery_state:
                    self.log(
                        "info",
                        f"battery {battery.get('percent')}% ({battery.get('state')})",
                    )
                    self._last_battery_state = state
                if storage.get("available"):
                    percent = storage.get("percent") or 0
                    if percent >= 90:
                        self.log("warn", f"host storage {percent}% used")
            self._save_session()
            self._stop.wait(5)

    # -- session -----------------------------------------------------------

    def _save_session(self, ended: bool = False) -> None:
        with self._lock:
            csv_size = 0
            try:
                csv_size = self.csv_path.stat().st_size
            except OSError:
                pass
            data = {
                "id": self.session_id,
                "started_at": datetime.fromtimestamp(self.started_epoch, timezone.utc).isoformat(
                    timespec="seconds"
                ),
                "ended_at": now_iso() if ended else None,
                "csv_name": self.csv_name,
                "csv_bytes": csv_size,
                "wifi_count": len(self._seen_wifi),
                "ble_count": len(self.ble.get("devices", [])),
                "observations": self._observations,
                "host": self.host,
                "source": "figlicious2-live-bridge",
            }
            SESSIONS_DIR.mkdir(parents=True, exist_ok=True)
            try:
                (SESSIONS_DIR / f"{self.session_id}.json").write_text(
                    json.dumps(data, indent=2), encoding="utf-8"
                )
            except OSError:
                pass

    def session_info(self) -> Dict[str, Any]:
        with self._lock:
            csv_size = 0
            try:
                csv_size = self.csv_path.stat().st_size
            except OSError:
                pass
            return {
                "id": self.session_id,
                "started_at": datetime.fromtimestamp(self.started_epoch, timezone.utc).isoformat(
                    timespec="seconds"
                ),
                "elapsed_s": int(time.time() - self.started_epoch),
                "csv_name": self.csv_name,
                "csv_bytes": csv_size,
                "wifi_count": len(self._seen_wifi),
                "ble_count": len(self.ble.get("devices", [])),
                "observations": self._observations,
                "recording": True,
            }

    def sessions(self) -> List[Dict[str, Any]]:
        items: List[Dict[str, Any]] = []
        for path in sorted(SESSIONS_DIR.glob("*.json"), reverse=True):
            try:
                data = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, json.JSONDecodeError):
                continue
            data["current"] = data.get("id") == self.session_id
            data["csv_exists"] = (SESSIONS_DIR / data.get("csv_name", "")).exists()
            items.append(data)
        return items[:30]

    def survey(self, session_id: str) -> Optional[Dict[str, Any]]:
        """Read one locally recorded survey without inferring missing fixes."""
        if not re.fullmatch(r"live_[0-9]{8}_[0-9]{6}", session_id):
            return None
        csv_path = SESSIONS_DIR / f"session_{session_id}.csv"
        track_path = SESSIONS_DIR / f"track_{session_id}.csv"
        if not csv_path.is_file():
            return None
        if session_id == self.session_id:
            with self._lock:
                if self._csv_file:
                    self._csv_file.flush()

        def coordinate(row: Dict[str, str]) -> Optional[List[float]]:
            try:
                lat = float(row["latitude"])
                lon = float(row["longitude"])
            except (KeyError, ValueError, TypeError):
                return None
            if not (-90 <= lat <= 90 and -180 <= lon <= 180):
                return None
            return [lon, lat]

        observations = []
        with csv_path.open(newline="", encoding="utf-8") as stream:
            for row in csv.DictReader(stream):
                observations.append({
                    "timestamp": row.get("timestamp"), "type": "wifi",
                    "name": row.get("ssid"), "address": row.get("bssid"),
                    "rssi": row.get("rssi"), "channel": row.get("channel"),
                    "security": row.get("security"), "coordinates": coordinate(row),
                })
        track = []
        if track_path.is_file():
            with track_path.open(newline="", encoding="utf-8") as stream:
                for row in csv.DictReader(stream):
                    point = coordinate(row)
                    if point is not None:
                        track.append({"timestamp": row.get("timestamp"),
                                      "coordinates": point})
        return {"id": session_id, "track": track, "observations": observations}

    # -- geolocation ------------------------------------------------------

    def set_location(self, payload: Dict[str, Any]) -> None:
        try:
            lat = float(payload["lat"])
            lon = float(payload["lon"])
        except (KeyError, TypeError, ValueError):
            return
        if not (-90 <= lat <= 90 and -180 <= lon <= 180):
            return
        accuracy = payload.get("accuracy")
        try:
            accuracy_value = float(accuracy) if accuracy is not None else None
        except (TypeError, ValueError):
            accuracy_value = None
        with self._lock:
            self._geo_received = time.monotonic()
            self.latest_geo = {
                "lat": lat,
                "lon": lon,
                "accuracy": accuracy_value,
                "altitude": payload.get("altitude"),
                "heading": payload.get("heading"),
                "speed": payload.get("speed"),
                "timestamp": payload.get("timestamp") or now_iso(),
            }
            # A location is recorded once, at reception. Never backfill a later
            # fix onto observations collected while the receiver had no fix.
            with self.track_path.open("a", newline="", encoding="utf-8") as stream:
                writer = csv.writer(stream)
                if stream.tell() == 0:
                    writer.writerow(["timestamp", "latitude", "longitude", "accuracy_m"])
                writer.writerow([self.latest_geo["timestamp"], lat, lon,
                                 accuracy_value if accuracy_value is not None else ""])

    # -- snapshot ----------------------------------------------------------

    def snapshot(self) -> Dict[str, Any]:
        with self._lock:
            network = dict(self.network)
            network["source"] = "corewlan"
            return {
                "schema": 1,
                "generated_at": now_iso(),
                "server_time": time.time(),
                "source": {
                    "kind": "host-bridge",
                    "name": "Figlicious2 Live Bridge",
                    "version": "1.0.0",
                    "uptime_s": int(time.monotonic() - self.started_monotonic),
                    "warning": "Host telemetry, not device firmware telemetry.",
                },
                "host": self.host,
                "network": network,
                "wifi": self.wifi,
                "ble": self.ble,
                "battery": self.battery,
                "storage": self.storage,
                "gnss": {
                    "available": False,
                    "reason": "No GNSS receiver on the bridge host. Allow browser location for a live fix.",
                    "satellites": None,
                    "hdop": None,
                },
                "location": self.latest_geo,
                "session": self.session_info(),
                "logs": list(self.logs)[-160:],
            }


BRIDGE: Optional[BridgeState] = None


class Handler(SimpleHTTPRequestHandler):
    server_version = "FigliciousLive/1.0"

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(WEB_DIR), **kwargs)

    def log_message(self, format: str, *args) -> None:  # noqa: A003
        if args and str(args[0]).startswith("GET /api/"):
            return
        super().log_message(format, *args)

    def _json(self, payload: Any, status: int = 200) -> None:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _file(self, path: Path, download_name: Optional[str] = None) -> None:
        if not path.exists() or not path.is_file():
            self.send_error(404, "Not found")
            return
        data = path.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", "text/csv; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        if download_name:
            self.send_header("Content-Disposition", f'attachment; filename="{download_name}"')
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self) -> None:  # noqa: N802
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        bridge = BRIDGE
        if bridge is None:
            self.send_error(503, "Bridge not ready")
            return
        if path == "/api/health":
            self._json({"ok": True, "session": bridge.session_id})
            return
        if path == "/api/telemetry":
            self._json(bridge.snapshot())
            return
        if path == "/api/sessions":
            self._json({"sessions": bridge.sessions()})
            return
        if path.startswith("/api/surveys/"):
            survey_id = path.removeprefix("/api/surveys/")
            survey = bridge.survey(survey_id)
            if survey is None:
                self.send_error(404, "Survey not found")
            else:
                self._json(survey)
            return
        if path == "/api/maps":
            names = sorted(p.name for p in MAPS_DIR.glob("*.pmtiles") if p.is_file())
            self._json({"regions": names})
            return
        if path.startswith("/maps/"):
            name = path.removeprefix("/maps/")
            if not re.fullmatch(r"[A-Za-z0-9_-]+\.pmtiles", name):
                self.send_error(400, "Invalid map name")
                return
            archive = MAPS_DIR / name
            if not archive.is_file():
                self.send_error(404, "Map not installed")
                return
            size = archive.stat().st_size
            requested = self.headers.get("Range", "")
            if not re.fullmatch(r"bytes=\d+-\d*", requested):
                self.send_error(416, "Byte range required")
                return
            first, last = requested[6:].split("-", 1)
            start = int(first)
            end = min(size - 1, int(last) if last else size - 1)
            if start >= size or end < start:
                self.send_error(416, "Invalid byte range")
                return
            self.send_response(206)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Accept-Ranges", "bytes")
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
            self.send_header("Content-Length", str(end - start + 1))
            self.send_header("Cache-Control", "private, max-age=3600")
            self.end_headers()
            with archive.open("rb") as stream:
                stream.seek(start)
                remaining = end - start + 1
                while remaining:
                    chunk = stream.read(min(65536, remaining))
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    remaining -= len(chunk)
            return
        if path == "/api/session.csv":
            self._file(bridge.csv_path, bridge.csv_name)
            return
        if path.startswith("/api/sessions/") and path.endswith(".csv"):
            name = Path(path).name
            if not re.fullmatch(r"[A-Za-z0-9._-]+\.csv", name):
                self.send_error(400, "Bad session name")
                return
            self._file(SESSIONS_DIR / name, name)
            return
        if path == "/":
            self.path = "/index.html"
        super().do_GET()

    def do_POST(self) -> None:  # noqa: N802
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path != "/api/location":
            self.send_error(404, "Not found")
            return
        length = int(self.headers.get("Content-Length", "0") or 0)
        if length <= 0 or length > 8192:
            self.send_error(400, "Bad request")
            return
        try:
            payload = json.loads(self.rfile.read(length).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            self.send_error(400, "Invalid JSON")
            return
        if BRIDGE is None:
            self.send_error(503, "Bridge not ready")
            return
        BRIDGE.set_location(payload)
        self._json({"ok": True})


def main() -> int:
    global BRIDGE
    parser = argparse.ArgumentParser(description="Figlicious2 live telemetry bridge")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()

    if not WEB_DIR.exists():
        print(f"WebUI directory not found: {WEB_DIR}", file=sys.stderr)
        return 1

    BRIDGE = BridgeState()
    BRIDGE.start()

    try:
        server = ThreadingHTTPServer((args.host, args.port), Handler)
    except OSError as exc:
        print(f"Could not bind {args.host}:{args.port}: {exc}", file=sys.stderr)
        BRIDGE.stop()
        return 1
    server.daemon_threads = True

    url = f"http://{args.host}:{args.port}/"
    print("")
    print("Figlicious2 live bridge")
    print(f"  WebUI:    {url}")
    print(f"  API:      {url}api/telemetry")
    print(f"  Session:  {BRIDGE.csv_path}")
    print("  Press Ctrl+C to stop.")
    print("")

    if not args.no_browser:
        pass  # The desktop app/browser is opened by the caller.

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping...")
    finally:
        server.shutdown()
        server.server_close()
        BRIDGE.stop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
