"""Live CrewTwin Mission-Control Web UI receiving QNX 8.0 telemetry over UDP 5006."""

from __future__ import annotations

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import queue
import socket
import threading

_SUBSCRIBERS: list[queue.Queue[str]] = []
_SUB_LOCK = threading.Lock()
_LAST_STATE: str | None = None

HTML_PAGE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>CrewTwin — QNX 8.0 Real-Time Crew State Monitor</title>
<style>
  :root {
    --bg: #0b101b;
    --card: #121a2b;
    --border: #1e2a44;
    --text: #e6edf7;
    --muted: #8a99b5;
    --ok: #22c55e;
    --cal: #38bdf8;
    --caution: #f59e0b;
    --alert: #ef4444;
    --poor: #c084fc;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
    background: var(--bg); color: var(--text); padding: 20px;
  }
  .wrap { max-width: 1120px; margin: 0 auto; }
  .header {
    display: flex; flex-wrap: wrap; justify-content: space-between; align-items: center;
    gap: 16px; margin-bottom: 18px; padding-bottom: 14px; border-bottom: 1px solid var(--border);
  }
  .title h1 { margin: 0; font-size: 24px; letter-spacing: 0.5px; }
  .title p { margin: 4px 0 0; color: var(--muted); font-size: 13px; }
  .state-pill {
    padding: 10px 22px; border-radius: 999px; font-weight: 700; font-size: 18px;
    letter-spacing: 0.8px; background: #1e293b; color: var(--text); border: 2px solid var(--border);
  }
  .st-OK { background: rgba(34,197,94,0.16); border-color: var(--ok); color: var(--ok); }
  .st-CALIBRATING { background: rgba(56,189,248,0.16); border-color: var(--cal); color: var(--cal); }
  .st-CAUTION_DROWSY, .st-CAUTION_OVERLOADED { background: rgba(245,158,11,0.16); border-color: var(--caution); color: var(--caution); }
  .st-ALERT_DROWSY { background: rgba(239,68,68,0.22); border-color: var(--alert); color: var(--alert); }
  .st-SIGNAL_POOR { background: rgba(192,132,252,0.18); border-color: var(--poor); color: var(--poor); }

  #restart-banner {
    display: none; background: rgba(239,68,68,0.22); border: 1px solid var(--alert);
    color: #fecaca; padding: 12px 16px; border-radius: 10px; margin-bottom: 16px; font-weight: 600;
  }
  .grid {
    display: grid; grid-template-columns: repeat(auto-fit, minmax(210px, 1fr));
    gap: 14px; margin-bottom: 18px;
  }
  .card {
    background: var(--card); border: 1px solid var(--border); border-radius: 12px; padding: 14px 16px;
  }
  .label { color: var(--muted); font-size: 12px; text-transform: uppercase; letter-spacing: 0.7px; }
  .val { font-size: 28px; font-weight: 700; margin-top: 6px; font-variant-numeric: tabular-nums; }
  .sub { color: var(--muted); font-size: 12px; margin-top: 4px; font-variant-numeric: tabular-nums; }
  .chart-card {
    background: var(--card); border: 1px solid var(--border); border-radius: 12px; padding: 16px;
    margin-bottom: 16px;
  }
  .chart-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 10px; }
  .legend { display: flex; gap: 14px; font-size: 12px; color: var(--muted); }
  .dot { display: inline-block; width: 10px; height: 10px; border-radius: 50%; margin-right: 5px; }
  canvas { width: 100%; height: 240px; display: block; background: #090e18; border-radius: 8px; }
  .footer { color: var(--muted); font-size: 12px; text-align: center; margin-top: 10px; }
</style>
</head>
<body>
<div class="wrap">
  <div class="header">
    <div class="title">
      <h1>CrewTwin — QNX 8.0 Mission Monitor</h1>
      <p>4-Channel EEG (Fp1, Fp2, Fz, Pz) · Real-Time QNX IPC Pipeline (acq → dsp → state → ui)</p>
    </div>
    <div id="state-pill" class="state-pill">WAITING FOR QNX...</div>
  </div>

  <div id="restart-banner"></div>

  <div class="grid">
    <div class="card">
      <div class="label">Drowsiness Ratio D</div>
      <div id="v-D" class="val">—</div>
      <div id="v-zD" class="sub">z-score: —</div>
    </div>
    <div class="card">
      <div class="label">Workload Ratio L</div>
      <div id="v-L" class="val">—</div>
      <div id="v-zL" class="sub">z-score: —</div>
    </div>
    <div class="card">
      <div class="label">Engagement Index E</div>
      <div id="v-E" class="val">—</div>
      <div id="v-zE" class="sub">z-score: —</div>
    </div>
    <div class="card">
      <div class="label">Confidence &amp; Quality</div>
      <div id="v-conf" class="val">—</div>
      <div id="v-qual" class="sub">Signal: —</div>
    </div>
    <div class="card">
      <div class="label">Blink Rate</div>
      <div id="v-blink" class="val">—</div>
      <div id="v-long" class="sub">Long blink (&gt;500 ms): —</div>
    </div>
    <div class="card">
      <div class="label">QNX Hop Latency</div>
      <div id="v-lat" class="val">—</div>
      <div id="v-drops" class="sub">UDP drops: — · t = —</div>
    </div>
  </div>

  <div class="chart-card">
    <div class="chart-head">
      <div class="label">Live Index Trend (z-scores, last 120 s)</div>
      <div class="legend">
        <span><i class="dot" style="background:#ef4444"></i>z_D (Drowsiness)</span>
        <span><i class="dot" style="background:#f59e0b"></i>z_L (Workload)</span>
        <span><i class="dot" style="background:#38bdf8"></i>z_E (Engagement)</span>
      </div>
    </div>
    <canvas id="trend" width="1060" height="240"></canvas>
  </div>

  <div class="footer">
    Research prototype only — NOT a medical device. Indices are unvalidated research proxies; QNX latency excludes host bridge &amp; UDP network.
  </div>
</div>

<script>
const history = [];
const MAX_PTS = 120;
const canvas = document.getElementById('trend');
const ctx = canvas.getContext('2d');

function drawChart() {
  const w = canvas.width, h = canvas.height;
  ctx.clearRect(0, 0, w, h);

  // Horizontal grid lines at z = -2, 0, 1, 2, 4
  ctx.strokeStyle = '#1e2a44';
  ctx.lineWidth = 1;
  const minZ = -2, maxZ = 6;
  const yOf = z => h - ((Math.max(minZ, Math.min(maxZ, z)) - minZ) / (maxZ - minZ)) * (h - 20) - 10;

  [0, 1, 2, 4].forEach(z => {
    const y = yOf(z);
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
    ctx.fillStyle = '#64748b'; ctx.font = '11px monospace';
    ctx.fillText('z=' + z, 6, y - 3);
  });

  if (history.length < 2) return;
  const series = [
    { key: 'zD', color: '#ef4444' },
    { key: 'zL', color: '#f59e0b' },
    { key: 'zE', color: '#38bdf8' },
  ];
  series.forEach(s => {
    ctx.strokeStyle = s.color;
    ctx.lineWidth = 2;
    ctx.beginPath();
    history.forEach((pt, idx) => {
      const x = (idx / (MAX_PTS - 1)) * (w - 20) + 10;
      const y = yOf(pt[s.key] || 0);
      if (idx === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();
  });
}

const es = new EventSource('/events');
es.onmessage = (ev) => {
  const d = JSON.parse(ev.data);
  if (d.type === 'restart') {
    const b = document.getElementById('restart-banner');
    b.style.display = 'block';
    b.textContent = `SUPERVISOR RESTART: '${d.proc}' restarted (count=${d.count}, reason=${d.reason}, t=${d.t.toFixed(1)}s)`;
    return;
  }
  if (d.type !== 'state') return;

  const pill = document.getElementById('state-pill');
  pill.textContent = d.state;
  pill.className = 'state-pill st-' + d.state;

  document.getElementById('v-D').textContent = d.D.toFixed(2);
  document.getElementById('v-zD').textContent = `z-score: ${d.zD >= 0 ? '+' : ''}${d.zD.toFixed(2)}`;
  document.getElementById('v-L').textContent = d.L.toFixed(2);
  document.getElementById('v-zL').textContent = `z-score: ${d.zL >= 0 ? '+' : ''}${d.zL.toFixed(2)}`;
  document.getElementById('v-E').textContent = d.E.toFixed(2);
  document.getElementById('v-zE').textContent = `z-score: ${d.zE >= 0 ? '+' : ''}${d.zE.toFixed(2)}`;
  document.getElementById('v-conf').textContent = `${Math.round(d.conf * 100)}%`;
  document.getElementById('v-qual').textContent = `Signal: ${d.poor ? 'POOR' : 'GOOD'} (50Hz ${(d.line_noise*100).toFixed(1)}%)`;
  document.getElementById('v-blink').textContent = `${d.blink.toFixed(1)} / min`;
  document.getElementById('v-long').textContent = `Long blink (>500 ms): ${d.long_blink ? 'YES' : 'no'}`;
  document.getElementById('v-lat').textContent = `${d.lat_us} us`;
  document.getElementById('v-drops').textContent = `UDP drops: ${d.drops} · t = ${d.t.toFixed(1)} s`;

  history.push(d);
  if (history.length > MAX_PTS) history.shift();
  drawChart();
};
drawChart();
</script>
</body>
</html>
"""


def _broadcast(payload: str) -> None:
    global _LAST_STATE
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

    def do_GET(self) -> None:
        if self.path == "/" or self.path == "/index.html":
            body = HTML_PAGE.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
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

        self.send_error(404)


def main() -> int:
    parser = argparse.ArgumentParser(description="CrewTwin Live Web UI Dashboard.")
    parser.add_argument("--udp-host", default="0.0.0.0")
    parser.add_argument("--udp-port", type=int, default=5006)
    parser.add_argument("--http-host", default="127.0.0.1")
    parser.add_argument("--http-port", type=int, default=8080)
    args = parser.parse_args()

    t = threading.Thread(target=_udp_listener, args=(args.udp_host, args.udp_port), daemon=True)
    t.start()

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
