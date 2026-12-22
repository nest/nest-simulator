# -*- coding: utf-8 -*-
#
# event_camera_motion_direction.py
#
# This file is part of NEST.
#
# Copyright (C) 2004 The NEST Initiative
#
# NEST is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 2 of the License, or
# (at your option) any later version.
#
# NEST is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with NEST.  If not, see <http://www.gnu.org/licenses/>.

"""
Live motion direction from an event-based camera
------------------------------------------------

This example detects whether things in front of an event-based camera move left or right, and shows
the camera input, the network activity and the decision while the simulation runs.

The camera image is divided into blocks of ``binning x binning`` pixels; each block drives one
``event_stream_injector`` per polarity. For each pair of horizontally neighbouring blocks, two
direction-selective neurons follow the Barlow-Levick scheme: the rightward neuron is excited by the
left block and inhibited, with a delay, by the right block. A bar moving right excites it before the
delayed inhibition arrives; a bar moving left inhibits it first. The leftward neuron is the mirror
image. The decision compares the firing rates of the two populations.

The simulation runs in chunks of ``chunk`` ms. Before each chunk the camera events of that chunk are
pushed (or, with OpenEB, read by NEST itself); after it, a web page served by this script is updated
(at most ten times per second). Open http://localhost:8050 (``--port``) in a browser to see

- **camera input**: the raw events of every pixel next to the events per block that the injectors
  emit (ON - OFF),
- **direction map**: rightward minus leftward spikes per block pair, decaying over 300 ms,
- **network activity**: a scrolling raster of all direction-selective neurons,
- **output**: population rates and the current decision.

Sources (``--source``):

- ``synthetic`` (default): a vertical bar that sweeps back and forth; no camera needed.
- ``neuromorphic-drivers``: the first camera that
  `neuromorphic-drivers <https://github.com/neuromorphicsystems/neuromorphic-drivers>`_ finds, read in
  this script's loop between runs.
- ``openeb``: NEST reads the camera through OpenEB (NEST built with ``-Dwith-openeb``); pass the sensor
  size with ``--size``.

Usage: ``python event_camera_motion_direction.py [--source ...] [--binning 16] [--duration 30]``.
Add ``--no-plot`` to print the decisions instead. The page needs nothing beyond the Python standard
library; it receives server-sent events, so it updates without reloading.

See Also
~~~~~~~~

:doc:`event_camera_push`, :doc:`event_camera_openeb`

"""

import argparse
import base64
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import nest
import numpy as np

parser = argparse.ArgumentParser()
parser.add_argument("--source", choices=["synthetic", "neuromorphic-drivers", "openeb"], default="synthetic")
parser.add_argument("--size", type=int, nargs=2, default=None, help="sensor width and height (OpenEB)")
parser.add_argument("--binning", type=int, default=None, help="pixels per block side")
parser.add_argument("--duration", type=float, default=30.0, help="seconds of camera time")
parser.add_argument("--chunk", type=float, default=20.0, help="ms simulated per nest.Run() call")
parser.add_argument("--threads", type=int, default=1)
parser.add_argument("--no-plot", action="store_true", help="print decisions instead of serving the page")
parser.add_argument("--port", type=int, default=8050, help="port of the live web page")
parser.add_argument("--fast", action="store_true", help="synthetic camera: do not wait for the wall clock")
parser.add_argument(
    "--bias",
    action="append",
    default=[],
    metavar="NAME=VALUE",
    help="neuromorphic-drivers camera bias, e.g. diff_on=60 (repeatable); higher diff_on/diff_off and lower fo "
    "make the camera less sensitive to light flicker",
)
parser.add_argument(
    "--max-lag",
    type=float,
    default=100.0,
    help="ms the simulation may fall behind a live camera before camera time is skipped to catch up",
)
args, _ = parser.parse_known_args()  # ignores arguments of documentation builders

nest.verbosity = nest.VerbosityLevel.WARNING
nest.ResetKernel()
nest.local_num_threads = args.threads
nest.resolution = 1.0  # ms; coarse enough for camera input and keeps the network real-time capable

###############################################################################
# Camera sources. Each yields, per chunk ``(t0_us, t1_us]``, the events of that chunk as arrays
# ``t`` (us), ``x``, ``y``, ``on``. The synthetic camera paces itself to the wall clock; a real camera
# paces the loop by itself.


class SyntheticCamera:
    """A vertical bar sweeping right and left; ON events at its leading edge, OFF at its trailing edge."""

    width, height = 320, 240

    def __init__(self, bar_width=24, speed=0.25, realtime=True):
        self.realtime = realtime
        self.bar_width, self.speed = bar_width, speed  # pixels, pixels per ms
        self.rng = np.random.default_rng(1)
        self.start = None

    def position(self, t_ms):
        """Left edge of the bar and its direction (+1 right, -1 left): a triangle wave."""
        span = self.width - self.bar_width
        phase = (self.speed * t_ms) % (2 * span)
        return (phase, 1) if phase < span else (2 * span - phase, -1)

    def events(self, t0_us, t1_us):
        if self.start is None:
            self.start = time.monotonic()
        if self.realtime:
            time.sleep(max(0.0, self.start + t1_us * 1e-6 - time.monotonic()))
        t, x, y, on = [], [], [], []
        for t_us in range(t0_us, t1_us, 500):
            left, direction = self.position(t_us / 1000.0)
            right = left + self.bar_width
            lead, trail = (right, left) if direction > 0 else (left, right)
            for edge, polarity in ((lead, True), (trail, False)):
                ys = np.flatnonzero(self.rng.random(self.height) < 0.15)  # not every pixel fires
                t.append(t_us + self.rng.integers(1, 501, len(ys)))
                x.append(np.full(len(ys), min(int(edge), self.width - 1)))
                y.append(ys)
                on.append(np.full(len(ys), polarity))
        return np.concatenate(t), np.concatenate(x), np.concatenate(y), np.concatenate(on)

    def true_direction(self, t_ms):
        return self.position(t_ms)[1]


class NeuromorphicDriversCamera:
    """The first camera found by neuromorphic-drivers, read packet by packet until the chunk is complete.

    A live camera does not wait for the simulation. If the simulation falls more than ``max_lag_us``
    behind, the camera time that it could not process is skipped, so that the output stays current.
    """

    def __init__(self, biases, max_lag_us):
        import neuromorphic_drivers as nd

        try:
            options = {}
            if biases:
                model = getattr(nd, nd.list_devices()[0].name.name.lower())  # e.g. nd.prophesee_evk4
                options["configuration"] = model.Configuration(biases=model.Biases(**biases))
            self.device = nd.open(iterator_timeout=0.2, **options)
        except Exception as error:  # no camera connected, missing permissions, unknown bias, ...
            raise SystemExit(f"neuromorphic-drivers could not open a camera ({error}). Try --source synthetic.")
        self.max_lag_us = max_lag_us
        self.skipped_us = 0
        self.backlog = 0
        self.width, self.height = self.device.properties().width, self.device.properties().height
        self.packets = iter(self.device)
        self.origin = None  # camera time (us) of simulation time 0
        self.clock = None  # camera time (us) up to which all events have been read
        self.pending = []

    def read_packet(self):
        status, packet = next(self.packets)
        ring = status.ring  # every attribute access converts data, so read each one once
        if ring is not None:
            self.clock, self.backlog = ring.current_t, ring.backlog
            if self.origin is None:
                if ring.backlog > 0:  # recorded while the network was built: drop it
                    return
                self.origin = self.clock
        events = packet.polarity_events if packet is not None else None
        if events is not None and len(events) and self.origin is not None:
            self.pending.append(events)

    def events(self, t0_us, t1_us):
        # A packet can span more than one chunk, so read only while the chunk is not yet complete.
        while self.origin is None or self.clock - self.origin < t1_us:
            self.read_packet()
        # Packets still queued mean that the simulation is behind: read them to see by how much, and skip
        # camera time if it is more than max_lag_us. One long packet alone does not mean a lag.
        while self.backlog > 0:
            self.read_packet()
        behind = self.clock - self.origin - t1_us
        if behind > self.max_lag_us:  # skip ahead: this chunk then holds the newest events
            self.origin += behind
            self.skipped_us += behind
        ev = np.concatenate(self.pending) if self.pending else np.zeros(0, [("t", "<u8")])
        t = ev["t"].astype(np.int64) - self.origin
        now = t <= t1_us
        self.pending = [ev[~now]]
        ev, t = ev[now], t[now]
        keep = t > t0_us  # earlier events would be late
        return t[keep], ev["x"][keep], ev["y"][keep], ev["on"][keep]


if args.source == "synthetic":
    camera = SyntheticCamera(realtime=not args.fast)
    width, height = camera.width, camera.height
elif args.source == "neuromorphic-drivers":
    biases = {name: int(value) for name, value in (item.split("=") for item in args.bias)}
    camera = NeuromorphicDriversCamera(biases, args.max_lag * 1000.0)
    width, height = camera.width, camera.height
else:
    camera = None
    width, height = args.size or (1280, 720)

binning = args.binning or max(8, width // 40)
nx, ny = -(-width // binning), -(-height // binning)

###############################################################################
# One injector per block and polarity, and the stream that feeds them.

on = nest.Create("event_stream_injector", nx * ny)
off = nest.Create("event_stream_injector", nx * ny)
if camera is None:
    stream = nest.EventStream(width, height, on_nodes=on, off_nodes=off, binning=binning, source="openeb")
else:
    stream = nest.EventStream(width, height, on_nodes=on, off_nodes=off, binning=binning, time_origin=0)

###############################################################################
# Direction-selective neurons for each pair of neighbouring blocks ``(i, j)`` and ``(i + 1, j)``.
# Both polarities drive them: a moving edge produces ON or OFF events depending on its contrast.

left_blocks = [j * nx + i for j in range(ny) for i in range(nx - 1)]
right_blocks = [j * nx + i + 1 for j in range(ny) for i in range(nx - 1)]
n_det = len(left_blocks)

params = {"tau_m": 10.0, "tau_syn_ex": 2.0, "tau_syn_in": 30.0, "t_ref": 2.0}
rightward = nest.Create("iaf_psc_exp", n_det, params=params)
leftward = nest.Create("iaf_psc_exp", n_det, params=params)

exc = {"weight": 100.0, "delay": 2.0}  # pA, ms
inh = {"weight": -300.0, "delay": 20.0}  # about the time an edge needs to cross a block
for pop in (on, off):
    nest.Connect(pop[left_blocks], rightward, "one_to_one", exc)
    nest.Connect(pop[right_blocks], rightward, "one_to_one", inh)
    nest.Connect(pop[right_blocks], leftward, "one_to_one", exc)
    nest.Connect(pop[left_blocks], leftward, "one_to_one", inh)

det_rec = nest.Create("spike_recorder")
nest.Connect(rightward + leftward, det_rec)

right_first, left_first = rightward.tolist()[0], leftward.tolist()[0]

###############################################################################
# Live web page. A small HTTP server in a background thread serves one HTML page and streams the
# latest state to it as server-sent events; the page draws it on canvases. The simulation loop only
# publishes a JSON snapshot, so a slow or closed browser never slows the simulation down.

PAGE = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>NEST motion direction</title>
<style>
:root {
  --bg: #f6f7f9; --card: #ffffff; --line: #e3e6eb; --fg: #14171c; --muted: #646b76; --faint: #9aa1ab;
  --right: #0f9d6b; --left: #c2367e; --on: #d64532; --off: #2f6fd6; --accent: #3a5bd9;
  --shadow: 0 1px 2px rgba(20, 23, 28, .05), 0 8px 24px rgba(20, 23, 28, .06);
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #0d0f13; --card: #161a20; --line: #262b33; --fg: #eef0f3; --muted: #9aa1ab; --faint: #5d6570;
    --right: #34d39a; --left: #f472b6; --on: #ff7a66; --off: #6aa2ff; --accent: #8ea6ff;
    --shadow: 0 1px 2px rgba(0, 0, 0, .3), 0 8px 24px rgba(0, 0, 0, .25);
  }
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--fg);
  font: 15px/1.45 "Inter", "Segoe UI", system-ui, -apple-system, sans-serif; -webkit-font-smoothing: antialiased; }
main { max-width: 1240px; margin: 0 auto; padding: 28px 16px 40px; }
header {
  display: flex; flex-wrap: wrap; gap: 16px 32px; align-items: flex-end; justify-content: space-between;
  margin-bottom: 20px;
}
.eyebrow { font-size: 12px; letter-spacing: .08em; text-transform: uppercase; color: var(--accent); font-weight: 600; }
h1 { font-size: clamp(24px, 3.2vw, 34px); line-height: 1.15; margin: 4px 0 6px; letter-spacing: -.02em; }
.lede { color: var(--muted); max-width: 62ch; margin: 0; }
.chips { display: flex; flex-wrap: wrap; gap: 8px; }
.chip { background: var(--card); border: 1px solid var(--line); border-radius: 999px; padding: 6px 12px;
  font-size: 13px; color: var(--muted); font-variant-numeric: tabular-nums; white-space: nowrap; }
.chip b { color: var(--fg); font-weight: 600; }
.chip.warn b { color: #d98a00; }
.card {
  background: var(--card); border: 1px solid var(--line); border-radius: 16px; box-shadow: var(--shadow);
  padding: 18px; min-width: 0;
}
.card h2 { font-size: 15px; margin: 0; letter-spacing: -.01em; }
.card .sub { color: var(--muted); font-size: 13px; margin: 2px 0 12px; }
.step {
  display: inline-grid; place-items: center; width: 20px; height: 20px; border-radius: 50%; background: var(--accent);
  color: var(--card); font-size: 11px; font-weight: 700; margin-right: 8px; vertical-align: 1px; }
.top { display: grid; grid-template-columns: minmax(260px, 1fr) minmax(0, 2.2fr); gap: 16px; margin-bottom: 16px; }
@media (max-width: 820px) { .top { grid-template-columns: 1fr; } }
.verdict { display: flex; flex-direction: column; justify-content: space-between; gap: 14px; }
.arrow { font-size: 96px; line-height: 1; font-weight: 300; transition: color .2s, transform .2s; color: var(--faint); }
.verdict-label { font-size: 22px; font-weight: 650; letter-spacing: -.01em; }
.bar { display: flex; height: 10px; border-radius: 999px; overflow: hidden; background: var(--line); }
.bar div { transition: width .25s; }
.bar .r { background: var(--right); } .bar .l { background: var(--left); }
.bar-legend {
  display: flex; justify-content: space-between; font-size: 12px; color: var(--muted); margin-top: 6px;
  font-variant-numeric: tabular-nums;
}
.grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(100%, 380px), 1fr)); gap: 16px; }
canvas { width: 100%; display: block; border-radius: 8px; }
canvas.heat { image-rendering: pixelated; background: var(--bg); }
#raster { height: 220px; } #rates { height: 220px; }
.pair { display: grid; grid-template-columns: 1fr; gap: 12px; }
.pair figure { margin: 0; min-width: 0; }
.pair figcaption { font-size: 12px; color: var(--faint); margin-top: 4px; }
.legend { display: flex; flex-wrap: wrap; gap: 14px; font-size: 12px; color: var(--muted); margin-top: 10px; }
.legend i {
  display: inline-block; width: 10px; height: 10px; border-radius: 3px; margin-right: 6px; vertical-align: -1px;
}
svg text { font-family: inherit; }
.net { width: 100%; height: auto; display: block; }
footer { color: var(--faint); font-size: 12px; margin-top: 18px; }
code { font-family: ui-monospace, "Cascadia Code", Consolas, monospace; font-size: .92em; }
</style></head><body><main>

<header>
  <div>
    <div class="eyebrow">NEST &middot; event camera &middot; live</div>
    <h1>Which way is it moving?</h1>
    <p class="lede">An event camera reports brightness changes pixel by pixel. A spiking network, simulated in NEST
    while the camera streams, compares neighbouring image regions and votes whether things move left or right.</p>
  </div>
  <div class="chips">
    <span class="chip">simulated <b id="c-sim">&ndash;</b></span>
    <span class="chip" id="chip-rt">speed <b id="c-rt">&ndash;</b></span>
    <span class="chip">camera <b id="c-ev">&ndash;</b></span>
    <span class="chip" id="chip-skip">camera time skipped <b id="c-skip">&ndash;</b></span>
  </div>
</header>

<section class="top">
  <div class="card verdict">
    <div>
      <h2>Decision</h2>
      <div class="sub">vote of the last 100&nbsp;ms</div>
    </div>
    <div><div class="arrow" id="arrow">&ndash;</div>
      <div class="verdict-label" id="verdict">Waiting for the simulation&hellip;</div></div>
    <div>
      <div class="bar"><div class="r" id="bar-r" style="width:50%"></div><div class="l" id="bar-l" style="width:50%">
        </div></div>
      <div class="bar-legend"><span id="lr">rightward &ndash;</span><span id="ll">leftward &ndash;</span></div>
    </div>
  </div>
  <div class="card">
    <h2>The network</h2>
    <div class="sub">a Barlow&ndash;Levick motion detector for every pair of neighbouring blocks</div>
    <svg class="net" viewBox="0 0 870 200" role="img" aria-label="Network diagram">
      <defs>
        <marker id="ah" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7"
          orient="auto-start-reverse">
          <path d="M0,0 L10,5 L0,10 z" fill="var(--right)"/></marker>
        <marker id="bar" viewBox="0 0 10 10" refX="5" refY="5" markerWidth="8" markerHeight="8" orient="auto">
          <path d="M5,0 L5,10" stroke="var(--left)" stroke-width="3"/></marker>
        <marker id="flow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto">
          <path d="M0,0 L10,5 L0,10 z" fill="var(--faint)"/></marker>
      </defs>
      <!-- camera -->
      <rect x="6" y="40" width="120" height="84" rx="10" fill="none" stroke="var(--line)" stroke-width="2"/>
      <g stroke="var(--line)"><path d="M46 40 V124 M86 40 V124 M6 68 H126 M6 96 H126"/></g>
      <rect x="46" y="68" width="40" height="28" fill="var(--accent)" opacity=".18"/>
      <text x="66" y="146" text-anchor="middle" font-size="13" font-weight="600" fill="var(--fg)">Camera</text>
      <text x="66" y="163" text-anchor="middle" font-size="12" fill="var(--muted)" id="n-cam">pixels</text>
      <text x="66" y="179" text-anchor="middle" font-size="12" fill="var(--muted)" id="n-blk">blocks</text>
      <line x1="134" y1="82" x2="186" y2="82" stroke="var(--faint)" stroke-width="2" marker-end="url(#flow)"/>
      <!-- injectors -->
      <g font-size="12">
        <rect x="196" y="28" width="132" height="40" rx="9" fill="var(--bg)" stroke="var(--line)"/>
        <text x="262" y="45" text-anchor="middle" font-weight="600" fill="var(--fg)">block A</text>
        <text x="262" y="60" text-anchor="middle" fill="var(--muted)">ON + OFF injectors</text>
        <rect x="196" y="98" width="132" height="40" rx="9" fill="var(--bg)" stroke="var(--line)"/>
        <text x="262" y="115" text-anchor="middle" font-weight="600" fill="var(--fg)">block B (right of A)</text>
        <text x="262" y="130" text-anchor="middle" fill="var(--muted)">ON + OFF injectors</text>
        <text x="262" y="166" text-anchor="middle" fill="var(--muted)" id="n-inj">event_stream_injector</text>
      </g>
      <!-- detectors -->
      <g font-size="12">
        <circle cx="560" cy="48" r="24" fill="none" stroke="var(--right)" stroke-width="2.5"/>
        <text x="560" y="53" text-anchor="middle" font-size="18" fill="var(--right)">&rarr;</text>
        <circle cx="560" cy="122" r="24" fill="none" stroke="var(--left)" stroke-width="2.5"/>
        <text x="560" y="127" text-anchor="middle" font-size="18" fill="var(--left)">&larr;</text>
        <text x="560" y="166" text-anchor="middle" fill="var(--muted)" id="n-det">iaf_psc_exp</text>
      </g>
      <!-- excitation (fast) -->
      <path d="M328 46 C 420 40, 470 44, 534 47" fill="none" stroke="var(--right)" stroke-width="2.2"
        marker-end="url(#ah)"/>
      <path d="M328 120 C 420 126, 470 124, 534 123" fill="none" stroke="var(--right)" stroke-width="2.2"
        marker-end="url(#ah)"/>
      <!-- inhibition (delayed) -->
      <path d="M328 112 C 430 96, 480 74, 538 60" fill="none" stroke="var(--left)" stroke-width="2.2"
        stroke-dasharray="5 4" marker-end="url(#bar)"/>
      <path d="M328 56 C 430 72, 480 96, 538 110" fill="none" stroke="var(--left)" stroke-width="2.2"
        stroke-dasharray="5 4" marker-end="url(#bar)"/>
      <!-- legend -->
      <g font-size="12" fill="var(--muted)">
        <line x1="668" y1="40" x2="696" y2="40" stroke="var(--right)" stroke-width="2.2"/>
        <text x="704" y="44" id="t-exc">excites, 2 ms</text>
        <line x1="668" y1="62" x2="696" y2="62" stroke="var(--left)" stroke-width="2.2" stroke-dasharray="5 4"/>
        <text x="704" y="66" id="t-inh">inhibits, 20 ms</text>
        <text x="668" y="104" fill="var(--fg)" font-weight="600">Why it works</text>
        <text x="668" y="122">Moving right, an edge hits</text>
        <text x="668" y="138">A first: &rarr; fires before</text>
        <text x="668" y="154">B&rsquo;s delayed inhibition</text>
        <text x="668" y="170">arrives. &larr; is silenced.</text>
      </g>
    </svg>
  </div>
</section>

<section class="grid">
  <div class="card">
    <h2><span class="step">1</span>What the camera sees</h2>
    <div class="sub">events since the last update: every pixel, and summed per block as NEST receives them</div>
    <div class="pair">
      <figure id="raw-fig"><canvas id="raw" class="heat"></canvas><figcaption>raw events, every pixel</figcaption>
        </figure>
      <figure><canvas id="input" class="heat"></canvas><figcaption id="blk-cap">per block</figcaption></figure>
    </div>
    <div class="legend"><span><i style="background:var(--on)"></i>more ON (brighter)</span><span>
      <i style="background:var(--off)"></i>more OFF (darker)</span></div>
  </div>
  <div class="card">
    <h2><span class="step">2</span>Where motion is detected</h2>
    <div class="sub">which detector of each block pair fired more, fading over 0.3&nbsp;s</div>
    <canvas id="map" class="heat"></canvas>
    <div class="legend"><span><i style="background:var(--right)"></i>rightward</span><span>
      <i style="background:var(--left)"></i>leftward</span></div>
  </div>
  <div class="card">
    <h2><span class="step">3</span>Spikes of the detectors</h2>
    <div class="sub">every dot is one spike of one direction-selective neuron</div>
    <canvas id="raster"></canvas>
  </div>
  <div class="card">
    <h2><span class="step">4</span>The vote over time</h2>
    <div class="sub">total firing rate of each population; the larger one decides</div>
    <canvas id="rates"></canvas>
    <div class="legend"><span><i style="background:var(--right)"></i>rightward neurons</span><span>
      <i style="background:var(--left)"></i>leftward neurons</span></div>
  </div>
</section>

<footer>Simulated with NEST&rsquo;s <code>event_stream</code> backend; the camera time NEST cannot keep up with is
skipped so that the decision stays current.</footer>
</main>
<script>
const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const rgb = c => {
  const m = c.match(/[0-9a-f]{2}/gi);
  return m ? m.slice(0, 3).map(x => parseInt(x, 16)) : [128, 128, 128];
};
const $ = id => document.getElementById(id);
const LABEL = { "→": "Moving right", "←": "Moving left", "–": "No motion", "?": "Undecided" };

function heat(id, w, h, vals, lo, hi) {  // -1 -> lo, 0 -> background, +1 -> hi
  const c = $(id);
  if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
  const ctx = c.getContext("2d"), img = ctx.createImageData(w, h), bg = rgb(css("--bg"));
  for (let k = 0; k < w * h; k++) {
    const v = Math.max(-1, Math.min(1, vals[k])), tgt = v >= 0 ? hi : lo, a = Math.sqrt(Math.abs(v));
    for (let ch = 0; ch < 3; ch++) img.data[4 * k + ch] = bg[ch] + a * (tgt[ch] - bg[ch]);
    img.data[4 * k + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
}
function raw(s) {  // 0: no event, 1: ON, 2: OFF, per pixel of a downsampled sensor image
  const c = $("raw"), bytes = Uint8Array.from(atob(s.raw), ch => ch.charCodeAt(0));
  if (c.width !== s.raw_w || c.height !== s.raw_h) { c.width = s.raw_w; c.height = s.raw_h; }
  const ctx = c.getContext("2d"), img = ctx.createImageData(s.raw_w, s.raw_h);
  const colours = [rgb(css("--bg")), rgb(css("--on")), rgb(css("--off"))];
  for (let k = 0; k < bytes.length; k++) {
    const col = colours[bytes[k]];
    img.data[4 * k] = col[0]; img.data[4 * k + 1] = col[1]; img.data[4 * k + 2] = col[2]; img.data[4 * k + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
}
function setup(id) {
  const c = $(id), r = window.devicePixelRatio || 1, w = c.clientWidth, h = c.clientHeight;
  if (c.width !== Math.round(w * r) || c.height !== Math.round(h * r)) {
    c.width = Math.round(w * r); c.height = Math.round(h * r);
  }
  const ctx = c.getContext("2d"); ctx.setTransform(r, 0, 0, r, 0, 0); ctx.clearRect(0, 0, w, h);
  ctx.font = "11px Inter, 'Segoe UI', system-ui, sans-serif"; return [ctx, w, h];
}
function timeAxis(ctx, w, h, span, pad) {
  ctx.strokeStyle = css("--line"); ctx.fillStyle = css("--faint"); ctx.lineWidth = 1; ctx.textAlign = "center";
  for (let s = 0; s <= span; s += span / (span > 1500 ? 3 : 4)) {
    const x = pad + (w - pad - 4) * (1 - s / span);
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h - 16); ctx.stroke();
    ctx.fillText(s === 0 ? "now" : `−${(s / 1000).toFixed(s % 1000 ? 2 : 0)} s`,
                 Math.min(w - 14, Math.max(pad + 14, x)), h - 3);
  }
  ctx.textAlign = "left";
}
function draw(s) {
  $("c-sim").textContent = `${(s.t / 1000).toFixed(1)} s`;
  history.push([s.t, s.wall]);
  while (history.length > 2 && s.wall - history[0][1] > 3) history.shift();
  const [t_old, wall_old] = history[0];
  const rt = s.wall > wall_old ? (s.t - t_old) / 1000 / (s.wall - wall_old) : 1;
  $("c-rt").textContent = rt >= 0.95 ? "real time" : `${rt.toFixed(2)}× real time`;
  $("chip-rt").classList.toggle("warn", rt < 0.95);
  $("c-ev").textContent = `${(s.events_per_s / 1e6).toFixed(2)} M events/s`;
  $("c-skip").textContent = s.skipped_s == null ? "n/a" : `${s.skipped_s.toFixed(1)} s`;
  $("chip-skip").classList.toggle("warn", (s.skipped_s || 0) > 0);
  $("n-cam").textContent = `${s.width} × ${s.height} pixels`;
  $("n-blk").textContent = `${s.nx} × ${s.ny} blocks of ${s.binning} px`;
  $("n-inj").textContent = `${2 * s.nx * s.ny} event_stream_injector nodes`;
  $("n-det").textContent = `${2 * s.n_det} iaf_psc_exp neurons`;
  $("t-exc").textContent = `excites, ${s.exc_delay} ms`;
  $("t-inh").textContent = `inhibits, ${s.inh_delay} ms delay`;

  const R = css("--right"), L = css("--left");
  heat("input", s.nx, s.ny, s.input, rgb(css("--off")), rgb(css("--on")));
  $("blk-cap").textContent = `per block of ${s.binning} × ${s.binning} px`;
  if (s.raw) raw(s); else $("raw-fig").style.display = "none";
  heat("map", s.nx - 1, s.ny, s.map, rgb(L), rgb(R));

  let [ctx, w, h] = setup("raster"); const pad = 70;
  timeAxis(ctx, w, h, 1000, pad);
  const ph = h - 20;
  ctx.fillStyle = css("--muted");
  ctx.fillText("leftward", 6, ph * 0.25 + 4); ctx.fillText("rightward", 6, ph * 0.75 + 4);
  ctx.fillStyle = css("--line"); ctx.fillRect(pad, ph / 2, w - pad, 1);
  for (let k = 0; k < s.raster_t.length; k++) {
    const n = s.raster_n[k];
    ctx.fillStyle = n >= s.n_det ? L : R;
    ctx.fillRect(pad + (w - pad - 4) * (1 + s.raster_t[k] / 1000), ph * (1 - (n + 0.5) / (2 * s.n_det)), 2, 2);
  }

  [ctx, w, h] = setup("rates");
  const top = Math.max(100, 1.15 * Math.max(...s.rates_r, ...s.rates_l, 0));
  timeAxis(ctx, w, h, 3000, 46);
  const yh = h - 20;
  ctx.fillStyle = css("--faint");
  ctx.fillText(`${Math.round(top)}/s`, 4, 12); ctx.fillText("0", 4, yh);
  for (const [key, colour] of [["rates_r", R], ["rates_l", L]]) {
    ctx.strokeStyle = colour; ctx.lineWidth = 2; ctx.lineJoin = "round"; ctx.beginPath();
    s[key].forEach((v, k) => {
      const x = 46 + (w - 50) * (1 + s.times[k] / 3000), y = yh - (yh - 6) * v / top;
      k ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
    });
    ctx.stroke();
  }

  const arrow = $("arrow");
  arrow.textContent = s.decision;
  arrow.style.color = s.decision === "→" ? R : s.decision === "←" ? L : css("--faint");
  $("verdict").textContent = (LABEL[s.decision] || s.decision) + (s.done ? " · finished" : "");
  const total = s.vote_r + s.vote_l, pr = total > 0 ? 100 * s.vote_r / total : 50;
  $("bar-r").style.width = `${pr}%`; $("bar-l").style.width = `${100 - pr}%`;
  $("lr").textContent = `rightward ${Math.round(s.vote_r)}/s`;
  $("ll").textContent = `leftward ${Math.round(s.vote_l)}/s`;
}
let last = null;
const history = [];  // (simulated ms, wall-clock s) of the last 3 s, for the current speed
const source = new EventSource("/events");
source.onmessage = e => { last = JSON.parse(e.data); draw(last); };
source.onerror = () => { if (last && last.done) source.close(); };
addEventListener("resize", () => last && draw(last));
matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => last && draw(last));
</script></body></html>
"""


class LiveView:
    """Serves ``PAGE`` and streams the latest published state to every open page."""

    def __init__(self, port):
        self.state, self.version, self.cond = None, 0, threading.Condition()
        view = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_GET(self):
                if self.path == "/events":
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream")
                    self.send_header("Cache-Control", "no-cache")
                    self.end_headers()
                    seen = 0
                    try:
                        while True:
                            with view.cond:
                                view.cond.wait_for(lambda: view.version != seen, timeout=10.0)
                                fresh, seen, state = view.version != seen, view.version, view.state
                            self.wfile.write(f"data: {state}\n\n".encode() if fresh else b": keep-alive\n\n")
                            self.wfile.flush()
                    except OSError:  # the page was closed
                        return
                body = PAGE.encode() if self.path == "/" else b""
                self.send_response(200 if body else 404)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        self.server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
        self.server.daemon_threads = True
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def publish(self, state):
        with self.cond:
            self.state, self.version = json.dumps(state), self.version + 1
            self.cond.notify_all()


raster_ms, history_ms = 1000.0, 3000.0
times, rates_r, rates_l = [], [], []
dir_map = np.zeros((ny, nx - 1))
raster_t, raster_n = np.zeros(0), np.zeros(0)
view = None
if not args.no_plot:
    view = LiveView(args.port)
    print(f"Live view: open http://localhost:{args.port} in a browser.")

###############################################################################
# The loop: push a chunk and run it. Reading state back from NEST costs more than simulating a chunk,
# so the recorder and the injector counters are read only when the page is updated (at most ten times
# per second), at the end of each second and at the end. The chunks of one second share a
# ``RunManager``, which avoids preparing the simulation for every chunk; after each second the spike
# recorder is cleared so that reading it stays cheap.

chunk = args.chunk
n_chunks = int(args.duration * 1000.0 / chunk)
per_second = max(1, int(1000.0 / chunk))
correct = decided = 0
RIGHT, LEFT, NONE = "→", "←", "–"  # arrows and a dash
decision, recent_r, recent_l = NONE, 0.0, 0.0
sim_time = draw_time = 0.0  # wall-clock seconds spent in Run() and in reading and publishing
last_draw = 0.0
emitted = np.zeros(2 * nx * ny)
n_read = 0  # recorder events already processed
n_seen = 0  # chunks already evaluated
wall_start = time.monotonic()


def observe(k):
    """Read what NEST recorded since the last call (chunks ``n_seen`` to ``k``) and update the state."""
    global n_read, n_seen, emitted, img, dir_map, raster_t, raster_n, decision, recent_r, recent_l
    global correct, decided
    new_chunks = k + 1 - n_seen
    # camera input per block, averaged over the new chunks: counted while pushing, or, when NEST reads
    # the camera itself, from the injectors' counters (reading those from NEST is slower)
    if camera is None:
        now = np.array(on.get("events_emitted") + off.get("events_emitted"), dtype=float)
        pushed[:] = now - emitted
        emitted = now
    img = (pushed[: nx * ny] - pushed[nx * ny :]) / new_chunks
    pushed[:] = 0

    ev = det_rec.events
    s, st = ev["senders"][n_read:].astype(int), ev["times"][n_read:]
    n_read += len(s)
    is_r = s < left_first
    # a spike at time t belongs to the chunk ending at or after t
    idx = np.clip(np.ceil(st / chunk).astype(int) - 1 - n_seen, 0, new_chunks - 1)
    counts_r = np.bincount(idx[is_r], minlength=new_chunks)
    counts_l = np.bincount(idx[~is_r], minlength=new_chunks)
    for j in range(new_chunks):
        times.append((n_seen + j + 1) * chunk)
        rates_r.append(counts_r[j] / chunk * 1000.0)
        rates_l.append(counts_l[j] / chunk * 1000.0)
        # decision over the last 100 ms
        recent_r, recent_l = sum(rates_r[-5:]), sum(rates_l[-5:])
        if recent_r + recent_l < 50.0:
            decision = NONE
        elif recent_r > 1.5 * recent_l:
            decision = RIGHT
        elif recent_l > 1.5 * recent_r:
            decision = LEFT
        else:
            decision = "?"
        if isinstance(camera, SyntheticCamera) and decision in (RIGHT, LEFT) and n_seen + j >= 5:
            decided += 1
            correct += (decision == RIGHT) == (camera.true_direction(times[-1] - 50.0) > 0)
    del times[: -int(history_ms / chunk)], rates_r[: -int(history_ms / chunk)], rates_l[: -int(history_ms / chunk)]
    n_seen = k + 1

    chunk_map = np.bincount(s[is_r] - right_first, minlength=n_det)
    chunk_map -= np.bincount(s[~is_r] - left_first, minlength=n_det)
    dir_map = np.exp(-new_chunks * chunk / 300.0) * dir_map + chunk_map.reshape(ny, nx - 1)
    now_ms = n_seen * chunk
    raster_t = np.concatenate([raster_t, st])
    raster_n = np.concatenate([raster_n, np.where(is_r, s - right_first, s - left_first + n_det)])
    keep = raster_t > now_ms - raster_ms
    raster_t, raster_n = raster_t[keep], raster_n[keep]


def raw_image():
    """The raw events since the last update as base64 bytes (0 none, 1 ON, 2 OFF), or None with OpenEB."""
    if camera is None:
        return None
    pixels = np.where(raw_on + raw_off == 0, 0, np.where(raw_on >= raw_off, 1, 2)).astype(np.uint8)
    raw_on[:] = 0
    raw_off[:] = 0
    return base64.b64encode(pixels.tobytes()).decode()


img = np.zeros(nx * ny)
pushed = np.zeros(2 * nx * ny)  # events per injector since the last observation
raw_step = max(1, width // 320)  # the raw image is shown at about 320 pixels width
raw_w, raw_h = -(-width // raw_step), -(-height // raw_step)
raw_on, raw_off = np.zeros(raw_w * raw_h), np.zeros(raw_w * raw_h)  # events per pixel since the last update
for first in range(0, n_chunks, per_second):
    with nest.RunManager():
        last_k = min(first + per_second, n_chunks) - 1
        for k in range(first, last_k + 1):
            t0 = k * chunk
            if camera is not None:
                t, x, y, pol = camera.events(int(t0 * 1000), int((t0 + chunk) * 1000))
                stream.push(t=t, x=x, y=y, on=pol, clock=int((t0 + chunk) * 1000))
                if not args.no_plot:
                    block = (y // binning).astype(np.int64) * nx + x // binning + np.where(pol, 0, nx * ny)
                    pushed += np.bincount(block, minlength=2 * nx * ny)
                    pixel = (y // raw_step).astype(np.int64) * raw_w + x // raw_step
                    raw_on += np.bincount(pixel[pol], minlength=raw_w * raw_h)
                    raw_off += np.bincount(pixel[~pol], minlength=raw_w * raw_h)
            tic = time.monotonic()
            nest.Run(chunk)
            sim_time += time.monotonic() - tic

            if view is None:  # --no-plot
                if k % 25 == 24 or k == last_k:
                    observe(k)
                if k % 25 == 24:
                    print(
                        f"t = {t0 + chunk:7.0f} ms  rightward {recent_r / 5:7.0f}/s  "
                        f"leftward {recent_l / 5:7.0f}/s  {decision}"
                    )
                continue
            tic = time.monotonic()
            if tic - last_draw < 0.1 and k < last_k:
                continue
            last_draw = tic
            observe(k)
            now_ms = n_seen * chunk
            view.publish(
                {
                    "t": now_ms,
                    "wall": tic - wall_start,
                    "events_per_s": float(np.abs(img).sum()) / chunk * 1000.0,
                    "width": width,
                    "height": height,
                    "binning": binning,
                    "exc_delay": exc["delay"],
                    "inh_delay": inh["delay"],
                    "skipped_s": getattr(camera, "skipped_us", None) and camera.skipped_us / 1e6,
                    "vote_r": recent_r / 5,
                    "vote_l": recent_l / 5,
                    "nx": nx,
                    "ny": ny,
                    "n_det": n_det,
                    "input": np.round(img / max(5.0, np.abs(img).max()), 3).tolist(),
                    "raw": raw_image(),
                    "raw_w": raw_w,
                    "raw_h": raw_h,
                    "map": np.round(dir_map / max(1.0, np.abs(dir_map).max()), 3).ravel().tolist(),
                    "raster_t": np.round(raster_t - now_ms, 1).tolist(),
                    "raster_n": raster_n.astype(int).tolist(),
                    "times": (np.array(times) - now_ms).tolist(),
                    "rates_r": rates_r,
                    "rates_l": rates_l,
                    "decision": decision,
                    "done": k == n_chunks - 1,
                }
            )
            draw_time += time.monotonic() - tic
    det_rec.n_events = 0
    n_read = 0

wall = time.monotonic() - wall_start
status = stream.get()
print(
    f"{n_seen * chunk:.0f} ms simulated in {wall:.1f} s wall-clock time; camera events: {status['events_delivered']} "
    f"delivered, {status['events_late']} late."
)
print(
    f"Per {chunk:.0f} ms chunk: {1000 * sim_time / n_seen:.1f} ms in Run(), "
    f"{1000 * draw_time / n_seen:.1f} ms reading and publishing."
)
if decided:
    print(f"Synthetic bar: {correct} of {decided} decisions correct ({100.0 * correct / decided:.0f} %).")

if view is not None:
    try:
        input("The page keeps showing the last state. Press Enter to stop the server. ")
    except EOFError:  # no terminal
        pass
