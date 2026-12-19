"""Local survey and PMTiles range contract tests."""
import csv
import importlib.util
import json
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path

SPEC = importlib.util.spec_from_file_location("live_server", Path(__file__).resolve().parents[1] / "tools/live_server.py")
server = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(server)


class LiveMapsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        server.SESSIONS_DIR = root / "sessions"
        server.MAPS_DIR = root / "maps"
        server.SESSIONS_DIR.mkdir()
        server.MAPS_DIR.mkdir()
        self.state = server.BridgeState.__new__(server.BridgeState)
        self.state.session_id = "live_20260101_000000"
        self.state._lock = threading.RLock()
        self.state._csv_file = None
        self.state.csv_name = f"session_{self.state.session_id}.csv"
        self.state.csv_path = server.SESSIONS_DIR / self.state.csv_name
        self.state.track_path = server.SESSIONS_DIR / f"track_{self.state.session_id}.csv"
        with self.state.csv_path.open("w", newline="") as file:
            writer = csv.DictWriter(file, fieldnames=server.CSV_HEADER)
            writer.writeheader()
            writer.writerow({"timestamp": "2026-01-01T00:00:00Z", "ssid": "A", "latitude": "", "longitude": ""})
            writer.writerow({"timestamp": "2026-01-01T00:00:01Z", "ssid": "B", "latitude": "10", "longitude": "20"})
        server.BRIDGE = self.state

    def test_missing_fix_remains_null(self):
        survey = self.state.survey(self.state.session_id)
        self.assertIsNone(survey["observations"][0]["coordinates"])
        self.assertEqual(survey["observations"][1]["coordinates"], [20, 10])
        self.assertIsNone(self.state.survey("../../escape"))

    def test_pmtiles_range_and_missing_map(self):
        (server.MAPS_DIR / "region.pmtiles").write_bytes(b"0123456789")
        httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(httpd.server_close)
        self.addCleanup(httpd.shutdown)
        base = f"http://127.0.0.1:{httpd.server_port}"
        request = urllib.request.Request(base + "/maps/region.pmtiles", headers={"Range": "bytes=2-5"})
        with urllib.request.urlopen(request) as response:
            self.assertEqual(response.status, 206)
            self.assertEqual(response.headers["Content-Range"], "bytes 2-5/10")
            self.assertEqual(response.read(), b"2345")
        with self.assertRaises(urllib.error.HTTPError) as context:
            urllib.request.urlopen(base + "/maps/region.pmtiles")
        self.assertEqual(context.exception.code, 416)
        context.exception.close()
        with urllib.request.urlopen(base + "/api/maps") as response:
            self.assertEqual(json.load(response)["regions"], ["region.pmtiles"])


if __name__ == "__main__":
    unittest.main()
