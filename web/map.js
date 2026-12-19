/* Local survey overlays with PMTiles and interactive online OSM fallback. */
(() => {
  'use strict';
  const $ = (selector) => document.querySelector(selector);
  const empty = { type: 'FeatureCollection', features: [] };
  const view = { maps: [], live: null, survey: null, region: '', filter: 'all', follow: true,
    playing: false, playIndex: 0, timer: null, onlineTileError: false,
    onlineTileLoaded: false, initToken: 0 };
  const byId = (id) => document.getElementById(id);
  const pendingScripts = new Map();
  function loadScript(url) {
    if (pendingScripts.has(url)) return pendingScripts.get(url);
    const promise = new Promise((resolve, reject) => {
      const script = document.createElement('script');
      script.src = url;
      script.onload = resolve;
      script.onerror = () => reject(new Error(`Could not load ${url}`));
      document.head.appendChild(script);
    });
    pendingScripts.set(url, promise);
    promise.catch(() => pendingScripts.delete(url));
    return promise;
  }
  async function ensureLibraries(needPmtiles) {
    if (!window.maplibregl && navigator.onLine) {
      const css = document.createElement('link');
      css.rel = 'stylesheet';
      css.href = 'https://unpkg.com/maplibre-gl@6.22.0/dist/maplibre-gl.css';
      document.head.appendChild(css);
      await loadScript('https://unpkg.com/maplibre-gl@6.22.0/dist/maplibre-gl.js');
    }
    if (needPmtiles && !window.pmtiles && navigator.onLine)
      await loadScript('https://unpkg.com/pmtiles@3.2.0/dist/pmtiles.js');
    return Boolean(window.maplibregl && (!needPmtiles || window.pmtiles));
  }
  const validPoint = (coordinates) => Array.isArray(coordinates) && coordinates.length === 2 &&
    Number.isFinite(coordinates[0]) && Number.isFinite(coordinates[1]) &&
    Math.abs(coordinates[0]) <= 180 && Math.abs(coordinates[1]) <= 90;
  const feature = (geometry, properties = {}) => ({ type: 'Feature', geometry, properties });
  function data() {
    const history = view.survey;
    const track = history ? history.track : (view.live?.track || []).map((p) => ({ coordinates: [p.lon, p.lat], timestamp: new Date(p.t).toISOString() }));
    const observations = history ? history.observations : (view.live?.devices || []).map((d) => ({
      type: d.type, name: d.name, address: d.address, security: d.security,
      rssi: d.rssi, channel: d.channel,
      coordinates: d.lat == null || d.lon == null ? null : [d.lon, d.lat], timestamp: d.geoAt
    }));
    const end = history && view.playing ? view.playIndex : track.length;
    const route = track.slice(0, end).map((p) => p.coordinates).filter(validPoint);
    const cutoff = history && view.playing && end > 0 ? track[end - 1].timestamp : null;
    const positions = observations.filter((o) => validPoint(o.coordinates) &&
      !(history && view.playing && end === 0) &&
      (!cutoff || !o.timestamp || o.timestamp <= cutoff) &&
      (view.filter === 'all' || view.filter === o.type || (view.filter === 'open' && o.type === 'wifi' && /^(open|none)$/i.test(o.security || ''))));
    const geo = !history && view.live?.geo?.available && !view.live.geo.stale ? view.live.geo : null;
    return {
      route: { type: 'FeatureCollection', features: route.length >= 2 ? [feature({ type: 'LineString', coordinates: route })] : [] },
      observationFeatures: { type: 'FeatureCollection', features: positions.map((o) => feature({ type: 'Point', coordinates: o.coordinates },
        { type: o.type, open: /^(open|none)$/i.test(o.security || ''), name: o.name || '', address: o.address || '', timestamp: o.timestamp || '' })) },
      position: { type: 'FeatureCollection', features: geo ? [feature({ type: 'Point', coordinates: [geo.lon, geo.lat] })] : [] },
      track, observations, geo
    };
  }
  function refresh() {
    const current = data();
    view.maps.forEach((map) => {
      if (!map.isStyleLoaded()) return;
      map.getSource('route')?.setData(current.route);
      map.getSource('observations')?.setData(current.observationFeatures);
      map.getSource('position')?.setData(current.position);
      map.setLayoutProperty('route-line', 'visibility', byId('map-showSurveyRoute')?.checked === false ? 'none' : 'visible');
      map.setLayoutProperty('wifi-points', 'visibility', byId('map-showWifiMarkers')?.checked === false ? 'none' : 'visible');
      map.setLayoutProperty('open-points', 'visibility', byId('map-showWifiMarkers')?.checked === false ? 'none' : 'visible');
      map.setLayoutProperty('ble-points', 'visibility', byId('map-showBleMarkers')?.checked === false ? 'none' : 'visible');
      if (view.follow && current.geo && !view.survey) map.easeTo({ center: [current.geo.lon, current.geo.lat], duration: 400 });
    });
    const status = byId('map-state');
    const basemapStatus = view.region ? `Offline basemap: ${view.region}`
      : !navigator.onLine ? 'Offline · cached tiles may remain'
        : view.onlineTileError ? 'Online basemap unavailable'
          : view.onlineTileLoaded ? 'Online OpenStreetMap basemap'
            : 'Loading online basemap';
    if (status && view.maps.length) status.textContent =
      `${basemapStatus} · ` +
      (view.survey
        ? `${view.survey.id} · ${current.track.length} fixes · ${current.observations.length} observations`
        : current.geo ? `Live position · ±${Math.round(current.geo.accuracy || 0)} m`
          : 'No current position. Recorded points remain visible.');
    const playback = byId('map-playback');
    if (playback) { playback.max = String(current.track.length); playback.value = String(view.playing ? view.playIndex : current.track.length); }
  }
  async function loadSurvey(id) {
    view.playing = false;
    clearInterval(view.timer);
    view.survey = null;
    if (id) {
      const response = await fetch(`/api/surveys/${encodeURIComponent(id)}`, { cache: 'no-store' });
      if (!response.ok) throw new Error('Survey unavailable');
      view.survey = await response.json();
      view.follow = false;
    }
    refresh();
    const points = data().track.map((p) => p.coordinates).filter(validPoint);
    if (points.length && view.maps.length) {
      const bounds = points.reduce((b, p) => b.extend(p), new maplibregl.LngLatBounds(points[0], points[0]));
      view.maps.forEach((map) => map.fitBounds(bounds, { padding: 40, maxZoom: 15 }));
    }
  }
  function addOverlays(map) {
    map.addSource('route', { type: 'geojson', data: empty });
    map.addSource('observations', { type: 'geojson', data: empty });
    map.addSource('position', { type: 'geojson', data: empty });
    map.addLayer({ id: 'route-line', type: 'line', source: 'route', paint: { 'line-color': '#4A154B', 'line-width': 4 } });
    for (const type of ['wifi', 'ble']) map.addLayer({ id: `${type}-points`, type: 'circle', source: 'observations',
      filter: ['all', ['==', ['get', 'type'], type], ...(type === 'wifi' ? [['!', ['get', 'open']]] : [])], paint: { 'circle-radius': 6, 'circle-color': type === 'wifi' ? '#4A154B' : '#E07A22',
        'circle-stroke-width': 2, 'circle-stroke-color': '#fff' } });
    map.addLayer({ id: 'open-points', type: 'circle', source: 'observations', filter: ['==', ['get', 'open'], true],
      paint: { 'circle-radius': 7, 'circle-color': '#6E7B2C', 'circle-stroke-width': 2, 'circle-stroke-color': '#fff' } });
    map.addLayer({ id: 'current-position', type: 'circle', source: 'position', paint: {
      'circle-radius': 8, 'circle-color': '#2686d1', 'circle-stroke-width': 3, 'circle-stroke-color': '#fff' } });
    map.on('click', 'wifi-points', (event) => showObservation(map, event));
    map.on('click', 'ble-points', (event) => showObservation(map, event));
    map.on('click', 'open-points', (event) => showObservation(map, event));
    refresh();
  }
  function showObservation(map, event) {
    const item = event.features?.[0];
    if (!item) return;
    const box = document.createElement('div');
    const title = document.createElement('b'); title.textContent = item.properties.name || item.properties.type;
    const address = document.createElement('div'); address.textContent = item.properties.address || '';
    box.append(title, address);
    new maplibregl.Popup().setLngLat(item.geometry.coordinates).setDOMContent(box).addTo(map);
  }
  async function initMap(region, preserveViewport = false) {
    const token = ++view.initToken;
    const previous = preserveViewport && view.maps[1] ?
      { center: view.maps[1].getCenter().toArray(), zoom: view.maps[1].getZoom() } : null;
    view.maps.forEach((map) => map.remove());
    view.maps = [];
    view.region = region;
    view.onlineTileError = false;
    view.onlineTileLoaded = false;
    try {
      if (!await ensureLibraries(Boolean(region))) {
        if (token !== view.initToken) return;
        byId('map-state').textContent = 'Map libraries unavailable offline. Install the local WebUI assets.';
        return;
      }
    } catch (_) {
      if (token !== view.initToken) return;
      byId('map-state').textContent = 'Map libraries unavailable. Will retry when online.';
      return;
    }
    if (token !== view.initToken) return;
    try {
      if (region && !window.__figPmProtocol) {
        window.__figPmProtocol = new pmtiles.Protocol();
        maplibregl.addProtocol('pmtiles', window.__figPmProtocol.tile);
      }
      const current = data();
      const lastRecorded = current.track.slice().reverse().find((point) => validPoint(point.coordinates));
      let center = current.geo ? [current.geo.lon, current.geo.lat] : (lastRecorded?.coordinates || [0, 0]);
      let zoom = current.geo || lastRecorded ? 12 : 2;
      let maxZoom = 18;
      const style = { version: 8, sources: {}, layers: [
        { id: 'blank', type: 'background', paint: { 'background-color': '#e7dfc9' } }
      ] };
      if (region) {
        const url = `${location.origin}/maps/${encodeURIComponent(region)}`;
        const archive = new pmtiles.PMTiles(url);
        window.__figPmProtocol.add(archive);
        const header = await archive.getHeader();
        if (token !== view.initToken) return;
        center = [header.centerLon, header.centerLat];
        zoom = Math.max(1, header.centerZoom || 10);
        maxZoom = header.maxZoom || 18;
        style.sources.osm = { type: 'raster', url: `pmtiles://${url}`, tileSize: 256,
          attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>' };
        style.layers.push({ id: 'basemap', source: 'osm', type: 'raster' });
      } else if (navigator.onLine) {
        // Viewport requests only. Never prefetch or package public OSM tiles.
        style.sources.osmOnline = { type: 'raster',
          tiles: ['https://tile.openstreetmap.org/{z}/{x}/{y}.png'],
          tileSize: 256, maxzoom: 19,
          attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>' };
        style.layers.push({ id: 'basemap', source: 'osmOnline', type: 'raster' });
      }
      if (previous) { center = previous.center; zoom = previous.zoom; }
      for (const id of ['overview-map', 'survey-map']) {
        const map = new maplibregl.Map({ container: id, style, center, zoom,
          maxZoom, attributionControl: true });
        map.addControl(new maplibregl.NavigationControl({ showCompass: false }), 'top-right');
        map.on('load', () => addOverlays(map));
        map.on('dragstart', () => { view.follow = false; const follow = byId('map-followLocation'); if (follow) follow.checked = false; });
        if (!region) map.on('error', (event) => {
          if (event.sourceId === 'osmOnline' ||
              String(event.error?.message || '').includes('tile.openstreetmap.org')) {
            view.onlineTileError = true;
            refresh();
          }
        });
        if (!region) map.on('sourcedata', (event) => {
          if (event.sourceId === 'osmOnline' && event.tile && !view.onlineTileLoaded) {
            view.onlineTileLoaded = true;
            view.onlineTileError = false;
            refresh();
          }
        });
        view.maps.push(map);
      }
      refresh();
    } catch (error) { byId('map-state').textContent = `Map could not be opened: ${error.message}`; }
  }
  function exportGeoJson() {
    const current = data();
    return JSON.stringify({ type: 'FeatureCollection', features: [
      ...current.route.features, ...current.observationFeatures.features
    ] }, null, 2);
  }
  const xml = (value) => String(value ?? '').replace(/[&<>"']/g, (c) =>
    ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&apos;' })[c]);
  const csv = (value) => `"${String(value ?? '').replace(/"/g, '""')}"`;
  function exportGpx() {
    const current = data();
    const points = current.track.filter((p) => validPoint(p.coordinates)).map((p) =>
      `<trkpt lat="${p.coordinates[1]}" lon="${p.coordinates[0]}"><time>${xml(p.timestamp)}</time></trkpt>`).join('');
    return `<?xml version="1.0" encoding="UTF-8"?><gpx version="1.1" creator="Figlicious2" xmlns="http://www.topografix.com/GPX/1/1"><trk><name>Survey</name><trkseg>${points}</trkseg></trk></gpx>`;
  }
  function exportWigle() {
    const rows = ['MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,Latitude,Longitude,Altitude,Accuracy,Type'];
    data().observations.filter((o) => o.type === 'wifi').forEach((o) => {
      rows.push([csv(o.address), csv(o.name), csv(o.security), csv(o.timestamp), csv(o.channel),
        csv(o.rssi), csv(o.coordinates?.[1]), csv(o.coordinates?.[0]), '', '', 'WIFI'].join(','));
    });
    return rows.join('\n');
  }
  async function start() {
    document.querySelectorAll('[data-map-filter]').forEach((button) => button.addEventListener('click', () => {
      view.filter = button.dataset.mapFilter; refresh();
    }));
    byId('map-followLocation')?.addEventListener('change', (event) => { view.follow = event.target.checked; refresh(); });
    byId('map-survey')?.addEventListener('change', (event) => loadSurvey(event.target.value).catch((e) => { byId('map-state').textContent = e.message; }));
    byId('map-region')?.addEventListener('change', (event) => initMap(event.target.value));
    window.addEventListener('online', () => {
      if (!view.region || !view.maps.length) initMap(view.region, true);
    });
    window.addEventListener('offline', refresh);
    setInterval(() => {
      if (navigator.onLine && (!view.maps.length || (!view.region && view.onlineTileError)))
        initMap(view.region, true);
    }, 45000);
    byId('map-play')?.addEventListener('click', () => {
      if (!view.survey) return;
      view.playing = !view.playing;
      clearInterval(view.timer);
      if (view.playing) { view.playIndex = 0; view.timer = setInterval(() => {
        view.playIndex += 1; refresh();
        if (view.playIndex >= view.survey.track.length) { view.playing = false; clearInterval(view.timer); }
      }, 250); }
    });
    byId('map-playback')?.addEventListener('input', (event) => { view.playing = true; view.playIndex = Number(event.target.value); clearInterval(view.timer); refresh(); });
    document.querySelectorAll('#page-map .toggle-grid input').forEach((input) => input.addEventListener('change', refresh));
    if (window.FigliciousLive) FigliciousLive.subscribe((snapshot) => { view.live = snapshot; if (!view.survey) refresh(); });
    try {
      const [maps, sessions] = await Promise.all([fetch('/api/maps').then((r) => r.json()), fetch('/api/sessions').then((r) => r.json())]);
      const regionSelect = byId('map-region');
      (maps.regions || []).forEach((name) => regionSelect.add(new Option(name, name)));
      const surveySelect = byId('map-survey');
      (sessions.sessions || []).forEach((session) => surveySelect.add(new Option(session.id, session.id)));
      if (maps.regions?.length) regionSelect.value = maps.regions[0];
      await initMap(regionSelect.value);
    } catch (_) { byId('map-state').textContent = 'Local map bridge unavailable.'; }
  }
  window.FigliciousMap = { exportGeoJson, exportGpx, exportWigle, refresh,
    resize: () => view.maps.forEach((map) => map.resize()) };
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', start);
  else start();
})();
