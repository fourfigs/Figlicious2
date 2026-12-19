# Offline maps

## Survey data and basemaps

Figlicious2 keeps survey fixes and observations separate from map tiles. A
missing basemap does not stop the local bridge from recording a survey, and
the WebUI can still show geotagged points on a plain background, review a
saved survey, and export it. Installing a region only changes the geographic
background. This follows the useful separation in Wardrive Go while retaining
Figlicious2's offline-first map requirement.

The WebUI accepts a **raster PMTiles** archive containing OSM-derived 256 px
PNG/JPEG tiles. It uses MapLibre GL JS and PMTiles from `web/vendor/`, served by
the local bridge. It does not fetch tiles from a public OSM server.

1. Obtain an OSM-derived raster tileset from a provider that permits offline
   packaging, or render tiles from an OSM extract you have downloaded from an
   extract provider. Keep the provider's attribution and license terms.
2. Package the chosen finite region as raster PMTiles. Check it with
   `pmtiles verify region.pmtiles` and confirm its tile type is PNG or JPEG.
3. Copy `region.pmtiles` to `maps/region.pmtiles` beside this file. Region names
   may use letters, digits, hyphens, and underscores.
4. On a machine with npm connectivity, run `cd web && npm install && npm run build:maps`.
   This copies the JS and CSS into `web/vendor/`. Then start
   `python3 tools/live_server.py --port 8765` and open the local WebUI.
5. Select the region on the Map page. If none is installed, the page labels
   the plain background **No offline basemap** and keeps survey overlays available.

The bridge serves only files in `maps/`, with byte-range requests required by
PMTiles. Survey CSVs and tracks stay in `.live/sessions/` on the local machine.
The Map page supports local live positions and recorded host surveys. The
attribution control links to OpenStreetMap's copyright page.

For the ESP32, the current firmware still needs a separate SD raster tile
renderer and GNSS receiver integration. Copying a PMTiles archive to the SD
card alone does not enable a basemap on the touchscreen.
