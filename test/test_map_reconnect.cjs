const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

const created = [];
const listeners = {};
const elements = new Map();
for (const id of ['map-region', 'map-survey', 'map-state', 'map-playback']) {
  elements.set(id, { value: '', textContent: '', add() {}, addEventListener() {} });
}
class FakeMap {
  constructor(options) { this.options = options; created.push(this); }
  addControl() {}
  on() {}
  remove() {}
  isStyleLoaded() { return false; }
  getCenter() { return { toArray: () => this.options.center }; }
  getZoom() { return this.options.zoom; }
  resize() {}
}
const maplibregl = { Map: FakeMap, NavigationControl: class {} };
const snapshot = {
  track: [{ lon: 20, lat: 10, t: Date.now() - 1000 }, { lon: 20.01, lat: 10.01, t: Date.now() }],
  devices: [{ type: 'wifi', name: 'Observed', address: '00:11:22:33:44:55', lat: 10, lon: 20 }],
  geo: { available: true, stale: false, lat: 10, lon: 20 }
};
const window = { maplibregl, addEventListener: (name, fn) => { listeners[name] = fn; } };
const context = {
  window, maplibregl, navigator: { onLine: false },
  document: { readyState: 'complete', querySelectorAll: () => [], getElementById: (id) => elements.get(id) || null },
  FigliciousLive: { subscribe: (fn) => fn(snapshot) },
  fetch: async (url) => ({ json: async () => url === '/api/maps' ? { regions: [] } : { sessions: [] } }),
  Option: class {}, setInterval: () => 1, clearInterval: () => {}, console, Date
};
window.FigliciousLive = context.FigliciousLive;
vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../web/map.js'), 'utf8'), context);
const tick = () => new Promise((resolve) => setImmediate(resolve));
(async () => {
  await tick(); await tick();
  assert.equal(created.length, 2);
  assert.equal(Object.keys(created[0].options.style.sources).length, 0);
  const before = JSON.parse(window.FigliciousMap.exportGeoJson());
  assert.equal(before.features.length, 2);
  context.navigator.onLine = true;
  listeners.online();
  await tick(); await tick();
  assert.equal(created.length, 4);
  assert.deepEqual(Array.from(created[2].options.style.sources.osmOnline.tiles),
    ['https://tile.openstreetmap.org/{z}/{x}/{y}.png']);
  assert.deepEqual(JSON.parse(window.FigliciousMap.exportGeoJson()), before);
  console.log('map reconnect: offline overlays preserved and online basemap selected');
})().catch((error) => { console.error(error); process.exitCode = 1; });
