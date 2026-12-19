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
the local bridge. A selected local region takes priority over internet tiles.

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
5. Select the region on the Map page. With no region and no connection, survey
   overlays remain on a plain background. When the browser reconnects, the
   WebUI automatically draws the online OpenStreetMap basemap behind them.

The online fallback requests only tiles for the map currently being viewed.
It does not prefetch or build offline archives from OpenStreetMap's public tile
server. The browser caches tiles according to the server's HTTP headers. The
map shows OpenStreetMap attribution. Online tile requests reveal the viewed
map area to the tile server; survey CSVs and device identifiers are not sent.
If local MapLibre/PMTiles assets have not been installed yet, the WebUI fetches
pinned copies from unpkg when connectivity returns. Install the local assets
in step 4 for reliable offline use without that runtime dependency.
For guaranteed offline coverage, install a PMTiles region from an offline
licensed source as described above. See the [OSM tile usage policy](https://operations.osmfoundation.org/policies/tiles/).

The bridge serves only files in `maps/`, with byte-range requests required by
PMTiles. Survey CSVs and tracks stay in `.live/sessions/` on the local machine.
The Map page supports local live positions and recorded host surveys. The
attribution control links to OpenStreetMap's copyright page.

For the ESP32, the current firmware still needs a separate SD raster tile
renderer and GNSS receiver integration. Copying a PMTiles archive to the SD
card alone does not enable a basemap on the touchscreen.
