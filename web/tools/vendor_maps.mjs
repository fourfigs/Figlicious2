import { copyFileSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
const root = new URL('..', import.meta.url).pathname;
const vendor = join(root, 'vendor');
mkdirSync(vendor, { recursive: true });
for (const [source, name] of [
  ['maplibre-gl/dist/maplibre-gl.js', 'maplibre-gl.js'],
  ['maplibre-gl/dist/maplibre-gl.css', 'maplibre-gl.css'],
  ['pmtiles/dist/pmtiles.js', 'pmtiles.js']
]) copyFileSync(join(root, 'node_modules', source), join(vendor, name));
