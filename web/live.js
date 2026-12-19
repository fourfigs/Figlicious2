/* Figlicious2 live telemetry client.
 *
 * Polls the localhost bridge, merges browser geolocation, and exposes a
 * snapshot to app.js. No sample values are generated here. When the bridge is
 * offline or stale the snapshot says so, and app.js renders an unavailable
 * state instead of pretending the data is live.
 */
(function () {
  'use strict';

  var POLL_MS = 2000;
  var STALE_MS = 12000;
  var OFFLINE_MS = 30000;
  var GEO_STALE_MS = 15000;
  var MAX_TRACK = 600;
  var MAX_HISTORY = 12;
  var MAX_ACTIVITY = 24;
  var TRACK_MIN_MOVE_M = 3;
  var TRACK_MIN_INTERVAL_MS = 5000;

  var state = {
    snapshot: null,
    error: null,
    lastOk: 0,
    polling: false,
    timer: null,
    listeners: new Set(),
    geo: null,
    geoWatch: null,
    geoError: null,
    track: [],
    devices: new Map(),
    activity: [],
    pageStarted: Date.now(),
    lastGeoPost: 0
  };

  function safeNumber(value) {
    var n = Number(value);
    return Number.isFinite(n) ? n : null;
  }

  function nowMs() {
    return Date.now();
  }

  function haversine(a, b) {
    if (!a || !b) return 0;
    var toRad = Math.PI / 180;
    var dLat = (b.lat - a.lat) * toRad;
    var dLon = (b.lon - a.lon) * toRad;
    var lat1 = a.lat * toRad;
    var lat2 = b.lat * toRad;
    var h = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
      Math.cos(lat1) * Math.cos(lat2) * Math.sin(dLon / 2) * Math.sin(dLon / 2);
    return 6371000 * 2 * Math.atan2(Math.sqrt(h), Math.sqrt(1 - h));
  }

  function trackDistance(track) {
    var total = 0;
    for (var i = 1; i < track.length; i += 1) total += haversine(track[i - 1], track[i]);
    return total;
  }

  function ageLabel(ms) {
    if (ms == null) return '—';
    if (ms < 10000) return 'just now';
    var seconds = Math.round(ms / 1000);
    if (seconds < 60) return seconds + 's ago';
    var minutes = Math.round(seconds / 60);
    if (minutes < 60) return minutes + 'm ago';
    var hours = Math.round(minutes / 60);
    return hours + 'h ago';
  }

  function geolocationError(error) {
    if (!error) return 'Location unavailable.';
    if (error.code === 1) return 'Location permission denied. Enable it in the browser site settings.';
    if (error.code === 2) return 'Location position unavailable. Check Wi-Fi and system location services.';
    if (error.code === 3) return 'Location request timed out.';
    return error.message || 'Location unavailable.';
  }

  function postLocation() {
    if (!state.geo || !state.geo.available) return;
    var now = nowMs();
    if (now - state.lastGeoPost < 5000) return;
    state.lastGeoPost = now;
    try {
      fetch('/api/location', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        cache: 'no-store',
        body: JSON.stringify({
          lat: state.geo.lat,
          lon: state.geo.lon,
          accuracy: state.geo.accuracy,
          altitude: state.geo.altitude,
          heading: state.geo.heading,
          speed: state.geo.speed,
          timestamp: state.geo.timestamp
        })
      }).catch(function () { /* the next poll will show bridge state */ });
    } catch (_) { /* ignore */ }
  }

  function onGeoSuccess(position) {
    var coords = position.coords || {};
    var lat = safeNumber(coords.latitude);
    var lon = safeNumber(coords.longitude);
    if (lat == null || lon == null) return;
    var updatedAt = nowMs();
    var previous = state.geo;
    state.geo = {
      available: true,
      lat: lat,
      lon: lon,
      accuracy: safeNumber(coords.accuracy),
      altitude: safeNumber(coords.altitude),
      heading: safeNumber(coords.heading),
      speed: safeNumber(coords.speed),
      updatedAt: updatedAt,
      timestamp: position.timestamp ? new Date(position.timestamp).toISOString() : new Date(updatedAt).toISOString(),
      source: 'browser-geolocation',
      reason: null
    };
    var moved = previous && previous.available ? haversine(previous, state.geo) : Infinity;
    var elapsed = previous && previous.updatedAt ? updatedAt - previous.updatedAt : Infinity;
    if (!previous || !previous.available || moved >= TRACK_MIN_MOVE_M || elapsed >= TRACK_MIN_INTERVAL_MS) {
      state.track.push({ lat: lat, lon: lon, t: updatedAt, accuracy: state.geo.accuracy });
      if (state.track.length > MAX_TRACK) state.track.shift();
    }
    postLocation();
    emit();
  }

  function onGeoError(error) {
    state.geoError = geolocationError(error);
    state.geo = {
      available: false,
      reason: state.geoError,
      code: error && error.code,
      updatedAt: nowMs(),
      source: 'browser-geolocation'
    };
    emit();
  }

  function requestGeolocation() {
    if (!navigator.geolocation) {
      state.geoError = 'Geolocation is not supported by this browser.';
      state.geo = { available: false, reason: state.geoError, updatedAt: nowMs() };
      emit();
      return;
    }
    if (state.geoWatch != null) {
      // Asking again does not restart a live watch, but it gives a denied
      // permission a chance to recover after the user changes site settings.
      try {
        navigator.geolocation.getCurrentPosition(onGeoSuccess, onGeoError, {
          enableHighAccuracy: true,
          maximumAge: 1000,
          timeout: 15000
        });
      } catch (_) { /* ignore */ }
      return;
    }
    try {
      state.geoWatch = navigator.geolocation.watchPosition(onGeoSuccess, onGeoError, {
        enableHighAccuracy: true,
        maximumAge: 1000,
        timeout: 15000
      });
    } catch (error) {
      onGeoError(error);
    }
  }

  function dedupeWifi(networks) {
    var rows = new Map();
    (networks || []).forEach(function (network) {
      var rawSsid = String(network.ssid || '').trim();
      var hidden = !rawSsid || Boolean(network.hidden);
      var name = hidden ? 'Hidden network · CH ' + (network.channel || '—') : rawSsid;
      var key = 'wifi:' + name + ':' + (network.channel || '') + ':' + (network.band || '');
      var existing = rows.get(key);
      if (!existing || (network.rssi != null && (existing.rssi == null || network.rssi > existing.rssi))) {
        rows.set(key, {
          key: key,
          name: name,
          hidden: hidden,
          bssid: network.bssid || '',
          rssi: safeNumber(network.rssi),
          channel: network.channel || null,
          band: network.band || 'Unknown',
          width: network.width || '',
          security: network.security || '',
          open: /(^|\/)open($|\/)/i.test(network.security || '') || network.security === 'None',
          noise: safeNumber(network.noise)
        });
      }
    });
    return Array.from(rows.values());
  }

  function updateDevices(snapshot) {
    var now = nowMs();
    var geo = state.geo && state.geo.available ? state.geo : null;
    var networks = snapshot && snapshot.wifi && snapshot.wifi.ok ? dedupeWifi(snapshot.wifi.networks) : [];
    networks.forEach(function (network) {
      var device = state.devices.get(network.key);
      if (!device) {
        device = {
          id: network.key,
          type: 'wifi',
          name: network.name,
          address: network.bssid,
          vendor: 'Live Wi-Fi scan',
          band: network.band,
          channel: network.channel,
          width: network.width,
          security: network.security,
          open: network.open,
          rssi: network.rssi,
          history: [],
          firstSeen: now,
          lastSeen: now,
          source: 'corewlan',
          lat: null,
          lon: null,
          accuracy: null,
          geoAt: null
        };
        state.devices.set(network.key, device);
      }
      device.lastSeen = now;
      device.band = network.band;
      device.channel = network.channel;
      device.width = network.width;
      device.security = network.security;
      device.open = network.open;
      device.address = network.bssid || device.address;
      if (network.rssi != null) {
        device.rssi = network.rssi;
        device.history.push(network.rssi);
        if (device.history.length > MAX_HISTORY) device.history.shift();
      }
      if (geo && now - geo.updatedAt <= GEO_STALE_MS) {
        device.lat = geo.lat;
        device.lon = geo.lon;
        device.accuracy = geo.accuracy;
        device.geoAt = geo.timestamp;
      }
    });

    var bleDevices = snapshot && snapshot.ble && snapshot.ble.available ? snapshot.ble.devices || [] : [];
    bleDevices.forEach(function (entry) {
      var address = entry.address || entry.id || entry.name || 'unknown';
      var key = 'ble:' + address;
      var device = state.devices.get(key);
      if (!device) {
        device = {
          id: key,
          type: 'ble',
          name: entry.name || 'BLE device',
          address: address,
          vendor: entry.minor_type || 'Host Bluetooth',
          band: 'BLE',
          channel: null,
          width: '',
          security: '',
          open: false,
          rssi: safeNumber(entry.rssi),
          history: [],
          firstSeen: now,
          lastSeen: now,
          connected: Boolean(entry.connected),
          source: entry.source || 'host-known',
          lat: null,
          lon: null,
          accuracy: null,
          geoAt: null
        };
        state.devices.set(key, device);
      }
      device.lastSeen = now;
      device.connected = Boolean(entry.connected);
      device.name = entry.name || device.name;
      device.vendor = entry.minor_type || device.vendor;
      if (entry.rssi != null) {
        device.rssi = safeNumber(entry.rssi);
        device.history.push(device.rssi);
        if (device.history.length > MAX_HISTORY) device.history.shift();
      }
      // Host-known Bluetooth entries are not live advertisements. Their
      // position must not be inferred from the browser's current fix.
    });
  }

  function updateActivity(snapshot) {
    var session = snapshot && snapshot.session ? snapshot.session : {};
    var row = {
      t: nowMs(),
      wifi: safeNumber(session.wifi_count) || 0,
      ble: safeNumber(session.ble_count) || 0
    };
    var previous = state.activity[state.activity.length - 1];
    if (previous && previous.wifi === row.wifi && previous.ble === row.ble) {
      previous.t = row.t;
      return;
    }
    state.activity.push(row);
    if (state.activity.length > MAX_ACTIVITY) state.activity.shift();
  }

  function buildGeo(now) {
    if (state.geo && state.geo.available) {
      var age = state.geo.updatedAt ? now - state.geo.updatedAt : null;
      return {
        available: true,
        lat: state.geo.lat,
        lon: state.geo.lon,
        accuracy: state.geo.accuracy,
        altitude: state.geo.altitude,
        heading: state.geo.heading,
        speed: state.geo.speed,
        timestamp: state.geo.timestamp,
        source: state.geo.source,
        age_ms: age,
        stale: age != null && age > GEO_STALE_MS,
        reason: null
      };
    }
    return {
      available: false,
      reason: state.geoError || 'Location permission not granted. Enable live location to place observations on the map.',
      age_ms: null,
      stale: false,
      source: 'browser-geolocation'
    };
  }

  function buildDevices(now) {
    return Array.from(state.devices.values()).map(function (device) {
      var age = now - device.lastSeen;
      return {
        id: device.id,
        type: device.type,
        name: device.name,
        address: device.address,
        vendor: device.vendor,
        band: device.band,
        channel: device.channel,
        width: device.width,
        security: device.security,
        open: device.open,
        rssi: device.rssi,
        history: device.history.slice(),
        firstSeen: device.firstSeen,
        lastSeen: device.lastSeen,
        seen: device.type === 'ble' && device.connected ? 'connected' : ageLabel(age),
        active: age < 20000,
        connected: Boolean(device.connected),
        source: device.source,
        lat: device.lat,
        lon: device.lon,
        accuracy: device.accuracy,
        geoAt: device.geoAt
      };
    });
  }

  function build() {
    var now = nowMs();
    var bridge = state.snapshot;
    var age = state.lastOk ? now - state.lastOk : null;
    var stale = !bridge || age == null || age > STALE_MS;
    var offline = !bridge || age == null || age > OFFLINE_MS;
    var geo = buildGeo(now);
    if (bridge && bridge.gnss && bridge.gnss.available) {
      geo = {
        available: true,
        lat: bridge.gnss.lat,
        lon: bridge.gnss.lon,
        accuracy: bridge.gnss.accuracy,
        altitude: bridge.gnss.altitude,
        heading: bridge.gnss.heading,
        speed: bridge.gnss.speed,
        timestamp: bridge.gnss.timestamp,
        source: 'device-gnss',
        age_ms: 0,
        stale: false,
        reason: null
      };
    }
    var devices = buildDevices(now);
    var session = bridge && bridge.session ? Object.assign({}, bridge.session) : {};
    session.elapsed_s = Math.max(
      safeNumber(session.elapsed_s) || 0,
      Math.floor((now - state.pageStarted) / 1000)
    );
    session.page_elapsed_s = Math.floor((now - state.pageStarted) / 1000);
    return {
      schema: bridge ? bridge.schema : 1,
      generated_at: bridge ? bridge.generated_at : null,
      server_time: bridge ? bridge.server_time : null,
      source: bridge ? bridge.source : { kind: 'offline', name: 'No live source' },
      host: bridge ? bridge.host : null,
      network: bridge ? bridge.network : null,
      wifi: bridge ? bridge.wifi : { ok: false, networks: [], source: 'offline' },
      ble: bridge ? bridge.ble : { available: false, devices: [], source: 'offline' },
      battery: bridge ? bridge.battery : { present: false, percent: null },
      storage: bridge ? bridge.storage : { available: false },
      gnss: bridge ? bridge.gnss : { available: false, reason: 'No bridge response.' },
      session: session,
      logs: bridge ? bridge.logs || [] : [],
      devices: devices,
      geo: geo,
      track: state.track.slice(),
      distance_m: trackDistance(state.track),
      activity: state.activity.slice(),
      stale: stale,
      offline: offline,
      age_ms: age,
      last_ok: state.lastOk,
      error: state.error
    };
  }

  function emit() {
    var snapshot = build();
    state.listeners.forEach(function (listener) {
      try {
        listener(snapshot);
      } catch (error) {
        if (window.console && console.error) console.error('Live listener failed', error);
      }
    });
  }

  function poll() {
    if (state.polling) return Promise.resolve();
    state.polling = true;
    var controller = null;
    var timeoutId = null;
    try {
      controller = new AbortController();
      timeoutId = setTimeout(function () { controller.abort(); }, 4000);
    } catch (_) { /* older browser */ }
    return fetch('/api/telemetry', {
      cache: 'no-store',
      signal: controller ? controller.signal : undefined
    })
      .then(function (response) {
        if (!response.ok) throw new Error('HTTP ' + response.status);
        return response.json();
      })
      .then(function (snapshot) {
        state.snapshot = snapshot;
        state.lastOk = nowMs();
        state.error = null;
        updateDevices(snapshot);
        updateActivity(snapshot);
        emit();
      })
      .catch(function (error) {
        state.error = error && error.name === 'AbortError' ? 'Live bridge timed out.' : String(error && error.message ? error.message : error);
        emit();
      })
      .finally(function () {
        if (timeoutId) clearTimeout(timeoutId);
        state.polling = false;
      });
  }

  function start() {
    if (state.timer) return;
    requestGeolocation();
    emit();
    poll();
    state.timer = setInterval(poll, POLL_MS);
  }

  function stop() {
    if (state.timer) clearInterval(state.timer);
    state.timer = null;
    if (state.geoWatch != null && navigator.geolocation) {
      try { navigator.geolocation.clearWatch(state.geoWatch); } catch (_) { /* ignore */ }
    }
    state.geoWatch = null;
  }

  function subscribe(listener) {
    if (typeof listener !== 'function') return function () {};
    state.listeners.add(listener);
    listener(build());
    return function () { state.listeners.delete(listener); };
  }

  window.FigliciousLive = {
    start: start,
    stop: stop,
    subscribe: subscribe,
    requestGeolocation: requestGeolocation,
    refresh: poll,
    getSnapshot: build
  };
})();
