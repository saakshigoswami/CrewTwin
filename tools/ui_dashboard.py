"""Live CrewTwin Mission-Control Web UI receiving QNX 8.0 telemetry over UDP 5006."""

from __future__ import annotations

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import queue
import socket
import sys
import threading

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from bridge.vitals import decode_vitals  # noqa: E402  (repo root added above)
from bridge.ingest import (  # noqa: E402
    DEFAULT_MONTAGE, MAX_UPLOAD_BYTES, StreamSession, edf_to_csv_montage, validate_csv,
)
import tempfile  # noqa: E402
from urllib.parse import parse_qs, urlparse  # noqa: E402

_STREAM = StreamSession()
_UPLOAD_DIR = Path(tempfile.mkdtemp(prefix="crewtwin_upload_"))

_SUBSCRIBERS: list[queue.Queue[str]] = []
_SUB_LOCK = threading.Lock()
_LAST_STATE: str | None = None
_TOOLS_DIR = Path(__file__).resolve().parent
_HTML_PATH = _TOOLS_DIR / "dashboard.html"
_TRENDS_PATH = _TOOLS_DIR / "crew_trends.html"
_THREE_PATH = _TOOLS_DIR / "three.min.js"
_CAPTAIN_PATH = _TOOLS_DIR / "captain3d.js"
_FLIGHT_IMG = _TOOLS_DIR / "pilot_flight.jpg"
_PILOT_FEMALE_IMG = _TOOLS_DIR / "pilot_female.jpg"
_ASTRO_MALE_IMG = _TOOLS_DIR / "astro_male.jpg"
_ASTRO_FEMALE_IMG = _TOOLS_DIR / "astro_female.jpg"
_DROWSY_IMG = _TOOLS_DIR / "pilot_drowsy.jpg"
_PILOT_FEMALE_DROWSY_IMG = _TOOLS_DIR / "pilot_female_drowsy.jpg"
_ASTRO_MALE_DROWSY_IMG = _TOOLS_DIR / "astro_male_drowsy.jpg"
_ASTRO_FEMALE_DROWSY_IMG = _TOOLS_DIR / "astro_female_drowsy.jpg"
_SLEEP_IMG = _TOOLS_DIR / "pilot_sleep.jpg"
_SLEEP_FEMALE_IMG = _TOOLS_DIR / "sleep_female.jpg"


def _broadcast(payload: str, remember: bool = True) -> None:
    global _LAST_STATE
    if remember:
        _LAST_STATE = payload
    with _SUB_LOCK:
        dead: list[queue.Queue[str]] = []
        for q in _SUBSCRIBERS:
            try:
                q.put_nowait(payload)
            except queue.Full:
                dead.append(q)
        for q in dead:
            _SUBSCRIBERS.remove(q)


def _vitals_listener(udp_host: str, udp_port: int) -> None:
    """Receive vitals JSON datagrams (bridge.vitals) and relay validated values to the HUD."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((udp_host, udp_port))
    print(f"[ui_dashboard] listening for vitals on UDP {udp_host}:{udp_port}")
    while True:
        data, _ = sock.recvfrom(4096)
        try:
            msg = decode_vitals(data)
        except (ValueError, UnicodeDecodeError):
            continue
        _broadcast(json.dumps(msg, separators=(",", ":")), remember=False)


def _udp_listener(udp_host: str, udp_port: int) -> None:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((udp_host, udp_port))
    print(f"[ui_dashboard] listening for QNX UI telemetry on UDP {udp_host}:{udp_port}")
    while True:
        data, _ = sock.recvfrom(4096)
        text = data.decode("utf-8", errors="ignore").strip()
        if not text:
            continue
        try:
            json.loads(text)
        except ValueError:
            continue
        _broadcast(text)


class DashboardHandler(BaseHTTPRequestHandler):
    def log_message(self, format: str, *args: object) -> None:
        return

    # ---- data source API (load your own recording / stream to QNX) ----
    def _json(self, code: int, obj: dict) -> None:
        body = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def _same_origin(self) -> bool:
        origin = self.headers.get("Origin")
        if not origin:
            return True
        host = urlparse(origin).hostname
        return host in ("127.0.0.1", "localhost", "::1")

    def do_POST(self) -> None:
        url = urlparse(self.path)
        if url.path not in ("/api/load", "/api/stop"):
            self._json(404, {"error": "not found"})
            return
        if not self._same_origin():
            self._json(403, {"error": "cross-origin request refused"})
            return
        if url.path == "/api/stop":
            _STREAM.stop()
            self._json(200, _STREAM.status())
            return
        q = {k: v[0] for k, v in parse_qs(url.query).items()}
        n = int(self.headers.get("Content-Length") or 0)
        if n <= 0 or n > MAX_UPLOAD_BYTES:
            self._json(400, {"error": f"file must be between 1 byte and {MAX_UPLOAD_BYTES // 1048576} MB"})
            return
        data = self.rfile.read(n)
        ext = ".edf" if q.get("kind") == "edf" else ".csv"
        raw = _UPLOAD_DIR / ("upload" + ext)
        raw.write_bytes(data)
        try:
            csv_path = _UPLOAD_DIR / "session.csv"
            if ext == ".edf":
                edf_to_csv_montage(raw, q.get("montage") or DEFAULT_MONTAGE, csv_path)
            else:
                csv_path = raw
            facts = validate_csv(csv_path)
            host = q.get("host") or "127.0.0.1"
            port = int(q.get("port") or 5005)
            if not 1 <= port <= 65535:
                raise ValueError("port out of range")
            _STREAM.start(csv_path, host, port, q.get("loop") == "1", q.get("name", "recording")[:60], facts)
            self._json(200, dict(_STREAM.status(), **facts))
        except (ValueError, OSError, KeyError, IndexError) as exc:
            self._json(400, {"error": str(exc)})
        finally:
            if ext == ".edf":
                raw.unlink(missing_ok=True)  # raw EDF headers can contain personal data

    def do_GET(self) -> None:
        if self.path.split("?")[0] == "/api/source":
            self._json(200, _STREAM.status())
            return
        if self.path == "/" or self.path == "/index.html":
            body = _HTML_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path.split("?")[0] in ("/crew", "/crew.html") and _TRENDS_PATH.is_file():
            body = _TRENDS_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path == "/three.min.js" and _THREE_PATH.is_file():
            body = _THREE_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/javascript; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path == "/captain3d.js" and _CAPTAIN_PATH.is_file():
            body = _CAPTAIN_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/javascript; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path == "/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("Connection", "keep-alive")
            self.end_headers()

            q: queue.Queue[str] = queue.Queue(maxsize=64)
            with _SUB_LOCK:
                _SUBSCRIBERS.append(q)
            if _LAST_STATE:
                q.put_nowait(_LAST_STATE)

            try:
                while True:
                    msg = q.get()
                    self.wfile.write(f"data: {msg}\n\n".encode("utf-8"))
                    self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError, OSError):
                pass
            finally:
                with _SUB_LOCK:
                    if q in _SUBSCRIBERS:
                        _SUBSCRIBERS.remove(q)
            return

        for route, img_path in (
            ("/pilot_flight.jpg", _FLIGHT_IMG),
            ("/pilot_female.jpg", _PILOT_FEMALE_IMG),
            ("/astro_male.jpg", _ASTRO_MALE_IMG),
            ("/astro_female.jpg", _ASTRO_FEMALE_IMG),
            ("/pilot_drowsy.jpg", _DROWSY_IMG),
            ("/pilot_female_drowsy.jpg", _PILOT_FEMALE_DROWSY_IMG),
            ("/astro_male_drowsy.jpg", _ASTRO_MALE_DROWSY_IMG),
            ("/astro_female_drowsy.jpg", _ASTRO_FEMALE_DROWSY_IMG),
            ("/pilot_sleep.jpg", _SLEEP_IMG),
            ("/sleep_female.jpg", _SLEEP_FEMALE_IMG),
        ):
            if self.path == route and img_path.is_file():
                body = img_path.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "image/jpeg")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return

        self.send_error(404)


def main() -> int:
    parser = argparse.ArgumentParser(description="CrewTwin Live Web UI Dashboard.")
    parser.add_argument("--udp-host", default="0.0.0.0")
    parser.add_argument("--udp-port", type=int, default=5006)
    parser.add_argument("--vitals-port", type=int, default=5007, help="UDP port for bridge.vitals JSON")
    parser.add_argument("--http-host", default="127.0.0.1")
    parser.add_argument("--http-port", type=int, default=8080)
    args = parser.parse_args()

    t = threading.Thread(target=_udp_listener, args=(args.udp_host, args.udp_port), daemon=True)
    t.start()
    threading.Thread(target=_vitals_listener, args=(args.udp_host, args.vitals_port), daemon=True).start()

    server = ThreadingHTTPServer((args.http_host, args.http_port), DashboardHandler)
    print(f"[ui_dashboard] Open http://{args.http_host}:{args.http_port} in your browser")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[ui_dashboard] stopped")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
