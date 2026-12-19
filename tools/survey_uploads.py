#!/usr/bin/env python3
"""Manual, local-first upload of geotagged live survey observations.

This script reads the live bridge CSV (``~/.figlicious/bridge.csv``), filters
rows that contain GPS coordinates and uploads them to the three supported
services: Wiggle, WDGWars and Wardrift.

The script expects the API keys to be available in environment variables
``WIGLE_API_KEY``, ``WDGWARS_API_KEY`` and ``WARDRIFT_API_KEY``.  If any key
is missing the corresponding upload is skipped.

The upload format is intentionally simple: a JSON body with a ``rows`` list
and a ``timestamp`` field.  Each row is the dictionary as read from the CSV.
Services may accept this format or a subset of the columns; the script
includes a comment where you can adjust the payload per service.
"""

from __future__ import annotations

import csv
import json
import os
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

# ---------------------------------------------------------------------------
# Configuration
# ---------------------------------------------------------------------------

SERVICES = ("wigle", "wdgwars", "wardrift")

# Mapping of service to its upload endpoint.  These URLs are based on the
# public documentation of the services and may need to be updated if the
# endpoints change.
UPLOAD_ENDPOINTS = {
    "wigle": "https://api.wigle.net/api/v2/survey/upload",
    "wdgwars": "https://api.wdg.wars/v1/ingest",
    "wardrift": "https://api.wardrift.net/v1/ingest/signals",
}

# Retrieve API keys from environment variables.  The keys can also be stored
# in a local JSON file at ``~/.figlicious/api_keys.json`` if desired.
API_KEYS = {
    "wigle": os.getenv("WIGLE_API_KEY"),
    "wdgwars": os.getenv("WDGWARS_API_KEY"),
    "wardrift": os.getenv("WARDRIFT_API_KEY"),
}

# Path to the live bridge CSV.
CSV_PATH = Path.home() / ".figlicious" / "bridge.csv"


def load_csv(path: Path) -> list[dict]:
    """Return all rows from *path* as a list of dictionaries."""
    with path.open(newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        return list(reader)


def filter_geotagged(rows: list[dict]) -> list[dict]:
    """Return only rows that contain both latitude and longitude.

    The bridge CSV uses the columns ``CurrentLatitude`` and
    ``CurrentLongitude`` for GPS coordinates.
    """
    return [r for r in rows if r.get("CurrentLatitude") and r.get("CurrentLongitude")]


def upload_service(service: str, rows: list[dict]) -> None:
    """Upload *rows* to *service*.

    The request payload is a JSON object with the list of rows and a UTC
    timestamp.  The function prints status information to stdout.  Errors are
    caught and logged; the script continues with the next service.
    """
    url = UPLOAD_ENDPOINTS[service]
    api_key = API_KEYS[service]
    if not api_key:
        print(f"[{service}] API key missing; skipping.")
        return

    payload = {
        "rows": rows,
        "timestamp": datetime.now(timezone.utc).isoformat(),
    }
    data = json.dumps(payload).encode("utf-8")
    headers = {
        "Content-Type": "application/json",
        "Authorization": f"Bearer {api_key}",
    }
    req = urllib.request.Request(url, data=data, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            print(f"[{service}] Uploaded {len(rows)} rows, status {resp.status}")
    except urllib.error.HTTPError as e:
        print(f"[{service}] HTTP error {e.code}: {e.reason}")
    except Exception as e:
        print(f"[{service}] Error: {e}")


def main() -> None:
    rows = load_csv(CSV_PATH)
    geotagged = filter_geotagged(rows)
    if not geotagged:
        print("No geotagged rows found.")
        return
    for svc in SERVICES:
        upload_service(svc, geotagged)


if __name__ == "__main__":
    main()
