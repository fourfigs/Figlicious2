/* Figlicious2 WebUI — local-first survey surface.
 * Telemetry comes from the localhost live bridge (tools/live_server.py) and
 * browser geolocation. There is no sample dataset: when a source is offline,
 * stale or unavailable the UI says so instead of showing fabricated values.
 */
(function () {
  'use strict';

  const $ = (selector, root) => (root || document).querySelector(selector);
  const $$ = (selector, root) => Array.from((root || document).querySelectorAll(selector));

  function esc(value) {
    return String(value == null ? '' : value).replace(/[&<>"']/g, (ch) => ({
      '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
    }[ch]));
  }

  function clone(obj) {
    return JSON.parse(JSON.stringify(obj));
  }

  const THEME_LABELS = {
    light: 'Fig & Cream (Light)',
    dark: 'Dark Fig (Dark)',
    system: 'System (WebUI)'
  };
  const LABEL_TO_THEME = {
    'Fig & Cream (Light)': 'light',
    'Dark Fig (Dark)': 'dark',
    'System (WebUI)': 'system'
  };
  const STORAGE_SETTINGS = 'figlicious2.settings';
  const STORAGE_THEME = 'figlicious2.theme';

  function readStorage(key) {
    try { return window.localStorage.getItem(key); } catch (_) { return null; }
  }
  function writeStorage(key, value) {
    try { window.localStorage.setItem(key, value); } catch (_) { /* private mode */ }
  }
  function removeStorage(key) {
    try { window.localStorage.removeItem(key); } catch (_) { /* ignore */ }
  }

  // ---------------------------------------------------------------------------
  // Settings schema (13 categories, collapsed by default)
  // ---------------------------------------------------------------------------

  const NO_BUZZER = 'No buzzer output is available on this CYD build.';
  const NO_GNSS = 'No GNSS receiver is detected on this board profile.';
  const NO_BATTERY = 'No battery monitor is detected on this board.';
  const NO_UPLOAD = 'Uploads are not implemented in the current firmware.';

  const SETTINGS_SCHEMA = [
    {
      id: 'survey',
      icon: 'i-wifi',
      title: 'Survey & scanning',
      summary: (v) => `${v.surveyMode} / Wi-Fi${v.wifi24 ? '' : ' off'}${v.ble ? ' + BLE' : ' / BLE off'}`,
      fields: [
        { id: 'surveyMode', label: 'Survey mode', type: 'select', default: 'Passive', options: ['Passive', 'Standard discovery'], help: 'Passive listens without transmitting. Standard discovery may send probe requests.' },
        { id: 'wifi24', label: '2.4 GHz Wi-Fi', type: 'toggle', default: true },
        { id: 'wifi5', label: '5 GHz Wi-Fi', type: 'toggle', default: false, help: 'Radio capability', disabled: 'Not supported: the ESP32 CYD radio is 2.4 GHz only.' },
        { id: 'ble', label: 'Bluetooth LE', type: 'toggle', default: true },
        { id: 'scanInterval', label: 'Scan interval', type: 'select', default: 'Continuous', options: ['Continuous', '1 s', '5 s', '10 s'] },
        { id: 'channelDwell', label: 'Channel dwell (ms)', type: 'number', default: 120, min: 20, max: 1000, step: 10, help: 'Time spent listening on each channel.' },
        { id: 'minRssi', label: 'Minimum RSSI (dBm)', type: 'number', default: -95, min: -100, max: -20, step: 1, help: 'Observations weaker than this value are ignored.' },
        { id: 'includeHidden', label: 'Include hidden SSIDs', type: 'toggle', default: true },
        { id: 'filterDuplicates', label: 'Filter duplicates', type: 'toggle', default: true },
        { id: 'channelUtilization', label: 'Channel utilization', type: 'toggle', default: false, disabled: 'Not available in the current firmware adapter.' }
      ]
    },
    {
      id: 'gnss',
      icon: 'i-map',
      title: 'GNSS & location',
      summary: () => 'Not detected / GPS disabled',
      fields: [
        { id: 'gnssEnable', label: 'Enable GNSS', type: 'toggle', default: false, disabled: NO_GNSS },
        { id: 'gnssReceiver', label: 'Receiver', type: 'select', default: 'ATGM336H', options: ['ATGM336H', 'L76K', 'Generic NMEA'], disabled: NO_GNSS },
        { id: 'gnssBaud', label: 'UART baud rate', type: 'select', default: '9600', options: ['9600', '38400', '115200'], disabled: NO_GNSS },
        { id: 'gnssRate', label: 'Position update rate', type: 'select', default: '1 Hz', options: ['1 Hz', '5 Hz', '10 Hz'], disabled: NO_GNSS },
        { id: 'maxHdop', label: 'Maximum HDOP', type: 'number', default: 2.5, min: 0.5, max: 50, step: 0.1, disabled: NO_GNSS },
        { id: 'requireFix', label: 'Require fix for logging', type: 'toggle', default: true, disabled: NO_GNSS },
        { id: 'recordAltitude', label: 'Record altitude', type: 'toggle', default: true, disabled: NO_GNSS },
        { id: 'recordSpeed', label: 'Record speed and heading', type: 'toggle', default: true, disabled: NO_GNSS },
        { id: 'distanceUnits', label: 'Distance units', type: 'select', default: 'Metric', options: ['Metric', 'Imperial'] }
      ]
    },
    {
      id: 'storage',
      icon: 'i-logs',
      title: 'Storage & logging',
      summary: (v) => `${v.sdLogging ? 'MicroSD' : 'SD off'} / ${v.logFormat}`,
      fields: [
        { id: 'sdLogging', label: 'Enable SD logging', type: 'toggle', default: true },
        { id: 'logFormat', label: 'Log format', type: 'select', default: 'WiGLE CSV', options: ['WiGLE CSV', 'JSONL', 'CSV'] },
        { id: 'logWifi', label: 'Log Wi-Fi', type: 'toggle', default: true },
        { id: 'logBt', label: 'Log Bluetooth', type: 'toggle', default: true },
        { id: 'recordRoute', label: 'Record survey route', type: 'toggle', default: false, disabled: 'Requires GNSS position data, which is unavailable on this profile.' },
        { id: 'sessionRotation', label: 'Automatic session rotation', type: 'toggle', default: true },
        { id: 'sessionPrefix', label: 'Session prefix', type: 'text', default: 'figlicious', pattern: /^[A-Za-z0-9_-]{1,32}$/, error: 'Use 1–32 letters, digits, hyphens or underscores.' },
        { id: 'writeInterval', label: 'Write interval', type: 'select', default: '10 seconds', options: ['5 seconds', '10 seconds', '30 seconds'] },
        { id: 'lowStorageWarning', label: 'Low storage warning (%)', type: 'number', default: 10, min: 1, max: 50, step: 1 }
      ]
    },
    {
      id: 'api',
      icon: 'i-upload',
      title: 'API integrations',
      summary: (v) => {
        const on = ['wigleEnable', 'wdgwarsEnable', 'wardriftEnable'].filter((k) => v[k]).length;
        return `WiGLE / WDGWars / Wardrift${on ? ` · ${on} enabled` : ''}`;
      },
      fields: [
        { id: 'syncInterval', label: 'Synchronization interval', type: 'select', default: 'Manual only', options: ['Manual only', 'End of session', 'Every 5 min', 'Every 15 min', 'Every 30 min'] },
        { id: 'retryFailedUploads', label: 'Retry failed uploads', type: 'toggle', default: true },
        { id: 'retainLocalCopies', label: 'Retain local SD copies', type: 'toggle', default: true },
        { id: 'uploadWifi', label: 'Upload Wi-Fi discoveries', type: 'toggle', default: true, disabled: (v) => !v.allowExternalUploads ? 'Requires Privacy & security → Allow external data uploads.' : null },
        { id: 'uploadBle', label: 'Upload BLE discoveries', type: 'toggle', default: false, disabled: (v) => !v.allowExternalUploads ? 'Requires Privacy & security → Allow external data uploads.' : null }
      ],
      apis: [
        {
          id: 'wigle',
          title: 'WiGLE',
          subtitle: 'Wireless Geographic Logging Engine',
          fields: [
            { id: 'wigleEnable', label: 'Enable integration', type: 'toggle', default: false },
            { id: 'wigleApiName', label: 'API name', type: 'text', default: '', placeholder: 'Enter API name', validate: (v, vals) => vals.wigleEnable && !String(v).trim() ? 'API name is required when WiGLE is enabled.' : '' },
            { id: 'wigleToken', label: 'API token', type: 'password', default: '', placeholder: 'Masked credential', secret: true, validate: (v, vals) => vals.wigleEnable && !String(v).trim() ? 'API token is required when WiGLE is enabled.' : '' },
            { id: 'wigleAutoUpload', label: 'Automatic uploads', type: 'toggle', default: false, disabled: (v) => !v.wigleEnable ? 'Enable the integration first.' : null }
          ]
        },
        {
          id: 'wdgwars',
          title: 'WDGWars',
          subtitle: 'Wardriving competition',
          fields: [
            { id: 'wdgwarsEnable', label: 'Enable integration', type: 'toggle', default: false },
            { id: 'wdgwarsKey', label: 'API key', type: 'password', default: '', placeholder: 'Masked credential', secret: true, validate: (v, vals) => vals.wdgwarsEnable && !String(v).trim() ? 'API key is required when WDGWars is enabled.' : '' },
            { id: 'wdgwarsAutoUpload', label: 'Automatic uploads', type: 'toggle', default: false, disabled: (v) => !v.wdgwarsEnable ? 'Enable the integration first.' : null }
          ]
        },
        {
          id: 'wardrift',
          title: 'Wardrift',
          subtitle: 'External survey integration',
          fields: [
            { id: 'wardriftEnable', label: 'Enable integration', type: 'toggle', default: false },
            { id: 'wardriftKey', label: 'API key', type: 'password', default: '', placeholder: 'Masked credential', secret: true, validate: (v, vals) => vals.wardriftEnable && !String(v).trim() ? 'API key is required when Wardrift is enabled.' : '' },
            { id: 'wardriftAutoUpload', label: 'Automatic uploads', type: 'toggle', default: false, disabled: (v) => !v.wardriftEnable ? 'Enable the Wardrift integration first.' : null }
          ]
        }
      ]
    },
    {
      id: 'network',
      icon: 'i-wifi',
      title: 'Network & connectivity',
      summary: () => 'Local only / not configured',
      fields: [
        { id: 'networkMode', label: 'Network mode', type: 'select', default: 'Access point', options: ['Access point', 'Station', 'AP + Station'], disabled: 'The current firmware does not run a configuration web server or station link.' },
        { id: 'hotspotSsid', label: 'Hotspot SSID', type: 'text', default: 'Figlicious-Setup', disabled: 'The current firmware does not run a configuration web server.' },
        { id: 'hotspotPassword', label: 'Hotspot password', type: 'password', default: '', placeholder: 'Masked', secret: true, disabled: 'The current firmware does not run a configuration web server.' },
        { id: 'hotspotChannel', label: 'Hotspot channel', type: 'select', default: 'Auto', options: ['Auto', '1', '6', '11'], disabled: 'The current firmware does not run a configuration web server.' },
        { id: 'stationSsid', label: 'Station SSID', type: 'text', default: '', placeholder: 'Not set', disabled: 'The current firmware does not join a station network.' },
        { id: 'stationPassword', label: 'Station password', type: 'password', default: '', placeholder: 'Masked', secret: true, disabled: 'The current firmware does not join a station network.' },
        { id: 'hostname', label: 'Device hostname', type: 'text', default: 'figlicious', disabled: 'Hostname configuration is not implemented in the current firmware.' },
        { id: 'mdnsEnable', label: 'Enable mDNS', type: 'toggle', default: true, disabled: 'mDNS is not implemented in the current firmware.' }
      ]
    },
    {
      id: 'display',
      icon: 'i-monitor',
      title: 'Display & appearance',
      summary: (v) => v.theme === 'Dark Fig (Dark)' ? 'Dark Fig / Dark' : (v.theme === 'System (WebUI)' ? 'System / Auto' : 'Fig & Cream / Light'),
      fields: [
        { id: 'theme', label: 'Theme', type: 'theme', default: 'Fig & Cream (Light)', options: ['Fig & Cream (Light)', 'Dark Fig (Dark)', 'System (WebUI)'], help: 'Applied immediately and saved on this device without discarding other edits.' },
        { id: 'screenBrightness', label: 'Screen brightness', type: 'range', default: 80, min: 0, max: 100, step: 5, unit: '%' },
        { id: 'displayTimeout', label: 'Display timeout', type: 'select', default: 'Never', options: ['Never', '30 s', '1 min', '5 min'] },
        { id: 'oledDisplay', label: 'OLED display', type: 'toggle', default: false, disabled: 'No OLED panel exists on the CYD board profile.' },
        { id: 'orientation', label: 'Display orientation', type: 'select', default: 'Portrait', options: ['Automatic', 'Portrait', 'Landscape'], disabled: 'Panel rotation is fixed at 240 × 320 portrait for this build.' },
        { id: 'compactDashboard', label: 'Compact dashboard', type: 'toggle', default: false },
        { id: 'reducedMotion', label: 'Reduced motion', type: 'toggle', default: false, help: 'Disables accordion and map transitions.' },
        { id: 'textSize', label: 'Text size', type: 'select', default: 'Default', options: ['Default', 'Large', 'Extra large'] }
      ]
    },
    {
      id: 'map',
      icon: 'i-map',
      title: 'Map & visualization',
      summary: (v) => `${v.mapStyle} map / ${v.showSurveyRoute ? 'Survey trail' : 'Trail hidden'}`,
      fields: [
        { id: 'mapStyle', label: 'Map style', type: 'select', default: 'Offline', options: ['Offline'], help: 'Install a local raster PMTiles region to enable the basemap.' },
        { id: 'showWifiMarkers', label: 'Show Wi-Fi markers', type: 'toggle', default: true },
        { id: 'showBleMarkers', label: 'Show BLE markers', type: 'toggle', default: true },
        { id: 'showSurveyRoute', label: 'Show survey route', type: 'toggle', default: true },
        { id: 'clusterMarkers', label: 'Cluster markers', type: 'toggle', default: false, disabled: 'Marker clustering is unavailable.' },
        { id: 'followLocation', label: 'Follow current location', type: 'toggle', default: true, help: 'Follows a fresh browser or device position when available.' },
        { id: 'markerColor', label: 'Color markers by', type: 'select', default: 'Device type', options: ['Device type'], disabled: 'Only device type colors are available.' },
        { id: 'offlineCaching', label: 'Offline map caching', type: 'toggle', default: false, disabled: 'Offline regions are installed manually; see OFFLINE_MAPS.md.' }
      ]
    },
    {
      id: 'sounds',
      icon: 'i-settings',
      title: 'Sounds & notifications',
      summary: () => 'Unavailable / no buzzer output',
      fields: [
        { id: 'audibleAlerts', label: 'Audible alerts', type: 'toggle', default: true, disabled: NO_BUZZER },
        { id: 'discoverySound', label: 'Discovery sound', type: 'toggle', default: true, disabled: NO_BUZZER },
        { id: 'newNetworkAlert', label: 'New network alert', type: 'toggle', default: true, disabled: NO_BUZZER },
        { id: 'gpsFixAlert', label: 'GPS fix alert', type: 'toggle', default: true, disabled: NO_GNSS },
        { id: 'storageWarning', label: 'Storage warning', type: 'toggle', default: true, disabled: NO_BUZZER },
        { id: 'batteryWarning', label: 'Battery warning', type: 'toggle', default: true, disabled: NO_BATTERY },
        { id: 'uploadNotification', label: 'Upload notification', type: 'toggle', default: false, disabled: NO_UPLOAD },
        { id: 'alertFrequency', label: 'Alert frequency', type: 'select', default: 'New devices only', options: ['Every discovery', 'New devices only', 'Periodic summary'], disabled: NO_BUZZER }
      ]
    },
    {
      id: 'power',
      icon: 'i-battery-stack',
      title: 'Power management',
      summary: (v) => v.powerProfile === 'Balanced' ? 'Balanced mode' : (v.powerProfile === 'Battery saver' ? 'Battery saver' : 'Performance mode'),
      fields: [
        { id: 'powerProfile', label: 'Power profile', type: 'select', default: 'Performance', options: ['Performance', 'Balanced', 'Battery saver'] },
        { id: 'autoDisplaySleep', label: 'Automatic display sleep', type: 'toggle', default: false },
        { id: 'lowBatteryThreshold', label: 'Low battery threshold (%)', type: 'number', default: 15, min: 1, max: 100, step: 1, disabled: NO_BATTERY },
        { id: 'reduceScanningWhenIdle', label: 'Reduce scanning when idle', type: 'toggle', default: false }
      ]
    },
    {
      id: 'hardware',
      icon: 'i-cpu',
      title: 'Hardware & peripherals',
      summary: () => 'ESP32 CYD / Hardware profile',
      fields: [
        { id: 'deviceProfile', label: 'Device profile', type: 'select', default: 'CYD', options: ['One Fig', 'Big Pig', 'Little Pig', 'CYD'], disabled: 'The board profile is selected at compile time (ESP32 CYD).' },
        { id: 'gpsReceiverEnabled', label: 'GPS receiver enabled', type: 'toggle', default: false, disabled: NO_GNSS },
        { id: 'microSdEnabled', label: 'MicroSD enabled', type: 'toggle', default: true, disabled: 'MicroSD presence is detected at boot by the firmware.' },
        { id: 'buzzerEnabled', label: 'Buzzer enabled', type: 'toggle', default: false, disabled: NO_BUZZER },
        { id: 'multifunctionButton', label: 'Multifunction button', type: 'select', default: 'Cycle display', options: ['Cycle display', 'Toggle scanning', 'Mark waypoint'], disabled: 'BOOT is reserved for the diagnostic dashboard on this build.' },
        { id: 'serialDiagnostics', label: 'Serial diagnostics', type: 'toggle', default: false, disabled: 'Serial diagnostics are entered by holding BOOT during reset.' }
      ]
    },
    {
      id: 'privacy',
      icon: 'i-check',
      title: 'Privacy & security',
      summary: () => 'Local-first configuration',
      fields: [
        { id: 'requireDashboardAuth', label: 'Require dashboard authentication', type: 'toggle', default: true },
        { id: 'maskIdentifiers', label: 'Mask identifiers on screen', type: 'toggle', default: false },
        { id: 'excludePrivateNetworks', label: 'Exclude private networks from exports', type: 'toggle', default: false },
        { id: 'allowExternalDataUploads', label: 'Allow external data uploads', type: 'toggle', default: false, help: 'Explicit opt-in. Uploads still require an enabled integration and are never sent by this static handoff.' },
        { id: 'autoLockDashboard', label: 'Automatically lock dashboard', type: 'toggle', default: false }
      ]
    },
    {
      id: 'system',
      icon: 'i-settings',
      title: 'System & maintenance',
      summary: () => 'Firmware / Backup / Diagnostics',
      fields: [
        { id: 'deviceName', label: 'Device name', type: 'text', default: 'Figlicious2', pattern: /^[A-Za-z0-9 _.-]{1,32}$/, error: 'Use 1–32 letters, digits, spaces, dots, dashes or underscores.' },
        { id: 'timeZone', label: 'Time zone', type: 'select', default: 'UTC', options: ['UTC', 'Local time'] },
        { id: 'timeSync', label: 'Time synchronization', type: 'toggle', default: true },
        { id: 'diagnosticLogLevel', label: 'Diagnostic log level', type: 'select', default: 'Warning', options: ['Warning', 'Error', 'Info', 'Debug'] },
        { id: 'checkFirmwareUpdates', label: 'Check firmware updates', type: 'toggle', default: false, disabled: 'No OTA partition exists in the current 4 MB flash layout.' },
        { id: 'configTransfer', label: 'Export / import configuration', type: 'action', action: 'configTransfer', buttonLabel: 'Action' },
        { id: 'viewLogs', label: 'View diagnostic logs', type: 'action', action: 'viewLogs', buttonLabel: 'Action' },
        { id: 'restartDevice', label: 'Restart device', type: 'action', action: 'restartDevice', buttonLabel: 'Confirm', danger: true },
        { id: 'factoryReset', label: 'Factory reset', type: 'action', action: 'factoryReset', buttonLabel: 'Confirm', danger: true }
      ]
    },
    {
      id: 'about',
      icon: 'i-overview',
      title: 'About Figlicious',
      summary: () => 'Firmware and project information',
      fields: [
        { id: 'aboutFirmware', label: 'Firmware', type: 'readonly', value: 'Development' },
        { id: 'aboutHardware', label: 'Hardware', type: 'readonly', value: 'ESP32 CYD' },
        { id: 'aboutRepo', label: 'Project repository', type: 'link', href: 'https://github.com/fourfigs/Codename-FigLicious', linkText: 'Open link' },
        { id: 'aboutCredits', label: 'Credits & licenses', type: 'action', action: 'credits', buttonLabel: 'View' }
      ]
    }
  ];

  const FIELD_BY_ID = {};
  const CATEGORY_BY_ID = {};
  const API_BY_ID = {};
  const ALL_FIELDS = [];
  SETTINGS_SCHEMA.forEach((category) => {
    CATEGORY_BY_ID[category.id] = category;
    category.fields.forEach((field) => {
      field.categoryId = category.id;
      FIELD_BY_ID[field.id] = field;
      ALL_FIELDS.push(field);
    });
    (category.apis || []).forEach((api) => {
      API_BY_ID[api.id] = api;
      api.categoryId = category.id;
      api.fields.forEach((field) => {
        field.categoryId = category.id;
        field.apiId = api.id;
        FIELD_BY_ID[field.id] = field;
        ALL_FIELDS.push(field);
      });
    });
  });

  // ---------------------------------------------------------------------------
  // State and defaults
  // ---------------------------------------------------------------------------

  function defaultSettings() {
    const out = {};
    ALL_FIELDS.forEach((field) => {
      if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return;
      out[field.id] = field.default;
    });
    return out;
  }

  function isSecretField(field) {
    return Boolean(field.secret || field.type === 'password');
  }

  function initialThemePreference() {
    const stored = readStorage(STORAGE_THEME);
    if (stored && THEME_LABELS[stored]) return stored;
    return 'light';
  }

  function loadSavedSettings(themePref) {
    const values = defaultSettings();
    const raw = readStorage(STORAGE_SETTINGS);
    if (raw) {
      try {
        const parsed = JSON.parse(raw);
        if (parsed && typeof parsed === 'object') {
          ALL_FIELDS.forEach((field) => {
            if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return;
            if (isSecretField(field)) return;
            if (!Object.prototype.hasOwnProperty.call(parsed, field.id)) return;
            const value = parsed[field.id];
            if (field.type === 'toggle' && typeof value !== 'boolean') return;
            if (field.type === 'number' || field.type === 'range') {
              const n = Number(value);
              if (!Number.isFinite(n)) return;
              values[field.id] = n;
              return;
            }
            if (typeof value === 'string' || typeof value === 'number') {
              values[field.id] = String(value);
            }
          });
        }
      } catch (_) { /* ignore malformed storage */ }
    }
    values.theme = THEME_LABELS[themePref];
    return values;
  }

  const state = {
    activeTab: 'overview',
    tabScroll: {},
    themePref: initialThemePreference(),
    settings: {},
    draft: {},
    touched: new Set(),
    openCategories: new Set(),
    openApis: new Set(),
    settingsSearch: '',
    apiStatus: {},
    deviceFilter: 'all',
    deviceSearch: '',
    deviceVisibleCount: 40,
    devices: [],
    filteredDevices: [],
    mapFilter: 'all',
    mapZoom: {},
    schema: SETTINGS_SCHEMA,
    live: null,
    liveReceivedAt: 0,
    deviceSignature: '',
    sessions: [],
    sessionsFetchedAt: 0,
    sessionsError: null,
    sessionsTimer: null
  };
  state.settings = loadSavedSettings(state.themePref);
  state.draft = clone(state.settings);

  // ---------------------------------------------------------------------------
  // Validation / settings rendering
  // ---------------------------------------------------------------------------

  function disabledReason(field, values) {
    const d = field.disabled;
    if (!d) return null;
    if (typeof d === 'function') {
      const reason = d(values);
      return reason || null;
    }
    return d;
  }

  function validateField(field, values) {
    if (disabledReason(field, values)) return '';
    const value = values[field.id];
    if (field.validate) {
      const msg = field.validate(value, values);
      return msg || '';
    }
    if (field.type === 'number' || field.type === 'range') {
      if (value === '' || value == null || Number.isNaN(Number(value))) return 'Enter a numeric value.';
      const n = Number(value);
      if (field.min != null && n < field.min) return `Value must be at least ${field.min}${field.unit ? ' ' + field.unit : ''}.`;
      if (field.max != null && n > field.max) return `Value must be at most ${field.max}${field.unit ? ' ' + field.unit : ''}.`;
      return '';
    }
    if (field.pattern && !field.pattern.test(String(value == null ? '' : value))) {
      return field.error || 'Enter a valid value.';
    }
    return '';
  }

  function summarizeCategory(category, values) {
    try { return category.summary(values); } catch (_) { return ''; }
  }

  function reasonMarkup() {
    return '';
  }

  function fieldHelpText(field, reason) {
    return [field.help || '', reason || ''].filter(Boolean).join(' ');
  }

  function renderField(field, values) {
    const value = values[field.id];
    const reason = disabledReason(field, values);
    const disabledAttr = reason ? ' disabled' : '';
    const describedBy = `help-${field.id} err-${field.id}`;
    const helpText = fieldHelpText(field, reason);
    if (field.type === 'toggle') {
      return `<div class="field field-toggle" data-field-wrap="${field.id}">
        <label class="switch-row" title="${esc(reason || field.help || '')}">
          <span class="field-label">${esc(field.label)}</span>
          <input type="checkbox" data-setting="${field.id}" ${value ? 'checked' : ''}${disabledAttr} aria-describedby="${describedBy}">
          <i aria-hidden="true"></i>
        </label>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'theme') {
      const options = (field.options || []).map((opt) => {
        const selected = String(value) === String(opt);
        return `<label class="theme-option${selected ? ' is-selected' : ''}">
          <input type="radio" name="theme" data-setting="theme" value="${esc(opt)}"${selected ? ' checked' : ''}>
          <span class="theme-radio" aria-hidden="true"></span>
          <span class="theme-option-label">${esc(opt)}</span>
        </label>`;
      }).join('');
      return `<div class="field field-theme" data-field-wrap="${field.id}">
        <span class="field-label" id="theme-label">${esc(field.label)}</span>
        <div class="theme-options" role="radiogroup" aria-labelledby="theme-label">${options}</div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'select') {
      const options = (field.options || []).map((opt) =>
        `<option value="${esc(opt)}"${String(value) === String(opt) ? ' selected' : ''}>${esc(opt)}</option>`).join('');
      return `<div class="field field-inline" data-field-wrap="${field.id}">
        <label class="field-label" for="in-${field.id}">${esc(field.label)}${reasonMarkup(reason)}</label>
        <div class="field-control">
          <select id="in-${field.id}" data-setting="${field.id}"${disabledAttr} aria-describedby="${describedBy}">${options}</select>
        </div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'number') {
      const attrs = [
        field.min != null ? `min="${field.min}"` : '',
        field.max != null ? `max="${field.max}"` : '',
        field.step != null ? `step="${field.step}"` : ''
      ].filter(Boolean).join(' ');
      return `<div class="field field-inline" data-field-wrap="${field.id}">
        <label class="field-label" for="in-${field.id}">${esc(field.label)}${reasonMarkup(reason)}</label>
        <div class="field-control">
          <input id="in-${field.id}" type="number" inputmode="decimal" data-setting="${field.id}" value="${esc(value)}" ${attrs}${disabledAttr} aria-describedby="${describedBy}">
        </div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'range') {
      return `<div class="field field-inline" data-field-wrap="${field.id}">
        <label class="field-label" for="in-${field.id}">${esc(field.label)}${reasonMarkup(reason)}</label>
        <div class="field-control range-row">
          <input id="in-${field.id}" type="range" data-setting="${field.id}" min="${field.min}" max="${field.max}" step="${field.step}" value="${esc(value)}"${disabledAttr} aria-describedby="${describedBy}">
          <output for="in-${field.id}" data-output-for="${field.id}">${esc(value)}${field.unit || ''}</output>
        </div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'password') {
      return `<div class="field field-stacked" data-field-wrap="${field.id}">
        <label class="field-label" for="in-${field.id}">${esc(field.label)}${reasonMarkup(reason)}</label>
        <div class="field-control">
          <div class="password-wrap">
            <input id="in-${field.id}" type="password" data-setting="${field.id}" value="${esc(value == null ? '' : value)}" placeholder="${esc(field.placeholder || '')}" autocomplete="new-password" autocapitalize="off" spellcheck="false"${disabledAttr} aria-describedby="${describedBy}">
            <button type="button" class="show-secret" data-show-secret="${field.id}" aria-pressed="false" aria-label="Show ${esc(field.label)}"${reason ? ' disabled' : ''}>Show</button>
          </div>
        </div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'text') {
      return `<div class="field field-stacked" data-field-wrap="${field.id}">
        <label class="field-label" for="in-${field.id}">${esc(field.label)}${reasonMarkup(reason)}</label>
        <div class="field-control">
          <input id="in-${field.id}" type="text" data-setting="${field.id}" value="${esc(value == null ? '' : value)}" placeholder="${esc(field.placeholder || '')}" autocomplete="off" spellcheck="false"${disabledAttr} aria-describedby="${describedBy}">
        </div>
        <p class="field-help sr-only" id="help-${field.id}">${esc(helpText)}</p>
        <p class="field-error" id="err-${field.id}" role="alert" hidden></p>
      </div>`;
    }
    if (field.type === 'readonly') {
      return `<div class="field field-value" data-field-wrap="${field.id}">
        <span class="field-label">${esc(field.label)}</span>
        <div class="readonly-value">${esc(field.value)}</div>
      </div>`;
    }
    if (field.type === 'link') {
      return `<div class="field field-value" data-field-wrap="${field.id}">
        <span class="field-label">${esc(field.label)}</span>
        <div><a class="button ghost pill-button" href="${esc(field.href)}" target="_blank" rel="noopener noreferrer">${esc(field.linkText || 'Open link')}</a></div>
      </div>`;
    }
    if (field.type === 'action') {
      return `<div class="field field-value" data-field-wrap="${field.id}">
        <span class="field-label">${esc(field.label)}</span>
        <div class="action-row">
          <button type="button" class="button ghost pill-button${field.danger ? ' danger-pill' : ''}" data-action="${field.action}">${esc(field.buttonLabel || field.label)}</button>
        </div>
        <p class="action-result" data-result-for="${field.id}" aria-live="polite"></p>
      </div>`;
    }
    return '';
  }

  function apiCredsPresent(api, values) {
    if (api.id === 'wigle') return Boolean(String(values.wigleApiName || '').trim() && String(values.wigleToken || '').trim());
    if (api.id === 'wdgwars') return Boolean(String(values.wdgwarsKey || '').trim());
    if (api.id === 'wardrift') return Boolean(String(values.wardriftKey || '').trim());
    return false;
  }

  function apiTestBlockReason(api, values) {
    if (!values[api.id + 'Enable']) return `Enable the ${api.title} integration first.`;
    if (!apiCredsPresent(api, values)) return `Enter the required ${api.title} credentials first.`;
    return '';
  }

  function apiStateLabel(api, values) {
    if (!values[api.id + 'Enable']) return 'Disabled';
    return 'Not connected';
  }

  function renderApi(api, values, query, isOpen, forceOpen) {
    const open = forceOpen || isOpen;
    const fieldsHtml = api.fields.map((field) => renderField(field, values)).join('');
    const reason = apiTestBlockReason(api, values);
    const status = state.apiStatus[api.id] || '';
    const stateLabel = apiStateLabel(api, values);
    return `<div class="api-item${open ? ' is-open' : ''}${forceOpen ? ' is-search-open' : ''}" data-api-item="${api.id}">
      <button class="accordion-trigger" type="button" data-api-toggle="${api.id}" aria-expanded="${open ? 'true' : 'false'}" aria-controls="api-panel-${api.id}">
        <span class="accordion-icon api-icon" aria-hidden="true"><svg class="icon"><use href="#i-upload"/></svg></span>
        <span class="accordion-copy">
          <b>${esc(api.title)}</b>
          <span>${esc(api.subtitle)} · <span data-api-state="${api.id}">${esc(stateLabel)}</span></span>
        </span>
        <svg class="icon accordion-chevron" aria-hidden="true"><use href="#i-chevron"/></svg>
      </button>
      <div class="accordion-panel" id="api-panel-${api.id}" aria-hidden="${open ? 'false' : 'true'}"${open ? '' : ' inert'}>
        <div class="accordion-inner">
          <div class="settings-body">
            ${fieldsHtml}
            <div class="action-row">
              <button type="button" class="button ghost" data-api-test="${api.id}"${reason ? ' disabled' : ''} title="${reason ? esc(reason) : ''}">Test connection</button>
            </div>
            <p class="action-result" data-api-result="${api.id}" aria-live="polite">${esc(status)}</p>
          </div>
        </div>
      </div>
    </div>`;
  }

  function renderSettings() {
    const list = $('#settings-list');
    if (!list) return;
    const query = state.settingsSearch.trim().toLowerCase();
    const values = state.draft;
    let html = '';
    let visibleCount = 0;

    SETTINGS_SCHEMA.forEach((category, index) => {
      const titleMatch = !query || category.title.toLowerCase().includes(query);
      const matchedFields = query && !titleMatch
        ? category.fields.filter((field) => field.label.toLowerCase().includes(query))
        : category.fields;

      const apiMatches = [];
      (category.apis || []).forEach((api) => {
        if (!query || titleMatch) {
          apiMatches.push({ api, fields: api.fields, forceOpen: false, visible: true });
          return;
        }
        const apiTitleMatch = api.title.toLowerCase().includes(query) || api.subtitle.toLowerCase().includes(query);
        const fields = apiTitleMatch
          ? api.fields
          : api.fields.filter((field) => field.label.toLowerCase().includes(query));
        if (apiTitleMatch || fields.length > 0) {
          apiMatches.push({ api, fields, forceOpen: true, visible: true });
        }
      });

      const hasVisibleFields = matchedFields.length > 0;
      const hasVisibleApis = apiMatches.length > 0;
      if (query && !titleMatch && !hasVisibleFields && !hasVisibleApis) return;

      visibleCount += 1;
      const forceOpen = Boolean(query);
      const open = forceOpen || state.openCategories.has(category.id);
      const fieldsHtml = matchedFields.map((field) => renderField(field, values)).join('');
      const apisHtml = apiMatches.map((entry) => renderApi(
        entry.api, values, query,
        state.openApis.has(entry.api.id),
        forceOpen && (query ? (titleMatch || entry.forceOpen) : false)
      )).join('');
      const apisBlock = apisHtml ? `<div class="api-group">${apisHtml}</div>` : '';
      const summary = summarizeCategory(category, values);

      html += `<article class="settings-item${open ? ' is-open' : ''}${forceOpen ? ' is-search-open' : ''}" data-category="${category.id}">
        <button class="accordion-trigger" type="button" data-category-toggle="${category.id}" aria-expanded="${open ? 'true' : 'false'}" aria-controls="panel-${category.id}">
          <span class="accordion-icon" aria-hidden="true"><svg class="icon"><use href="#${category.icon || 'i-settings'}"/></svg></span>
          <span class="accordion-copy">
            <b>${esc(category.title)}</b>
            <span data-summary="${category.id}">${esc(summary)}</span>
          </span>
          <svg class="icon accordion-chevron" aria-hidden="true"><use href="#i-chevron"/></svg>
        </button>
        <div class="accordion-panel" id="panel-${category.id}" aria-hidden="${open ? 'false' : 'true'}"${open ? '' : ' inert'}>
          <div class="accordion-inner">
            <div class="settings-body">
              ${fieldsHtml}
              ${apisBlock}
            </div>
          </div>
        </div>
      </article>`;
    });

    list.innerHTML = html;
    const empty = $('#settings-empty');
    if (empty) empty.hidden = visibleCount !== 0;
    refreshFieldStates();
    updateSummaries();
    updateExpandAllLabel();
  }

  function updateSummaries() {
    SETTINGS_SCHEMA.forEach((category) => {
      const target = $(`[data-summary="${category.id}"]`);
      if (target) target.textContent = summarizeCategory(category, state.draft);
    });
    const outputs = $$('[data-output-for]');
    outputs.forEach((output) => {
      const id = output.dataset.outputFor;
      const field = FIELD_BY_ID[id];
      if (!field) return;
      output.textContent = `${state.draft[id]}${field.unit || ''}`;
    });
    ['wigle', 'wdgwars', 'wardrift'].forEach((id) => {
      const api = API_BY_ID[id];
      const target = $(`[data-api-state="${id}"]`);
      if (api && target) target.textContent = apiStateLabel(api, state.draft);
    });
  }

  function updateExpandAllLabel() {
    const button = $('#expand-all');
    if (!button) return;
    const allOpen = SETTINGS_SCHEMA.every((c) => state.openCategories.has(c.id));
    button.textContent = allOpen ? 'Collapse all' : 'Expand all';
    button.disabled = Boolean(state.settingsSearch.trim());
    button.setAttribute('aria-label', allOpen ? 'Collapse all settings categories' : 'Expand all settings categories');
  }

  function updateFieldError(field) {
    const wrap = $(`[data-field-wrap="${field.id}"]`);
    if (!wrap) return;
    const errEl = $(`#err-${field.id}`);
    const control = wrap.querySelector('[data-setting]');
    if (!errEl || !control) return;
    const reason = disabledReason(field, state.draft);
    const message = (reason || !state.touched.has(field.id)) ? '' : validateField(field, state.draft);
    if (message) {
      errEl.textContent = message;
      errEl.hidden = false;
      control.setAttribute('aria-invalid', 'true');
    } else {
      errEl.textContent = '';
      errEl.hidden = true;
      control.removeAttribute('aria-invalid');
    }
  }

  function refreshFieldStates() {
    $$('[data-field-wrap]').forEach((wrap) => {
      const field = FIELD_BY_ID[wrap.dataset.fieldWrap];
      if (!field) return;
      const reason = disabledReason(field, state.draft);
      const control = wrap.querySelector('[data-setting]');
      if (control) {
        control.disabled = Boolean(reason);
        if (reason) control.setAttribute('title', reason);
        else control.removeAttribute('title');
      }
      const labelRow = wrap.querySelector('.switch-row');
      if (labelRow) labelRow.title = reason || field.help || '';
      const helpEl = wrap.querySelector('.field-help');
      if (helpEl) helpEl.textContent = fieldHelpText(field, reason);
      const reasonEl = wrap.querySelector('.field-reason');
      if (reasonEl) {
        reasonEl.textContent = reason || '';
        reasonEl.hidden = !reason;
      }
      const showBtn = wrap.querySelector('[data-show-secret]');
      if (showBtn) showBtn.disabled = Boolean(reason);
      updateFieldError(field);
    });
    $$('[data-api-test]').forEach((button) => {
      const api = API_BY_ID[button.dataset.apiTest];
      if (!api) return;
      const reason = apiTestBlockReason(api, state.draft);
      button.disabled = Boolean(reason);
      button.title = reason || '';
    });
  }


  function fieldIdsEqual(a, b) {
    if (typeof a === 'number' || typeof b === 'number') return Number(a) === Number(b);
    return a === b;
  }

  function hasPendingChanges() {
    return ALL_FIELDS.some((field) => {
      if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return false;
      if (field.id === 'theme') return false;
      return !fieldIdsEqual(state.draft[field.id], state.settings[field.id]);
    });
  }

  function updatePending() {
    const pending = hasPendingChanges();
    const showBar = pending || state.activeTab === 'settings';
    const bar = $('#save-bar');
    if (bar) {
      bar.hidden = !showBar;
      bar.classList.toggle('is-pending', pending);
    }
    const label = $('#pending-text');
    if (label) {
      if (pending) {
        const count = ALL_FIELDS.filter((field) => {
          if (field.type === 'action' || field.type === 'readonly' || field.type === 'link' || field.id === 'theme') return false;
          return !fieldIdsEqual(state.draft[field.id], state.settings[field.id]);
        }).length;
        label.textContent = `${count} unsaved ${count === 1 ? 'change' : 'changes'}`;
      } else {
        label.textContent = 'No pending changes';
      }
    }
    const shell = $('.app-shell');
    if (shell) {
      shell.classList.toggle('has-pending', pending);
      shell.classList.toggle('has-savebar', showBar);
    }
    document.body.classList.toggle('has-pending', pending);
  }

  // ---------------------------------------------------------------------------
  // Persistence, theme and presentation
  // ---------------------------------------------------------------------------

  function persistSettings() {
    const payload = {};
    ALL_FIELDS.forEach((field) => {
      if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return;
      if (isSecretField(field)) return; // never store credentials in browser storage
      if (field.id === 'theme') return;
      payload[field.id] = state.settings[field.id];
    });
    writeStorage(STORAGE_SETTINGS, JSON.stringify(payload));
  }

  function resolveTheme(pref) {
    if (pref === 'system') {
      return window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light';
    }
    return pref === 'dark' ? 'dark' : 'light';
  }

  function applyTheme() {
    const resolved = resolveTheme(state.themePref);
    document.documentElement.dataset.theme = resolved;
    document.documentElement.dataset.themePreference = state.themePref;
    const meta = $('meta[name="theme-color"]');
    if (meta) meta.setAttribute('content', resolved === 'dark' ? '#1B101B' : '#4A154B');
  }

  function applyPresentation() {
    const reduced = Boolean(state.draft.reducedMotion);
    document.documentElement.dataset.reducedMotion = reduced ? 'true' : 'false';
    document.documentElement.dataset.textSize = state.draft.textSize === 'Extra large'
      ? 'xlarge'
      : state.draft.textSize === 'Large' ? 'large' : 'default';
    syncActionButtons();
  }

  function syncActionButtons() {
    $$('#page-overview .action-grid [data-action]').forEach((btn) => {
      const action = btn.dataset.action;
      let on = false;
      if (action === 'wifi') on = Boolean(state.draft.wifi24);
      else if (action === 'ble') on = Boolean(state.draft.ble);
      else if (action === 'wardrive') on = Boolean(state.draft.wardrive);
      else if (action === 'lora') on = Boolean(state.draft.lora);
      btn.classList.toggle('is-active', on);
      btn.setAttribute('aria-pressed', on ? 'true' : 'false');
    });
    // Sync status row toggle switches
    $$('.status-row .status-toggle').forEach((btn) => {
      const action = btn.dataset.action;
      let on = false;
      if (action === 'wifi24') on = Boolean(state.draft.wifi24);
      else if (action === 'ble') on = Boolean(state.draft.ble);
      btn.setAttribute('aria-checked', on ? 'true' : 'false');
    });
  }

  function updateStatusBar() {
    const live = state.live;
    const setField = (name, value, title, tone) => {
      const el = $(`[data-field="${name}"]`);
      if (!el) return;
      el.textContent = value;
      el.title = title || '';
      el.classList.toggle('is-live', tone === 'live');
      el.classList.toggle('is-warn', tone === 'warn');
      el.classList.toggle('is-offline', tone === 'offline');
    };
    const geo = live && live.geo ? live.geo : null;
    let gpsValue = '—';
    let gpsTitle = 'Waiting for the live bridge.';
    let gpsTone = '';
    if (live) {
      if (geo && geo.available) {
        gpsValue = geo.stale ? 'STALE' : 'FIX';
        gpsTitle = `Live browser position${geo.accuracy != null ? ` · ±${Math.round(geo.accuracy)} m` : ''}${geo.age_ms != null ? ` · ${Math.round(geo.age_ms / 1000)}s ago` : ''}`;
        gpsTone = geo.stale ? 'warn' : 'live';
      } else {
        gpsValue = 'NO FIX';
        gpsTitle = (geo && geo.reason) || 'No live position. Allow browser location to enable a fix.';
        gpsTone = 'warn';
      }
      if (live.offline) {
        gpsValue = 'N/A';
        gpsTitle = 'Live bridge offline.';
        gpsTone = 'offline';
      }
    }
    setField('gps', gpsValue, gpsTitle, gpsTone);
    setField('sd', 'N/A', 'No device SD is connected. Host storage is shown on the Logs tab.', 'offline');
    setField('mode', state.settings.surveyMode === 'Passive' ? 'Passive' : 'Active', 'Applied survey mode', 'live');

    const battery = live && live.battery ? live.battery : null;
    let batteryValue = '—';
    let batteryTitle = 'Waiting for live battery telemetry.';
    let batteryTone = '';
    if (live) {
      if (battery && battery.present && battery.percent != null) {
        batteryValue = `${battery.percent}%${battery.charging ? ' ↑' : ''}`;
        batteryTitle = `${battery.state || 'battery'}${battery.remaining_min != null ? ` · ${battery.remaining_min} min remaining` : ''}`;
        batteryTone = battery.percent <= 20 && !battery.charging ? 'warn' : 'live';
      } else {
        batteryValue = 'N/A';
        batteryTitle = 'No battery telemetry available.';
        batteryTone = 'offline';
      }
      if (live.offline) {
        batteryValue = 'N/A';
        batteryTitle = 'Live bridge offline.';
        batteryTone = 'offline';
      }
    }
    setField('battery', batteryValue, batteryTitle, batteryTone);

    // Radio status dots (Wi-Fi / Eifi and BLE)
    const setDot = (field, on) => {
      const el = $(`[data-field="${field}"]`);
      if (!el) return;
      el.classList.toggle('is-on', Boolean(on));
      el.classList.toggle('is-off', !Boolean(on));
      el.title = on ? 'Radio on' : 'Radio off';
    };
    setDot('wifi-dot', state.settings.wifi24 === true);
    setDot('ble-dot', state.settings.ble === true);

    // Wardrive status
    const wardriveEl = $('[data-field="wardrive-status"]');
    if (wardriveEl) {
      const active = Boolean(state.draft.wardrive);
      wardriveEl.textContent = active ? 'ACTIVE' : 'INACTIVE';
      wardriveEl.classList.toggle('positive', active);
      wardriveEl.title = active ? 'Wardrive is running (GPS-tagged scan).' : 'Wardrive is stopped.';
    }

    // LoRa status
    const loraEl = $('[data-field="lora-status"]');
    if (loraEl) {
      const active = Boolean(state.draft.lora);
      loraEl.textContent = active ? 'ACTIVE' : 'INACTIVE';
      loraEl.classList.toggle('positive', active);
      loraEl.title = active ? 'LoRa is running (long-range scan).' : 'LoRa is stopped.';
    }

    // Upload status — wardride API uploads
    const uploadEl = $('[data-field="upload-status"]');
    if (uploadEl) {
      const active = Boolean(state.draft.wardrive);
      uploadEl.textContent = active ? 'ACTIVE' : 'IDLE';
      uploadEl.classList.toggle('positive', active);
      uploadEl.title = active ? 'Wardrive API uploads in progress.' : 'Wardrive API uploads idle.';
    }

    updatePageContext();
  }

  function updatePageContext() {
    const context = $('.page-context');
    if (!context) return;
    const live = state.live;
    const mode = state.settings.surveyMode === 'Passive' ? 'PASSIVE SURVEY' : 'STANDARD DISCOVERY';
    let label = `CONNECTING / LIVE BRIDGE`;
    let tone = 'is-connecting';
    let title = 'Waiting for the localhost live bridge.';
    if (live) {
      if (live.offline) {
        label = `OFFLINE / LIVE BRIDGE`;
        tone = 'is-offline';
        title = live.error ? `Live bridge offline: ${live.error}` : 'Live bridge offline.';
      } else if (live.stale) {
        label = `STALE / ${mode}`;
        tone = 'is-stale';
        title = `Last live update ${Math.round((live.age_ms || 0) / 1000)}s ago.`;
      } else {
        label = `LIVE / ${mode}`;
        tone = 'is-live';
        const wifi = state.devices.filter((device) => device.type === 'wifi').length;
        const ble = state.devices.filter((device) => device.type === 'ble').length;
        title = `Live host bridge · ${wifi} Wi-Fi / ${ble} BLE observed this session.`;
      }
    }
    context.textContent = label;
    context.className = `page-context ${tone}`;
    context.title = title;
  }

  function applyAllPresentation() {
    applyTheme();
    applyPresentation();
    applyMapLayers();
    updateStatusBar();
    renderDevices();
  }

  // ---------------------------------------------------------------------------
  // Dialogs, toast, downloads
  // ---------------------------------------------------------------------------

  let toastTimer = null;
  function toast(message) {
    const el = $('#toast');
    if (!el) return;
    el.textContent = message;
    el.hidden = false;
    if (toastTimer) clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { el.hidden = true; }, 3600);
  }

  function confirmDialog(options) {
    return new Promise((resolve) => {
      const dialog = document.createElement('dialog');
      dialog.className = 'modal';
      const titleId = 'dlg-title-' + Date.now();
      dialog.setAttribute('aria-labelledby', titleId);
      dialog.innerHTML = `<h2 id="${titleId}">${esc(options.title)}</h2>
        <p>${esc(options.message)}</p>
        <div class="modal-actions">
          <button type="button" class="button ghost" data-dialog-cancel>${esc(options.cancelLabel || 'Cancel')}</button>
          <button type="button" class="button ${options.danger ? 'danger' : 'primary'}" data-dialog-confirm>${esc(options.confirmLabel || 'Confirm')}</button>
        </div>`;
      document.body.appendChild(dialog);
      let finished = false;
      const finish = (result) => {
        if (finished) return;
        finished = true;
        if (dialog.open) dialog.close();
        dialog.remove();
        resolve(result);
      };
      dialog.querySelector('[data-dialog-cancel]').addEventListener('click', () => finish(false));
      dialog.querySelector('[data-dialog-confirm]').addEventListener('click', () => finish(true));
      dialog.addEventListener('cancel', (event) => { event.preventDefault(); finish(false); });
      dialog.addEventListener('click', (event) => { if (event.target === dialog) finish(false); });
      dialog.showModal();
      const focusTarget = options.danger ? dialog.querySelector('[data-dialog-cancel]') : dialog.querySelector('[data-dialog-confirm]');
      if (focusTarget) focusTarget.focus();
    });
  }

  function showInfoDialog(title, bodyHtml, closeLabel) {
    const dialog = document.createElement('dialog');
    dialog.className = 'modal';
    const titleId = 'info-title-' + Date.now();
    dialog.setAttribute('aria-labelledby', titleId);
    dialog.innerHTML = `<h2 id="${titleId}">${esc(title)}</h2>${bodyHtml}
      <div class="modal-actions">
        <button type="button" class="button primary" data-dialog-close>${esc(closeLabel || 'Close')}</button>
      </div>`;
    document.body.appendChild(dialog);
    const close = () => { if (dialog.open) dialog.close(); dialog.remove(); };
    dialog.querySelector('[data-dialog-close]').addEventListener('click', close);
    dialog.addEventListener('cancel', (event) => { event.preventDefault(); close(); });
    dialog.addEventListener('click', (event) => { if (event.target === dialog) close(); });
    dialog.showModal();
    dialog.querySelector('[data-dialog-close]').focus();
  }

  function downloadText(filename, text, mime) {
    try {
      const blob = new Blob([text], { type: mime || 'text/plain;charset=utf-8' });
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = filename;
      document.body.appendChild(a);
      a.click();
      a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (_) {
      toast('Download unavailable in this browser.');
    }
  }

  function sanitizedConfig() {
    const out = {};
    ALL_FIELDS.forEach((field) => {
      if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return;
      if (isSecretField(field)) return;
      out[field.id] = state.draft[field.id];
    });
    return {
      application: 'Figlicious2 WebUI',
      note: 'Credentials and secrets are intentionally omitted from this export. Values are local UI settings; hardware settings are not applied to a device by this build.',
      settings: out
    };
  }

  function importConfigFlow() {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = 'application/json,.json';
    input.style.display = 'none';
    document.body.appendChild(input);
    input.addEventListener('change', () => {
      const file = input.files && input.files[0];
      input.remove();
      if (!file) return;
      const reader = new FileReader();
      reader.onerror = () => toast('Import failed: could not read the file.');
      reader.onload = async () => {
        let parsed;
        try { parsed = JSON.parse(String(reader.result)); } catch (_) { toast('Import failed: invalid JSON.'); return; }
        const values = parsed && typeof parsed === 'object' && parsed.settings && typeof parsed.settings === 'object'
          ? parsed.settings : parsed;
        if (!values || typeof values !== 'object' || Array.isArray(values)) { toast('Import failed: unrecognised format.'); return; }
        const ok = await confirmDialog({
          title: 'Import configuration?',
          message: 'Non-secret values from the file will replace matching draft fields. Review the result and Apply when ready.',
          confirmLabel: 'Import into draft'
        });
        if (!ok) return;
        let count = 0;
        ALL_FIELDS.forEach((field) => {
          if (field.type === 'action' || field.type === 'readonly' || field.type === 'link' || isSecretField(field)) return;
          if (!Object.prototype.hasOwnProperty.call(values, field.id)) return;
          const value = values[field.id];
          if (field.type === 'toggle') {
            if (typeof value === 'boolean') { state.draft[field.id] = value; count += 1; }
          } else if (field.type === 'number' || field.type === 'range') {
            const n = Number(value);
            if (Number.isFinite(n)) { state.draft[field.id] = n; count += 1; }
          } else if (typeof value === 'string') {
            state.draft[field.id] = value;
            if (field.id === 'theme' && LABEL_TO_THEME[value]) {
              state.themePref = LABEL_TO_THEME[value];
              state.settings.theme = value;
              writeStorage(STORAGE_THEME, state.themePref);
            }
            count += 1;
          }
        });
        state.touched.clear();
        applyAllPresentation();
        renderSettings();
        syncMapControls();
        updatePending();
        toast(count ? `Loaded ${count} values into draft — review and Apply.` : 'No matching non-secret settings found.');
      };
      reader.readAsText(file);
    });
    input.click();
  }

  async function runAction(action, fieldId) {
    if (action === 'exportConfig') {
      downloadText('figlicious2-settings.json', JSON.stringify(sanitizedConfig(), null, 2), 'application/json');
      const msg = 'Configuration exported (secrets omitted).';
      const result = $(`[data-result-for="${fieldId}"]`);
      if (result) result.textContent = msg;
      toast(msg);
      return;
    }
    if (action === 'importConfig') { importConfigFlow(); return; }
    if (action === 'viewLogs') {
      const live = state.live;
      const entries = live && Array.isArray(live.logs) ? live.logs : [];
      const lines = entries.map((entry) => {
        const time = entry.t ? new Date(entry.t).toLocaleTimeString('en-US', { hour12: false }) : '--:--:--';
        return `${time}  ${String(entry.level || 'info').toUpperCase().padEnd(5)} ${entry.msg || ''}`;
      });
      const body = lines.length
        ? `<p>Live bridge log. Entries come from the localhost telemetry server, not from device firmware.</p><pre class="log-view">${esc(lines.join('\n'))}</pre>`
        : '<p>No live bridge log entries yet. Start <code>tools/live_server.py</code> and reload this page.</p>';
      showInfoDialog('Diagnostic logs', body);
      return;
    }
    if (action === 'restartDevice') {
      const ok = await confirmDialog({
        title: 'Restart device?',
        message: 'The firmware will restart and scanning will pause briefly. This static handoff is not connected to a live device.',
        confirmLabel: 'Restart',
        danger: true
      });
      if (ok) {
        const result = $(`[data-result-for="${fieldId}"]`);
        const msg = 'Restart unavailable — no live device is connected.';
        if (result) result.textContent = msg;
        toast(msg);
      }
      return;
    }
    if (action === 'factoryReset') {
      const ok = await confirmDialog({
        title: 'Factory reset?',
        message: 'All non-secret settings return to defaults, local preferences are cleared, and in-memory credentials are removed. This cannot be undone.',
        confirmLabel: 'Reset settings',
        danger: true
      });
      if (!ok) return;
      removeStorage(STORAGE_SETTINGS);
      removeStorage(STORAGE_THEME);
      state.themePref = 'light';
      state.settings = defaultSettings();
      state.settings.theme = THEME_LABELS.light;
      state.draft = clone(state.settings);
      state.touched.clear();
      state.openCategories.clear();
      state.openApis.clear();
      state.settingsSearch = '';
      const searchInput = $('#settings-search');
      if (searchInput) searchInput.value = '';
      applyAllPresentation();
      renderSettings();
      syncMapControls();
      updatePending();
      toast('Settings reset to defaults.');
      return;
    }
    if (action === 'credits') {
      showInfoDialog('Credits & licenses', `
        <p>Figlicious2 bundled WebUI handoff.</p>
        <dl class="detail-grid-modal">
          <dt>Brand artwork</dt><dd>Original FigliciousBANNER.svg, FigliciousBANNER_Dark.svg and FigliciousLOGO.svg — geometry and proportions preserved.</dd>
          <dt>UI type</dt><dd>Inter with native system sans-serif fallbacks.</dd>
          <dt>Telemetry type</dt><dd>JetBrains Mono with native system monospace fallbacks.</dd>
          <dt>Platform</dt><dd>ESP-IDF / FreeRTOS firmware; local-first WebUI served by the host telemetry bridge.</dd>
          <dt>GoodKarma</dt><dd>Passive probe-request capture and open cloned-SSID rogue AP; no captive portal, credential capture or deauthentication.</dd>
        </dl>
        <p>Third-party trademarks and service names (WiGLE, WDGWars, Wardrift) belong to their respective owners. No external network integration is connected in this local build.</p>`);
      return;
    }
  }

  async function onApiTest(apiId) {
    const api = API_BY_ID[apiId];
    if (!api) return;
    const reason = apiTestBlockReason(api, state.draft);
    if (reason) return;
    const result = $(`[data-api-result="${apiId}"]`);
    state.apiStatus[apiId] = 'Testing…';
    if (result) result.textContent = 'Testing…';
    setTimeout(() => {
      const msg = `Unavailable: the ${api.title} connection test requires a configured upload target. No credentials were sent.`;
      state.apiStatus[apiId] = msg;
      const target = $(`[data-api-result="${apiId}"]`);
      if (target) target.textContent = msg;
    }, 450);
  }

  function revealField(field) {
    if (!field) return;
    let changed = false;
    if (field.apiId && !state.openApis.has(field.apiId)) { state.openApis.add(field.apiId); changed = true; }
    if (!state.openCategories.has(field.categoryId)) { state.openCategories.add(field.categoryId); changed = true; }
    if (state.settingsSearch.trim()) { state.settingsSearch = ''; const si = $('#settings-search'); if (si) si.value = ''; changed = true; }
    if (changed) renderSettings();
    const control = $(`#in-${field.id}`) || $(`[data-field-wrap="${field.id}"] [data-setting]`);
    if (control) {
      const details = control.closest('.settings-item');
      if (details && !details.classList.contains('is-open')) {
        state.openCategories.add(field.categoryId);
        renderSettings();
        const again = $(`#in-${field.id}`) || $(`[data-field-wrap="${field.id}"] [data-setting]`);
        if (again) { again.scrollIntoView({ block: 'center' }); again.focus(); }
        return;
      }
      control.scrollIntoView({ block: 'center' });
      control.focus();
    }
  }

  function applySettings() {
    ALL_FIELDS.forEach((field) => {
      if (field.type === 'action' || field.type === 'readonly' || field.type === 'link') return;
      state.touched.add(field.id);
    });
    const invalid = ALL_FIELDS.filter((field) => validateField(field, state.draft));
    if (invalid.length) {
      const first = invalid[0];
      renderSettings();
      refreshFieldStates();
      revealField(first);
      const wrap = $(`[data-field-wrap="${first.id}"]`);
      if (wrap) wrap.scrollIntoView({ block: 'center' });
      toast(`Fix ${invalid.length === 1 ? '1 highlighted field' : invalid.length + ' highlighted fields'} before applying.`);
      return;
    }
    state.settings = clone(state.draft);
    persistSettings();
    state.touched.clear();
    applyAllPresentation();
    renderSettings();
    syncMapControls();
    updatePending();
    toast('Settings applied locally (no live device connected).');
  }

  function discardChanges() {
    state.draft = clone(state.settings);
    state.touched.clear();
    applyPresentation();
    applyMapLayers();
    renderSettings();
    syncMapControls();
    updatePending();
    toast('Changes discarded — restored the last applied values.');
  }

  async function onSettingInput(event) {
    const input = event.target.closest('[data-setting]');
    if (!input || input.disabled) return;
    const field = FIELD_BY_ID[input.dataset.setting];
    if (!field) return;
    let value;
    if (field.type === 'toggle') value = input.checked;
    else if (field.type === 'number' || field.type === 'range') value = input.value === '' ? '' : Number(input.value);
    else value = input.value;

    if (field.id === 'theme') {
      const pref = LABEL_TO_THEME[value] || 'light';
      state.themePref = pref;
      state.settings.theme = value;
      state.draft.theme = value;
      writeStorage(STORAGE_THEME, pref);
      $$('.theme-option').forEach((label) => {
        const radio = label.querySelector('input[type="radio"]');
        label.classList.toggle('is-selected', Boolean(radio && radio.checked));
      });
      applyTheme();
      updateSummaries();
      return;
    }
    if (field.id === 'allowExternalDataUploads' && value === true) {
      const ok = await confirmDialog({
        title: 'Allow external data uploads?',
        message: 'Explicit opt-in is required before any survey data could be sent to an external service. This handoff never performs network transfers; enabling this only allows configured integrations to request uploads.',
        confirmLabel: 'Allow uploads'
      });
      if (!ok) {
        input.checked = false;
        return;
      }
    }
    state.draft[field.id] = value;
    state.touched.add(field.id);
    refreshFieldStates();
    updateSummaries();
    applyPresentation();
    applyMapLayers();
    syncMapControls();
    updatePending();
    if (field.id === 'maskIdentifiers') renderDevices();
    if (field.id === 'deviceName' || field.id === 'sessionPrefix') updateFieldError(field);
    if (field.id === 'theme') applyTheme();
  }

  function onSettingsClick(event) {
    const showBtn = event.target.closest('[data-show-secret]');
    if (showBtn) {
      const id = showBtn.dataset.showSecret;
      const input = $(`#in-${id}`);
      if (!input || input.disabled) return;
      const reveal = input.type === 'password';
      input.type = reveal ? 'text' : 'password';
      showBtn.textContent = reveal ? 'Hide' : 'Show';
      showBtn.setAttribute('aria-pressed', reveal ? 'true' : 'false');
      const field = FIELD_BY_ID[id];
      showBtn.setAttribute('aria-label', `${reveal ? 'Hide' : 'Show'} ${field ? field.label : 'value'}`);
      return;
    }
    const categoryToggle = event.target.closest('[data-category-toggle]');
    if (categoryToggle) {
      const id = categoryToggle.dataset.categoryToggle;
      const open = !state.openCategories.has(id);
      if (open) state.openCategories.add(id); else state.openCategories.delete(id);
      const item = categoryToggle.closest('.settings-item');
      if (item) {
        item.classList.toggle('is-open', open);
        const panel = item.querySelector('.accordion-panel');
        categoryToggle.setAttribute('aria-expanded', open ? 'true' : 'false');
        if (panel) {
          panel.setAttribute('aria-hidden', open ? 'false' : 'true');
          if (open) panel.removeAttribute('inert'); else panel.setAttribute('inert', '');
        }
      }
      updateExpandAllLabel();
      return;
    }
    const apiToggle = event.target.closest('[data-api-toggle]');
    if (apiToggle) {
      const id = apiToggle.dataset.apiToggle;
      const open = !state.openApis.has(id);
      if (open) state.openApis.add(id); else state.openApis.delete(id);
      const item = apiToggle.closest('.api-item');
      if (item) {
        item.classList.toggle('is-open', open);
        const panel = item.querySelector('.accordion-panel');
        apiToggle.setAttribute('aria-expanded', open ? 'true' : 'false');
        if (panel) {
          panel.setAttribute('aria-hidden', open ? 'false' : 'true');
          if (open) panel.removeAttribute('inert'); else panel.setAttribute('inert', '');
        }
      }
      return;
    }
    const apiTest = event.target.closest('[data-api-test]');
    if (apiTest) {
      if (!apiTest.disabled) onApiTest(apiTest.dataset.apiTest);
      return;
    }
    const actionBtn = event.target.closest('[data-action]');
    if (actionBtn) {
      const wrap = actionBtn.closest('[data-field-wrap]');
      runAction(actionBtn.dataset.action, wrap ? wrap.dataset.fieldWrap : '');
      return;
    }
  }

  // ---------------------------------------------------------------------------
  // Live telemetry rendering
  // ---------------------------------------------------------------------------

  function formatNumber(n) {
    const value = Number(n);
    return Number.isFinite(value) ? value.toLocaleString('en-US') : '0';
  }

  function signalPercent(rssi) {
    if (rssi == null || !Number.isFinite(Number(rssi))) return 0;
    return Math.max(4, Math.min(100, Math.round(((Number(rssi) + 95) / 60) * 100)));
  }

  function maskedAddress(device) {
    if (!device.address) return '—';
    if (!state.settings.maskIdentifiers) return device.address;
    return device.address.slice(0, 5) + ':••:••:••:••';
  }

  function wifiCount() { return state.devices.filter((d) => d.type === 'wifi').length; }
  function bleCount() { return state.devices.filter((d) => d.type === 'ble').length; }

  function formatDuration(totalSeconds) {
    const seconds = Math.max(0, Math.floor(Number(totalSeconds) || 0));
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = seconds % 60;
    return [hours, minutes, secs].map((part) => String(part).padStart(2, '0')).join(':');
  }

  function formatBytes(bytes) {
    const value = Number(bytes);
    if (!Number.isFinite(value) || value < 0) return '—';
    if (value < 1024) return `${Math.round(value)} B`;
    if (value < 1024 * 1024) return `${(value / 1024).toFixed(1)} KB`;
    if (value < 1024 * 1024 * 1024) return `${(value / (1024 * 1024)).toFixed(1)} MB`;
    return `${(value / (1024 * 1024 * 1024)).toFixed(1)} GB`;
  }

  function formatDistance(meters) {
    const value = Number(meters);
    if (!Number.isFinite(value) || value <= 0) return '—';
    return value >= 1000 ? `${(value / 1000).toFixed(2)} km` : `${Math.round(value)} m`;
  }

  function formatCoord(lat, lon) {
    if (!Number.isFinite(Number(lat)) || !Number.isFinite(Number(lon))) return 'NO GNSS FIX';
    const latValue = Number(lat);
    const lonValue = Number(lon);
    return `${Math.abs(latValue).toFixed(5)}° ${latValue >= 0 ? 'N' : 'S'} / ${Math.abs(lonValue).toFixed(5)}° ${lonValue >= 0 ? 'E' : 'W'}`;
  }

  function securityBucket(security) {
    const value = String(security || '');
    if (/open/i.test(value)) return 'Open';
    if (/wpa3/i.test(value)) return 'WPA3';
    if (/wpa2/i.test(value)) return 'WPA2';
    return 'WPA2';
  }

  function updateActivityChart(live) {
    const rows = live && Array.isArray(live.activity) ? live.activity : [];
    const wifiLine = $('.activity-chart [data-series="wifi"]');
    const bleLine = $('.activity-chart [data-series="ble"]');
    if (!wifiLine || !bleLine) return;
    if (rows.length < 2) {
      wifiLine.setAttribute('points', '');
      bleLine.setAttribute('points', '');
      return;
    }
    const maxValue = Math.max(1, ...rows.map((row) => row.wifi), ...rows.map((row) => row.ble));
    const x0 = 8;
    const x1 = 412;
    const y0 = 164;
    const height = 132;
    const project = (value, index) => {
      const x = x0 + (index * (x1 - x0)) / (rows.length - 1);
      const y = y0 - (Number(value) / maxValue) * height;
      return `${x.toFixed(1)},${y.toFixed(1)}`;
    };
    wifiLine.setAttribute('points', rows.map((row, index) => project(row.wifi, index)).join(' '));
    bleLine.setAttribute('points', rows.map((row, index) => project(row.ble, index)).join(' '));
  }

  function updateOverview(live) {
    const snapshot = live || state.live;
    const total = state.devices.length;
    const setCount = (key, value) => {
      $$(`[data-count="${key}"]`).forEach((el) => { el.textContent = formatNumber(value); });
    };
    setCount('wifi', wifiCount());
    setCount('ble', bleCount());
    setCount('all', total);
    setCount('wifiChip', wifiCount());
    setCount('bleChip', bleCount());

    const wifiDevices = state.devices.filter((d) => d.type === 'wifi');
    const bands = {
      '2.4 GHz': wifiDevices.filter((d) => d.band === '2.4 GHz').length,
      '5 GHz': wifiDevices.filter((d) => d.band === '5 GHz').length
    };
    const security = { WPA2: 0, WPA3: 0, Open: 0 };
    wifiDevices.forEach((device) => { security[securityBucket(device.security)] += 1; });
    const updateBarCard = (heading, map) => {
      const cards = $$('#page-overview .distribution-grid .card');
      const card = cards.find((c) => (c.querySelector('h2') || {}).textContent === heading);
      if (!card) return;
      $$('.bar-row', card).forEach((row) => {
        const label = row.querySelector('span').textContent.trim();
        if (!Object.prototype.hasOwnProperty.call(map, label)) return;
        const pct = wifiDevices.length ? Math.round((map[label] / wifiDevices.length) * 100) : 0;
        const bar = row.querySelector('.bar i');
        const num = row.querySelector('b');
        if (bar) bar.style.width = pct + '%';
        if (num) num.textContent = wifiDevices.length ? pct + '%' : '—';
      });
    };
    updateBarCard('Band distribution', bands);
    updateBarCard('Network security', security);

    const activeWifi = wifiDevices.filter((device) => device.active).length;
    const activeBle = state.devices.filter((device) => device.type === 'ble' && device.active).length;
    const wifiMeta = $('[data-field="wifi-meta"]');
    if (wifiMeta) {
      wifiMeta.innerHTML = snapshot
        ? `<span class="positive">${formatNumber(activeWifi)}</span> active · ${formatNumber(wifiDevices.length)} session`
        : 'Waiting for live scan';
    }
    const bleMeta = $('[data-field="ble-meta"]');
    if (bleMeta) {
      bleMeta.innerHTML = snapshot
        ? `<span class="positive">${formatNumber(activeBle)}</span> active · ${formatNumber(bleCount())} session`
        : 'Waiting for live scan';
    }

    const distance = $('[data-field="distance"]');
    if (distance) distance.textContent = snapshot ? formatDistance(snapshot.distance_m) : '—';
    const distanceMeta = $('[data-field="distance-meta"]');
    if (distanceMeta) {
      const geo = snapshot && snapshot.geo;
      if (snapshot && geo && geo.available && geo.speed != null) {
        distanceMeta.textContent = `${(geo.speed * 3.6).toFixed(1)} km/h live`;
      } else {
        distanceMeta.textContent = snapshot ? 'No live speed' : 'No live GNSS';
      }
    }

    const session = $('[data-field="session"]');
    if (session) session.textContent = snapshot && snapshot.session ? formatDuration(snapshot.session.elapsed_s) : '—';
    const sessionMeta = $('[data-field="session-meta"]');
    if (sessionMeta) {
      const stateLabel = !snapshot ? 'Connecting' : snapshot.offline ? 'Offline' : snapshot.stale ? 'Stale' : 'Live';
      sessionMeta.className = `stat-meta ${snapshot && !snapshot.offline && !snapshot.stale ? 'positive' : ''}`.trim();
      sessionMeta.innerHTML = `<span class="status-dot"></span>${esc(stateLabel)}`;
    }

    const recent = state.devices.slice().sort((a, b) => {
      const ar = a.rssi == null ? -999 : a.rssi;
      const br = b.rssi == null ? -999 : b.rssi;
      return br - ar;
    }).slice(0, 3);
    const list = $('#page-overview .discovery-list');
    if (list) {
      if (!recent.length) {
        list.innerHTML = `<li class="empty-state">${snapshot && !snapshot.offline ? 'No live discoveries yet. Waiting for a scan.' : 'Live bridge offline. Start tools/live_server.py.'}</li>`;
      } else {
        list.innerHTML = recent.map((d) => {
          const icon = d.type === 'wifi' ? '#i-wifi' : '#i-bluetooth';
          const meta = d.type === 'wifi'
            ? `${d.band} / CH ${d.channel} / ${d.security || '—'}`
            : `BLE / ${d.connected ? 'connected' : 'known to host'}`;
          const rssiLabel = d.rssi == null ? '—' : `${d.rssi} dBm`;
          const signalClass = d.rssi == null ? 'signal-weak' : (d.rssi >= -60 ? '' : (d.rssi >= -80 ? 'signal-amber' : 'signal-weak'));
          return `<li>
            <svg class="icon" aria-hidden="true"><use href="${icon}"/></svg>
            <div class="discovery-name"><b>${esc(d.name)}</b><span>${esc(meta)}</span></div>
            <div class="discovery-rssi"><b>${esc(rssiLabel)}</b><span class="signal" aria-hidden="true"><i class="${signalClass}" style="width:${signalPercent(d.rssi)}%"></i></span></div>
          </li>`;
        }).join('');
      }
    }
    updateActivityChart(snapshot);
  }

  function deviceMeta(device) {
    if (device.type === 'wifi') {
      return [
        device.band || 'Unknown band',
        device.channel ? `CH ${device.channel}` : null,
        device.security || 'Security unknown'
      ].filter(Boolean).join(' / ');
    }
    return `BLE / ${device.connected ? 'connected' : 'host-known'}`;
  }

  function deviceRowHtml(device) {
    const icon = device.type === 'wifi' ? '#i-wifi' : '#i-bluetooth';
    const openBadge = device.open ? '<span class="device-open-badge">OPEN</span>' : '';
    const typeLabel = device.type === 'wifi' ? 'Wi-Fi' : 'BLE';
    const rssi = device.rssi == null ? null : Number(device.rssi);
    const signalClass = rssi == null ? 'signal-weak' : (rssi >= -60 ? '' : (rssi >= -80 ? 'signal-amber' : 'signal-weak'));
    const rssiLabel = rssi == null ? 'No RSSI' : `${rssi} dBm`;
    return `<li class="device-row">
      <button type="button" class="device-button" data-device-id="${esc(device.id)}" aria-label="${esc(`${device.name}, ${typeLabel}, ${rssiLabel}. Open details`)}">
        <svg class="icon" aria-hidden="true"><use href="${icon}"/></svg>
        <span class="device-main">
          <span class="device-name">${esc(device.name)}${openBadge}</span>
          <span class="device-meta">${esc(deviceMeta(device))}</span>
        </span>
        <span class="device-rssi">
          <span>${esc(rssiLabel)}</span>
          <span class="signal" aria-hidden="true"><i class="${signalClass}" style="width:${signalPercent(rssi)}%"></i></span>
        </span>
      </button>
    </li>`;
  }

  function renderDevices() {
    const list = $('#device-list');
    if (!list) return;
    const query = state.deviceSearch.trim().toLowerCase();
    const filtered = state.devices.filter((device) => {
      if (state.deviceFilter === 'wifi' && device.type !== 'wifi') return false;
      if (state.deviceFilter === 'ble' && device.type !== 'ble') return false;
      if (!query) return true;
      const haystack = [device.name, device.address, device.vendor, device.security, device.band, device.type].join(' ').toLowerCase();
      return haystack.includes(query);
    }).sort((a, b) => {
      const ar = a.rssi == null ? -999 : Number(a.rssi);
      const br = b.rssi == null ? -999 : Number(b.rssi);
      return br - ar;
    });
    state.filteredDevices = filtered;
    const visible = filtered.slice(0, state.deviceVisibleCount);
    list.innerHTML = visible.map(deviceRowHtml).join('');
    const empty = $('#device-empty');
    if (empty) {
      empty.hidden = filtered.length !== 0;
      if (!state.live) empty.textContent = 'Connecting to the live bridge…';
      else if (state.live.offline) empty.textContent = 'Live bridge offline. Start tools/live_server.py, then reload.';
      else if (state.live.stale) empty.textContent = 'Live data is stale. Waiting for the bridge to respond.';
      else if (state.devices.length === 0) empty.textContent = 'No live devices yet. Waiting for a bridge scan.';
      else empty.textContent = 'No devices match this search or filter.';
    }
    const moreRow = $('#device-more-row');
    const moreButton = $('#load-more');
    if (moreRow && moreButton) {
      moreRow.hidden = filtered.length <= state.deviceVisibleCount;
      const remaining = Math.max(0, filtered.length - state.deviceVisibleCount);
      moreButton.textContent = remaining > 0 ? `Load ${Math.min(40, remaining)} more (${formatNumber(remaining)} remaining)` : 'Load more devices';
    }
  }

  function formatClock(ms) {
    if (!ms || !Number.isFinite(Number(ms))) return '—';
    return new Date(Number(ms)).toLocaleTimeString('en-US', { hour12: false });
  }

  function openDeviceInspector(deviceId) {
    const device = state.devices.find((d) => d.id === deviceId);
    if (!device) return;
    const history = (device.history || []).filter((value) => Number.isFinite(Number(value)));
    const points = history.map((value, index) => {
      const x = 10 + (index * 280) / Math.max(1, history.length - 1);
      const clamped = Math.max(-100, Math.min(-30, Number(value)));
      const y = 10 + ((clamped + 30) / -70) * 80;
      return `${x.toFixed(1)},${y.toFixed(1)}`;
    }).join(' ');
    const typeLabel = device.type === 'wifi' ? 'Wi-Fi' : 'Bluetooth LE';
    const location = Number.isFinite(Number(device.lat)) && Number.isFinite(Number(device.lon))
      ? `${formatCoord(device.lat, device.lon)}${device.accuracy != null ? ` · ±${Math.round(Number(device.accuracy))} m` : ''}`
      : 'No position captured';
    const rssiLabel = device.rssi == null ? 'Not reported' : `${device.rssi} dBm`;
    const historyNote = history.length >= 2
      ? `Live signal history (${history.length} samples)`
      : history.length === 1
        ? 'Live signal history (1 sample — collecting)'
        : 'No signal history yet';
    const historyBlock = history.length >= 2
      ? `<svg class="signal-history" viewBox="0 0 300 100" role="img" aria-label="Live signal history for ${esc(device.name)}">
          <line class="axis" x1="10" y1="50" x2="290" y2="50"/>
          <polyline class="trace" points="${points}"/>
        </svg>`
      : '<p class="empty-state">Signal history appears after two live observations.</p>';
    const body = `
      <p>Live observation from ${device.type === 'wifi' ? 'the host CoreWLAN scan' : 'host Bluetooth inventory'}${device.source ? ` (${esc(device.source)})` : ''}. Positions use the browser fix current when the observation was recorded.</p>
      <dl class="detail-grid-modal">
        <dt>Type</dt><dd>${esc(typeLabel)}</dd>
        <dt>Address</dt><dd>${esc(maskedAddress(device))}</dd>
        <dt>Vendor</dt><dd>${esc(device.vendor || '—')}</dd>
        <dt>Band / channel</dt><dd>${esc(device.band || 'Unknown')}${device.channel ? ' / CH ' + esc(device.channel) : ''}</dd>
        <dt>Security</dt><dd>${esc(device.security || 'Not applicable')}</dd>
        <dt>RSSI</dt><dd>${esc(rssiLabel)}</dd>
        <dt>First seen</dt><dd>${esc(formatClock(device.firstSeen))}</dd>
        <dt>Last seen</dt><dd>${esc(device.seen || formatClock(device.lastSeen))}</dd>
        <dt>Position at capture</dt><dd>${esc(location)}</dd>
      </dl>
      <p class="field-label">${esc(historyNote)}</p>
      ${historyBlock}`;
    showInfoDialog(device.name, body);
  }

  function createDeviceLoadMore() {
    const list = $('#device-list');
    if (!list || $('#device-more-row')) return;
    const row = document.createElement('div');
    row.className = 'load-more-row';
    row.id = 'device-more-row';
    row.hidden = true;
    row.innerHTML = '<button type="button" class="button ghost" id="load-more">Load more devices</button>';
    list.insertAdjacentElement('afterend', row);
    $('#load-more').addEventListener('click', () => {
      state.deviceVisibleCount += 40;
      renderDevices();
    });
  }

  // ---------------------------------------------------------------------------
  // Map interaction
  // ---------------------------------------------------------------------------

  function zoomMap(preview, delta) {
    const svg = $('.map-svg', preview);
    if (!svg) return;
    const current = Number(svg.dataset.zoom || '1');
    const next = Math.max(1, Math.min(2.25, Math.round((current + delta * 0.25) * 100) / 100));
    svg.dataset.zoom = String(next);
    svg.style.transform = next > 1 ? `scale(${next})` : '';
    const buttons = $$('.map-controls button', preview);
    if (buttons[0]) buttons[0].disabled = next >= 2.25;
    if (buttons[1]) buttons[1].disabled = next <= 1;
  }

  function setupMaps() {
    $$('.map-preview').forEach((preview) => {
      $$('.map-markers circle', preview).forEach((circle) => {
        if (!circle.classList.contains('marker-ble') && !circle.classList.contains('marker-open') && !circle.classList.contains('marker-fix')) {
          circle.classList.add('marker-wifi');
        }
      });
      const controls = $('.map-controls', preview);
      if (!controls) return;
      controls.removeAttribute('aria-hidden');
      const buttons = $$('button', controls);
      buttons.forEach((button, index) => {
        button.removeAttribute('tabindex');
        button.type = 'button';
        button.setAttribute('aria-label', index === 0 ? 'Zoom in' : 'Zoom out');
        button.addEventListener('click', () => zoomMap(preview, index === 0 ? 1 : -1));
      });
      if (buttons[1]) buttons[1].disabled = true;
    });
    const mapCheckboxes = $$('#page-map .toggle-grid .switch-row input');
    const ids = ['showWifiMarkers', 'showBleMarkers', 'showSurveyRoute', 'clusterMarkers', 'followLocation'];
    mapCheckboxes.forEach((input, index) => {
      const id = ids[index];
      if (!id) return;
      input.dataset.setting = id;
      input.id = `map-${id}`;
      const label = input.closest('.switch-row');
      if (label) label.htmlFor = `map-${id}`;
    });
    const grid = $('#page-map .toggle-grid');
    if (grid) grid.addEventListener('input', (event) => {
      if (event.target.closest('[data-setting]')) onSettingInput(event);
    });
  }

  function applyMapFilter() {
    $$('[data-map-filter]').forEach((button) => {
      const active = button.dataset.mapFilter === state.mapFilter;
      button.classList.toggle('is-active', active);
      button.setAttribute('aria-pressed', active ? 'true' : 'false');
    });
    const preview = $('#page-map .map-preview');
    if (preview) preview.setAttribute('data-filter', state.mapFilter);
  }

  function syncMapControls() {
    const ids = ['showWifiMarkers', 'showBleMarkers', 'showSurveyRoute', 'clusterMarkers', 'followLocation'];
    ids.forEach((id) => {
      const input = $(`#map-${id}`);
      if (!input) return;
      const field = FIELD_BY_ID[id];
      const reason = field ? disabledReason(field, state.draft) : null;
      input.checked = Boolean(state.draft[id]);
      input.disabled = Boolean(reason);
      input.title = reason || '';
    });
  }

  function applyMapLayers() {
    $$('.map-preview').forEach((preview) => {
      preview.classList.toggle('hide-wifi', !state.draft.showWifiMarkers);
      preview.classList.toggle('hide-ble', !state.draft.showBleMarkers);
      preview.classList.toggle('hide-route', !state.draft.showSurveyRoute);
    });
  }

  // ---------------------------------------------------------------------------
  // Local survey exports
  // ---------------------------------------------------------------------------

  function bindLogs() {
    $$('.format-button').forEach((button) => button.addEventListener('click', () => {
      const maps = window.FigliciousMap;
      if (!maps) { toast('Map data is not ready.'); return; }
      const label = button.textContent.trim();
      if (label.includes('WiGLE')) downloadText('figlicious2-wigle.csv', maps.exportWigle(), 'text/csv;charset=utf-8');
      else if (label.includes('GeoJSON')) downloadText('figlicious2.geojson', maps.exportGeoJson(), 'application/geo+json;charset=utf-8');
      else downloadText('figlicious2.gpx', maps.exportGpx(), 'application/gpx+xml;charset=utf-8');
      toast(`Exported local ${label} survey data.`);
    }));
    $$('.session-list .text-button').forEach((button) => button.addEventListener('click', () => {
      window.location.href = '/api/session.csv';
    }));
  }

  // ---------------------------------------------------------------------------
  // Navigation
  // ---------------------------------------------------------------------------

  const TABS = ['overview', 'map', 'devices', 'logs', 'settings'];
  const TAB_TITLES = {
    overview: 'Overview',
    map: 'Map',
    devices: 'Devices',
    logs: 'Logs',
    settings: 'Settings'
  };

  function activateTab(tab, options) {
    const opts = options || {};
    if (!TABS.includes(tab)) tab = 'overview';
    if (state.activeTab && state.activeTab !== tab) {
      state.tabScroll[state.activeTab] = window.scrollY || 0;
    }
    state.activeTab = tab;
    $$('#main .page').forEach((section) => {
      section.hidden = section.dataset.page !== tab;
    });
    $$('.app-nav .nav-item').forEach((button) => {
      const active = button.dataset.tab === tab;
      button.classList.toggle('is-active', active);
      if (active) button.setAttribute('aria-current', 'page');
      else button.removeAttribute('aria-current');
    });
    const title = $('#page-title');
    if (title) title.textContent = TAB_TITLES[tab];
    document.title = `${TAB_TITLES[tab]} — Figlicious2`;
    updatePageContext();
    updatePending();
    if (opts.updateHash !== false) {
      const hash = '#' + tab;
      if (window.location.hash !== hash) {
        try { window.history.replaceState(null, '', hash); } catch (_) { window.location.hash = tab; }
      }
    }
    const targetScroll = opts.focusMain === false ? 0 : (state.tabScroll[tab] || 0);
    window.requestAnimationFrame(() => {
      window.scrollTo({ top: targetScroll, behavior: 'auto' });
      if (window.FigliciousMap) FigliciousMap.resize();
      if (opts.focusMain !== false) {
        const main = $('#main');
        if (main) main.focus({ preventScroll: true });
      }
    });
  }

  // ---------------------------------------------------------------------------
  // Initialization
  // ---------------------------------------------------------------------------

  function bindGlobalEvents() {
    const nav = $('.app-nav');
    if (nav) {
      nav.addEventListener('click', (event) => {
        const button = event.target.closest('[data-tab]');
        if (button) activateTab(button.dataset.tab);
      });
    }
    $$('[data-go]').forEach((button) => {
      button.addEventListener('click', () => activateTab(button.dataset.go));
    });

    // ---------- Opening view quick action buttons ----------
    const actionGrid = $('#page-overview .action-grid');
    if (actionGrid) {
      actionGrid.addEventListener('click', (event) => {
        const btn = event.target.closest('[data-action]');
        if (!btn) return;
        const action = btn.dataset.action;
        if (action === 'wifi') {
          toggleRadio('wifi24', btn);
        } else if (action === 'ble') {
          toggleRadio('ble', btn);
        } else if (action === 'edrone-home') {
          btn.classList.add('is-active');
          setTimeout(() => btn.classList.remove('is-active'), 200);
          toast('eDrone Home — return to launch point.');
        } else if (action === 'game-time') {
          btn.classList.add('is-active');
          setTimeout(() => btn.classList.remove('is-active'), 200);
          toast('Game Time mode engaged.');
        } else if (action === 'wardrive') {
          toggleWardrive(btn);
        } else if (action === 'lora') {
          toggleLora(btn);
        }
      });
    }

    // ---------- Status row toggle dots (click to activate/deactivate) ----------
    const statusRow = $('.status-row');
    if (statusRow) {
      statusRow.addEventListener('click', (event) => {
        const toggle = event.target.closest('.status-toggle');
        if (!toggle) return;
        const action = toggle.dataset.action;
        if (action === 'wifi24' || action === 'ble') {
          // Find the matching action-grid button and click it to keep state in sync
          const gridBtn = $(`#page-overview .action-grid [data-action="${action}"]`);
          if (gridBtn) gridBtn.click();
        }
      });
      statusRow.addEventListener('keydown', (event) => {
        if (event.key === 'Enter' || event.key === ' ') {
          event.preventDefault();
          const toggle = event.target.closest('.status-toggle');
          if (!toggle) return;
          const action = toggle.dataset.action;
          if (action === 'wifi24' || action === 'ble') {
            const gridBtn = $(`#page-overview .action-grid [data-action="${action}"]`);
            if (gridBtn) gridBtn.click();
          }
        }
      });
    }

    function toggleRadio(fieldId, btn) {
      const current = Boolean(state.draft[fieldId]);
      const next = !current;
      state.draft[fieldId] = next;
      state.settings[fieldId] = next;
      state.touched.add(fieldId);
      btn.classList.toggle('is-active', next);
      btn.setAttribute('aria-pressed', next ? 'true' : 'false');
      updatePending();
      updateStatusBar();
      applyPresentation();
      applyMapLayers();
    }

    function toggleWardrive(btn) {
      const active = btn.classList.toggle('is-active');
      state.draft.wardrive = active;
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
      updateStatusBar();
      toast(active ? 'Wardrive started — GPS-tagged scan.' : 'Wardrive stopped.');
    }

    function toggleLora(btn) {
      const active = btn.classList.toggle('is-active');
      state.draft.lora = active;
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
      updateStatusBar();
      toast(active ? 'LoRa started — long-range scan.' : 'LoRa stopped.');
    }

    const settingsSearch = $('#settings-search');
    if (settingsSearch) {
      settingsSearch.addEventListener('input', () => {
        state.settingsSearch = settingsSearch.value;
        renderSettings();
      });
      settingsSearch.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && settingsSearch.value) {
          settingsSearch.value = '';
          state.settingsSearch = '';
          renderSettings();
        }
      });
    }
    const expandAll = $('#expand-all');
    if (expandAll) {
      expandAll.addEventListener('click', () => {
        const allOpen = SETTINGS_SCHEMA.every((c) => state.openCategories.has(c.id));
        if (allOpen) state.openCategories.clear();
        else SETTINGS_SCHEMA.forEach((c) => state.openCategories.add(c.id));
        $$('#settings-list .settings-item').forEach((item) => {
          const id = item.dataset.category;
          const open = state.openCategories.has(id);
          item.classList.toggle('is-open', open);
          const trigger = item.querySelector('[data-category-toggle]');
          const panel = item.querySelector('.accordion-panel');
          if (trigger) trigger.setAttribute('aria-expanded', open ? 'true' : 'false');
          if (panel) {
            panel.setAttribute('aria-hidden', open ? 'false' : 'true');
            if (open) panel.removeAttribute('inert'); else panel.setAttribute('inert', '');
          }
        });
        updateExpandAllLabel();
      });
    }
    const settingsList = $('#settings-list');
    if (settingsList) {
      settingsList.addEventListener('input', onSettingInput);
      settingsList.addEventListener('click', onSettingsClick);
    }
    const apply = $('#apply');
    if (apply) apply.addEventListener('click', applySettings);
    const discard = $('#discard');
    if (discard) discard.addEventListener('click', discardChanges);

    const deviceSearch = $('#device-search');
    if (deviceSearch) {
      deviceSearch.addEventListener('input', () => {
        state.deviceSearch = deviceSearch.value;
        state.deviceVisibleCount = 40;
        renderDevices();
      });
    }
    $$('[data-device-filter]').forEach((button) => {
      button.addEventListener('click', () => {
        state.deviceFilter = button.dataset.deviceFilter;
        state.deviceVisibleCount = 40;
        $$('[data-device-filter]').forEach((b) => {
          const active = b.dataset.deviceFilter === state.deviceFilter;
          b.classList.toggle('is-active', active);
          b.setAttribute('aria-pressed', active ? 'true' : 'false');
        });
        renderDevices();
      });
    });
    const deviceList = $('#device-list');
    if (deviceList) {
      deviceList.addEventListener('click', (event) => {
        const button = event.target.closest('[data-device-id]');
        if (button) openDeviceInspector(button.dataset.deviceId);
      });
    }

    $$('[data-map-filter]').forEach((button) => {
      button.addEventListener('click', () => {
        state.mapFilter = button.dataset.mapFilter;
        applyMapFilter();
      });
    });

    bindLogs();
    const mapExport = $('#map-export');
    if (mapExport) {
      mapExport.addEventListener('click', () => {
        downloadText('figlicious2-map.geojson', window.FigliciousMap ? FigliciousMap.exportGeoJson() : '{"type":"FeatureCollection","features":[]}', 'application/geo+json;charset=utf-8');
        toast('Exported local survey map data.');
      });
    }

    if (window.matchMedia) {
      const media = window.matchMedia('(prefers-color-scheme: dark)');
      const listener = () => { if (state.themePref === 'system') applyTheme(); };
      if (media.addEventListener) media.addEventListener('change', listener);
      else if (media.addListener) media.addListener(listener);
    }

    window.addEventListener('hashchange', () => {
      const tab = (window.location.hash || '').replace(/^#/, '');
      if (TABS.includes(tab) && tab !== state.activeTab) activateTab(tab, { updateHash: false });
    });
  }

  function populateMapMarkers() {
    $$('.map-preview .map-svg').forEach((svg, svgIndex) => {
      const markers = $('.map-markers', svg);
      const viewBox = svg.viewBox && svg.viewBox.baseVal ? svg.viewBox.baseVal : { width: 600, height: 360 };
      if (!markers || markers.dataset.populated) return;
      markers.dataset.populated = 'true';
      let seed = 0x2f6e2b1 + svgIndex * 977;
      const rnd = () => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return seed / 4294967296; };
      const w = viewBox.width || 600;
      const h = viewBox.height || 360;
      for (let i = 0; i < 34; i += 1) {
        const x = (0.04 + rnd() * 0.92) * w;
        const y = (0.06 + rnd() * 0.88) * h;
        const pick = rnd();
        const cls = pick < 0.7 ? 'marker-wifi' : (pick < 0.92 ? 'marker-ble' : 'marker-open');
        const c = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
        c.setAttribute('cx', x.toFixed(1));
        c.setAttribute('cy', y.toFixed(1));
        c.setAttribute('r', pick < 0.92 ? '3.2' : '3.8');
        c.setAttribute('class', cls);
        markers.insertBefore(c, markers.firstChild);
      }
    });
  }

  function init() {
    state.devices = [];
    applyTheme();
    createDeviceLoadMore();
    setupMaps();
    renderSettings();
    syncMapControls();
    applyMapLayers();
    applyMapFilter();
    applyPresentation();
    updateOverview();
    renderDevices();
    updatePending();
    updateStatusBar();
    bindGlobalEvents();
    if (window.FigliciousLive) {
      FigliciousLive.subscribe((snapshot) => {
        state.live = snapshot;
        state.devices = snapshot.devices || [];
        updateStatusBar();
        updateOverview(snapshot);
        renderDevices();
      });
      FigliciousLive.start();
    }
    const hashTab = (window.location.hash || '').replace(/^#/, '');
    activateTab(TABS.includes(hashTab) ? hashTab : 'overview', { updateHash: false, focusMain: false });
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
})();
