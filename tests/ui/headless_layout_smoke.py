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
        fixture = """
<script>
const sample = {
  schemaVersion: 2, selectedPad: 0,
  pads: Array.from({length: 16}, (_, index) => ({index, midiNote: index + 36,
    midiTriggerCount: 0, midiVelocity: 0, status: index ? 'empty' : 'ready',
    sampleName: index ? '' : 'Test sample.wav', muted: false, solo: false,
    level: .398, pan: 0, output: 0, outputActive: true, meterPeak: 0,
    meterRms: 0, meterHold: 0, meterClip: false})),
  sampleName: 'Test sample.wav', status: 'ready', message: '',
  durationSeconds: 1, sampleRate: 44100, sourceFrames: 44100, sampleRevision: 1,
  trimStart: 0, trimEnd: 44100, fadeInFrames: 0, fadeOutFrames: 0,
  reverse: false, playbackFrame: -1, playbackSpeed: 0, masterGain: .398,
  masterPeakLeft: 0, masterPeakRight: 0, masterClipLeft: false, masterClipRight: false,
  kitId: '', kitName: '', kitArea: '', kitDirty: false, padLevel: .398,
  padOutput: 0, padPan: 0, padMode: 0, chokeGroup: 0, muted: false, solo: false,
  clipboardReady: false, voiceLimit: 4, velocityCurve: 1, coarseTune: 0, fineTune: 0,
  ampAttack: 0, ampDecay: 0, ampSustain: 1, ampRelease: 0,
  filterMode: 0, filterCutoff: 20000, filterResonance: .707, filterDepth: 0,
  filterAttack: 0, filterDecay: 0, filterSustain: 1, filterRelease: 0,
  lfoDestination: 0, lfoShape: 0, lfoRate: 1, lfoDepth: 0, lfoPhaseMode: 0
};
window.__JUCE__ = {
  initialisationData: {__juce__functions: [], __juce__registeredGlobalEventIds: [],
    __juce__sliders: [], __juce__toggles: [], __juce__comboBoxes: []},
  postMessage(message) {
    const {eventId, payload} = JSON.parse(message);
    if (eventId !== '__juce__invoke') return;
    const result = payload.name === 'getSnapshot' ? sample
      : payload.name === 'getLicenceStatus' ? {state:'unactivated', message:'No licence is installed.', enforced: MODE === 'licence-locked'}
      : true;
    queueMicrotask(() => this.backend.emitByBackend('__juce__complete',
      JSON.stringify({promiseId: payload.resultId, result})));
  }
};
</script>
""".replace("MODE", json.dumps(mode)) if mode in ("loaded-waveform", "loaded-waveform-wheel", "mixer-wheel", "mixer-wheel-reduced", "licence-locked") else ""
        script = """
<script>
window.addEventListener('load', () => setTimeout(() => {
  const mode = MODE;
  if (mode.startsWith('mixer')) document.querySelector('.mixer-open')?.click();
  if (mode === 'kits') document.querySelector('.kits-open')?.click();
  if (mode.startsWith('help')) document.querySelector('.help-open')?.click();
  if (['amp', 'filter', 'lfo'].includes(mode)) document.querySelector('#tab-' + mode)?.click();
  setTimeout(() => {
    if (mode === 'help-filter') document.querySelectorAll('.help-topics button')[4]?.click();
    const wheel = (selector, deltaY) => {
      const element = document.querySelector(selector);
      if (!element) return null;
      const event = new WheelEvent('wheel', {deltaY, bubbles: true, cancelable: true});
      element.dispatchEvent(event);
      return event.defaultPrevented;
    };
    const interactions = {};
    if (mode === 'mixer-main') {
      const scroll = document.querySelector('.mixer-scroll');
      scroll.scrollLeft = scroll.scrollWidth;
    }
    if (mode.startsWith('mixer-wheel')) {
      interactions.scrollPrevented = wheel('.mixer-strip strong', 240);
      interactions.scrollImmediate = document.querySelector('.mixer-scroll').scrollLeft;
      interactions.faderPrevented = wheel('.mixer-level-input', -120);
      interactions.panPrevented = wheel('.mixer-pan input', -120);
    }
    if (mode === 'loaded-waveform-wheel')
      interactions.rotaryPrevented = wheel('.wave-tuning-controls .rotary-control', -120);
    if (mode === 'master-wheel')
      interactions.masterPrevented = wheel('.master-fader-track input', -120);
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
        documentHeight: document.documentElement.scrollHeight,
        padCount: document.querySelectorAll('[data-pad-index]').length,
        lastPad: box('[data-pad-index="15"]'), footer: box('footer'),
        panel: box('.display-tab-panel'), editorContent: box('.display-tab-panel > *'),
        kits: box('.kits-dialog:not(.mixer-dialog)'),
        helpDialog: box('.help-dialog'),
        helpTopics: document.querySelectorAll('.help-topics button').length,
        helpTitle: document.querySelector('.help-content h3')?.textContent,
        tabPositions: Array.from(document.querySelectorAll('.display-tabs button'))
          .map(button => ({top: button.getBoundingClientRect().top,
            bottom: button.getBoundingClientRect().bottom})),
        masterMarks: Array.from(document.querySelectorAll('.master-meter-mark'))
          .map(mark => mark.textContent),
        masterMarkPointers: document.querySelectorAll('.master-meter-mark i').length,
        footerText: document.querySelector('footer')?.textContent,
        licenceDialog: box('.settings-dialog'),
        licenceClose: !!document.querySelector('.settings-dialog [aria-label="Close Settings"]'),
        licencePadInert: document.querySelector('.performance-surface')?.inert,
        mixerDialog: box('.mixer-dialog'),
        mixerScroll: box('.mixer-scroll'),
        mixerNavigationText: document.querySelector('.mixer-navigation')?.textContent,
        mixerScrollLeft: document.querySelector('.mixer-scroll')?.scrollLeft,
        mixerFlags: document.querySelectorAll('.mixer-strip-flags button').length,
        gainTicks: document.querySelectorAll('.mixer-dialog .gain-scale .gain-tick').length,
        gainTickPositions: (() => {
          const scale = document.querySelector('.mixer-dialog .gain-scale');
          if (!scale) return null;
          const bounds = scale.getBoundingClientRect();
          return Array.from(scale.querySelectorAll('.gain-tick:not(.gain-tick-zero)'))
            .map(tick => (tick.getBoundingClientRect().top + tick.getBoundingClientRect().height / 2
              - bounds.top) / bounds.height);
        })(),
        panReadout: document.querySelector('.mixer-pan output')?.textContent,
        masterGainReadout: document.querySelector('.master-fader>output')?.textContent,
        firstPadGainReadout: document.querySelector('.mixer-strip .mixer-level-heading output')?.textContent,
        masterMeter: box('.master-meter'), masterFader: box('.master-fader-track input'),
        masterFaderTrack: box('.master-fader-track'),
        mainFader: box('.mixer-master .mixer-level-input'),
        padFader: box('.mixer-strip:not(.mixer-master) .mixer-level-input'),
        zoomValue: document.querySelector('.wave-tuning-controls .rotary-control')?.getAttribute('aria-valuenow'),
        interactions,
        wavePrimary: box('.wave-frame-controls .wave-control-row:first-child'),
        waveTuning: box('.wave-tuning-controls'),
        waveRotaries: Array.from(document.querySelectorAll('.wave-tuning-controls .rotary-label'))
          .map(element => element.textContent),
        waveActions: document.querySelector('.wave-tuning-controls')?.textContent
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
        page = (DIST / "index.html").read_text(encoding="utf-8")
        data = page.replace("<script type=\"module\"", fixture + "<script type=\"module\"")
        data = data.replace("</body>", script + "</body>").encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_args):
        pass


def inspect(server_port: int, width: int, height: int, mode: str) -> dict:
    capture = os.environ.get("HYPERREAL_LAYOUT_CAPTURE") == "1"
    screenshot = ROOT / "build" / f"layout-{width}x{height}-{mode}.png"
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as profile:
        result = subprocess.run(
            [
                str(EDGE), "--headless=new", "--disable-gpu", "--no-first-run",
                "--disable-extensions", "--hide-scrollbars",
                *(["--force-prefers-reduced-motion"] if mode == "mixer-wheel-reduced" else []),
                "--user-data-dir=" + profile, "--virtual-time-budget=2500",
                f"--window-size={width},{height}", "--dump-dom",
                *([f"--screenshot={screenshot}"] if capture else []),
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
        panel_heights = {}
        for width, height, mode in (
            (640, 700, "waveform"), (640, 700, "amp"),
            (640, 700, "filter"), (640, 700, "lfo"),
            (640, 700, "loaded-waveform"), (640, 700, "loaded-waveform-wheel"),
            (640, 700, "mixer"), (640, 700, "mixer-wheel"),
            (640, 700, "mixer-wheel-reduced"),
            (640, 700, "mixer-main"), (640, 700, "master-wheel"),
            (640, 700, "kits"), (640, 700, "help"),
            (640, 700, "help-filter"),
            (820, 900, "waveform"), (820, 900, "loaded-waveform"),
            (820, 900, "mixer"), (820, 900, "help"),
            (640, 702, "waveform"), (640, 702, "loaded-waveform"),
            (640, 702, "filter"), (640, 702, "mixer"),
            (676, 742, "waveform"), (676, 742, "loaded-waveform"),
            (676, 742, "filter"),
            (766, 841, "waveform"), (766, 841, "loaded-waveform"),
            (812, 891, "waveform"), (812, 891, "loaded-waveform"),
            (1440, 1580, "waveform"),
        ):
            result = inspect(server.server_port, width + frame_width,
                             height + frame_height, mode)
            viewport = result["viewport"]
            assert viewport == {"width": width, "height": height}, (mode, viewport)
            if (width, height) in ((640, 702), (676, 742), (766, 841), (812, 891), (820, 900), (1440, 1580)):
                assert result["documentHeight"] <= height + 1, (mode, "page scroll", result)
            assert result["padCount"] == 16, (mode, "pad count", result)
            assert len({(box["top"], box["bottom"]) for box in result["tabPositions"]}) == 1, result
            assert result["masterMarks"] == ["0", "-6", "-12", "-24", "-36", "-48", "-60"], result
            assert result["masterMarkPointers"] == 0, result
            assert "LEFT-CLICK" not in result["footerText"] and "VOICES PER PAD" not in result["footerText"], result
            if mode != "master-wheel":
                assert result["masterGainReadout"] == "-8.0 dB", (mode, "master default", result)
            assert abs(result["masterMeter"]["height"] - result["masterFader"]["height"]) < 1, result
            assert result["masterFaderTrack"]["right"] - result["masterFaderTrack"]["left"] <= 66, result
            assert inside(result["lastPad"], viewport), (mode, "last pad clipped", result)
            assert inside(result["footer"], viewport), (mode, "footer clipped", result)
            panel_heights.setdefault((width, height), set()).add(result["panel"]["height"])
            if width == 820 and mode in ("loaded-waveform", "filter"):
                assert result["editorContent"]["height"] <= result["panel"]["clientHeight"], result
            if mode.startswith("mixer"):
                assert "PAD MIXER" not in result["mixerNavigationText"], result
            if mode == "kits":
                assert inside(result["kits"], viewport), (mode, "Kits clipped", result)
            if mode.startswith("help"):
                assert inside(result["helpDialog"], viewport), (mode, "Help clipped", result)
                assert result["helpTopics"] == 9, result
                assert result["helpTitle"] == ("Filter" if mode == "help-filter" else "Getting started"), result
            if mode == "loaded-waveform":
                assert result["wavePrimary"] and result["waveTuning"], result
                assert result["waveTuning"]["top"] >= result["wavePrimary"]["bottom"], result
                assert result["waveRotaries"][:3] == ["ZOOM", "COARSE", "FINE"], result
                assert "REVERSE" in result["waveActions"] and "SEMITONE SNAP" in result["waveActions"]
            if mode == "loaded-waveform-wheel":
                assert result["interactions"]["rotaryPrevented"] and result["zoomValue"] == "1", result
            if mode == "master-wheel":
                assert result["interactions"]["masterPrevented"], result
                assert result["masterGainReadout"] != "-8.0 dB", result
            if mode.startswith("mixer"):
                assert inside(result["mixerDialog"], viewport), (mode, "Mixer clipped", result)
                assert result["mixerScroll"]["scrollWidth"] > result["mixerScroll"]["clientWidth"]
                assert result["mixerFlags"] == 32
                assert result["gainTicks"] == 17 * 8
                if not mode.startswith("mixer-wheel"):
                    assert result["panReadout"] == "C", result
                if not mode.startswith("mixer-wheel"):
                    assert result["firstPadGainReadout"] == "-8.0 dB", result
                expected = [0, 6, 12, 24, 36, 48, 60]
                assert all(abs(actual - db / 60) < .02 for actual, db in
                           zip(result["gainTickPositions"], expected)), result
            if mode.startswith("mixer-wheel"):
                interaction = result["interactions"]
                assert interaction["scrollPrevented"], result
                if mode == "mixer-wheel-reduced":
                    assert interaction["scrollImmediate"] > 0, result
                else:
                    assert interaction["scrollImmediate"] == 0, result
                assert result["mixerScrollLeft"] > 0, result
                assert interaction["faderPrevented"] and interaction["panPrevented"], result
                assert result["firstPadGainReadout"] != "-8.0 dB" and result["panReadout"] != "C", result
            if mode == "mixer-main":
                assert result["mainFader"]["height"] > result["padFader"]["height"] + 60, result
            print(f"{width}x{height} {mode}: OK")
        assert all(len(heights) == 1 for heights in panel_heights.values()), panel_heights
        locked = inspect(server.server_port, 640 + frame_width,
                         700 + frame_height, "licence-locked")
        assert inside(locked["licenceDialog"], locked["viewport"]), locked
        assert not locked["licenceClose"] and locked["licencePadInert"], locked
        print("640x700 licence-locked: OK")
    finally:
        server.shutdown()
        thread.join(timeout=5)


if __name__ == "__main__":
    main()
