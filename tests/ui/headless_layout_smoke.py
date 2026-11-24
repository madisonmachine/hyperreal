"""Check the built 2D editor layout without opening a desktop browser.

Run after `npm --prefix packages/ui run build` on Windows. This uses headless
Edge with GPU acceleration disabled and a temporary localhost HTTP server.
"""

from __future__ import annotations

import html
import http.server
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit


ROOT = Path(__file__).resolve().parents[2]
DIST = ROOT / "packages" / "ui" / "dist"
EDGE = Path(os.environ.get(
    "HYPERREAL_EDGE",
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
))


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".js": "text/javascript",
        ".css": "text/css",
    }

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(DIST), **kwargs)

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path != "/":
            return super().do_GET()
        mode = parse_qs(url.query).get("mode", ["waveform"])[0]
        script = """
<script>
window.addEventListener('load', () => setTimeout(() => {
  const mode = MODE;
  if (mode.startsWith('mixer')) document.querySelector('#tab-mixer')?.click();
  if (mode === 'kits') document.querySelector('.kits-open')?.click();
  setTimeout(() => {
    if (mode === 'mixer-expanded') document.querySelector('.mixer-expand')?.click();
    setTimeout(() => {
      const box = selector => {
        const element = document.querySelector(selector);
        if (!element) return null;
        const rect = element.getBoundingClientRect();
        return { top: rect.top, bottom: rect.bottom, left: rect.left,
          right: rect.right, height: rect.height,
          clientHeight: element.clientHeight, scrollHeight: element.scrollHeight,
          clientWidth: element.clientWidth, scrollWidth: element.scrollWidth };
      };
      const output = {
        viewport: { width: window.innerWidth, height: window.innerHeight },
        padCount: document.querySelectorAll('[data-pad-index]').length,
        lastPad: box('[data-pad-index="15"]'), footer: box('footer'),
        panel: box('.display-tab-panel'), kits: box('.kits-dialog'),
        mixerScroll: box('.mixer-scroll'),
        expanded: document.querySelector('.mixer-expand')?.getAttribute('aria-pressed'),
        mixerFlags: document.querySelectorAll('.mixer-strip-flags button').length
      };
      const report = document.createElement('pre');
      report.id = 'layout-metrics';
      report.textContent = JSON.stringify(output);
      document.body.append(report);
    }, 150);
  }, 150);
}, 100));
</script>
""".replace("MODE", json.dumps(mode))
        data = (DIST / "index.html").read_text(encoding="utf-8").replace(
            "</body>", script + "</body>"
        ).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_args):
        pass


def inspect(server_port: int, width: int, height: int, mode: str) -> dict:
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as profile:
        result = subprocess.run(
            [
                str(EDGE), "--headless=new", "--disable-gpu", "--no-first-run",
                "--disable-extensions", "--hide-scrollbars",
                "--user-data-dir=" + profile, "--virtual-time-budget=2500",
                f"--window-size={width},{height}", "--dump-dom",
                f"http://127.0.0.1:{server_port}/?mode={mode}",
            ],
            capture_output=True, text=True, timeout=20, check=True,
        )
    match = re.search(r'<pre id="layout-metrics">(.*?)</pre>', result.stdout, re.S)
    if match is None:
        raise AssertionError(f"No layout report for {mode} at {width}x{height}")
    return json.loads(html.unescape(match.group(1)))


def inside(box: dict, viewport: dict) -> bool:
    return (box is not None and box["left"] >= 0 and box["right"] <= viewport["width"]
            and box["top"] >= 0 and box["bottom"] <= viewport["height"])


def main() -> None:
    if not EDGE.is_file() or not (DIST / "index.html").is_file():
        raise SystemExit("Build the UI and provide HYPERREAL_EDGE if Edge is elsewhere.")
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        calibration = inspect(server.server_port, 640, 700, "waveform")["viewport"]
        frame_width = 640 - calibration["width"]
        frame_height = 700 - calibration["height"]
        for width, height, mode in (
            (640, 700, "waveform"), (640, 700, "mixer"),
            (640, 700, "mixer-expanded"), (640, 700, "kits"),
            (820, 900, "waveform"), (820, 900, "mixer"),
        ):
            result = inspect(server.server_port, width + frame_width,
                             height + frame_height, mode)
            viewport = result["viewport"]
            assert viewport == {"width": width, "height": height}, (mode, viewport)
            assert result["padCount"] == 16, (mode, "pad count", result)
            if mode != "mixer-expanded":
                assert inside(result["lastPad"], viewport), (mode, "last pad clipped", result)
                assert inside(result["footer"], viewport), (mode, "footer clipped", result)
            if mode == "kits":
                assert inside(result["kits"], viewport), (mode, "Kits clipped", result)
            if mode == "mixer":
                assert result["panel"]["scrollHeight"] > result["panel"]["clientHeight"]
                assert result["mixerScroll"]["scrollWidth"] > result["mixerScroll"]["clientWidth"]
                assert result["mixerFlags"] == 32
            if mode == "mixer-expanded":
                assert result["expanded"] == "true" and result["mixerFlags"] == 32
            print(f"{width}x{height} {mode}: OK")
    finally:
        server.shutdown()
        thread.join(timeout=5)


if __name__ == "__main__":
    main()
