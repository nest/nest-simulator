# -*- coding: utf-8 -*-
#
# event_camera_neuromorphic_drivers.py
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
Live input from an event-based camera with neuromorphic-drivers
---------------------------------------------------------------

This example streams the events of an event-based camera into a running NEST simulation. Each 4 x 4
pixel block drives one ``event_stream_injector`` per polarity, and one integrate-and-fire neuron per
block integrates its ON events. The simulation runs in real time: before each update step, NEST waits
until the camera has delivered all events of that step.

The camera is read with `neuromorphic-drivers <https://github.com/neuromorphicsystems/neuromorphic-drivers>`_
(``pip install neuromorphic_drivers``), which supports Prophesee, iniVation, CenturyArks, IDS and Lucid
cameras without a vendor SDK. Without the package or a camera, the example uses a synthetic camera that
shows a moving bar.

See Also
~~~~~~~~

:doc:`event_camera_openeb`

"""

###############################################################################
# Import the required modules. ``neuromorphic_drivers`` is optional.

import time
from types import SimpleNamespace

import matplotlib.pyplot as plt
import nest
import numpy as np

try:
    import neuromorphic_drivers as nd
except ImportError:
    nd = None

nest.verbosity = nest.VerbosityLevel.WARNING
nest.ResetKernel()
nest.local_num_threads = 2

simulation_time = 2000.0  # ms of camera time, simulated in real time
binning = 4  # side length of the pixel blocks that drive one node

###############################################################################
# Stand-in for a neuromorphic-drivers device. It yields ``(status, packet)`` pairs in real time;
# ``packet.polarity_events`` has fields ``t`` (us), ``x``, ``y`` and ``on``, and
# ``status.ring.current_t`` is the camera clock. The scene is a vertical bar moving right: its leading
# edge produces ON events, its trailing edge OFF events.


class SyntheticCamera:
    width, height = 320, 240

    def __init__(self, bar_width=20, speed=0.4, packet_us=1000):
        self.bar_width = bar_width
        self.speed = speed  # pixels per millisecond
        self.packet_us = packet_us

    def properties(self):
        return SimpleNamespace(width=self.width, height=self.height)

    def __iter__(self):
        dtype = [("t", "<u8"), ("x", "<u2"), ("y", "<u2"), ("on", "?")]
        rng = np.random.default_rng(42)
        start = time.monotonic()
        t_us = 0
        while True:
            # real-time pacing
            time.sleep(max(0.0, start + (t_us + self.packet_us) * 1e-6 - time.monotonic()))
            edges = []
            for edge, on in ((self.speed * t_us / 1000.0, True), (self.speed * t_us / 1000.0 - self.bar_width, False)):
                x = int(edge) % self.width
                ys = np.flatnonzero(rng.random(self.height) < 0.3)  # not every pixel fires in every packet
                events = np.zeros(len(ys), dtype=dtype)
                events["t"] = t_us + rng.integers(0, self.packet_us, len(ys))
                events["x"], events["y"], events["on"] = x, ys, on
                edges.append(events)
            events = np.sort(np.concatenate(edges), order="t")
            t_us += self.packet_us
            yield SimpleNamespace(ring=SimpleNamespace(current_t=t_us)), SimpleNamespace(polarity_events=events)


def open_camera():
    """Open the first connected camera, or the synthetic one."""
    if nd is not None:
        try:
            # lets the feeder stop when no data arrives
            return nd.open(iterator_timeout=0.1)
        except Exception as error:  # no camera connected, missing permissions, ...
            print(f"No event camera available ({error}); using a synthetic camera.")
    return SyntheticCamera()


###############################################################################
# One ``event_stream_injector`` per pixel block and polarity. Pixel ``(x, y)`` drives element
# ``(y // binning) * nx + x // binning``. NEST updates every node in every time slice, so binning keeps
# large sensors real-time capable.

camera = open_camera()
width, height = camera.properties().width, camera.properties().height
nx, ny = -(-width // binning), -(-height // binning)  # ceil division
on_blocks = nest.Create("event_stream_injector", nx * ny)
off_blocks = nest.Create("event_stream_injector", nx * ny)

###############################################################################
# One neuron per block fires when the block sees several ON events in quick succession.

neurons = nest.Create("iaf_psc_exp", nx * ny, params={"tau_m": 10.0, "V_th": -60.0})
nest.Connect(on_blocks, neurons, "one_to_one", {"weight": 300.0, "delay": 1.0})

recorder = nest.Create("spike_recorder")
nest.Connect(neurons, recorder)

###############################################################################
# The feeder reads the camera on a background thread while ``nest.Simulate`` runs and marks the
# stream as live, so the simulation waits for the camera.

stream = nest.EventStream(width, height, on_nodes=on_blocks, off_nodes=off_blocks, binning=binning)

start = time.monotonic()
if isinstance(camera, SyntheticCamera):
    with nest.NeuromorphicDriversFeeder(stream, camera):
        nest.Simulate(simulation_time)
else:
    with camera, nest.NeuromorphicDriversFeeder(stream, camera):
        nest.Simulate(simulation_time)
wall_time = time.monotonic() - start

status = stream.get()
print(f"Simulated {simulation_time:.0f} ms in {wall_time:.2f} s wall-clock time.")
print(
    f"Camera events: {status['events_pushed']} pushed, {status['events_delivered']} delivered, "
    f"{status['events_late']} late. Neuron spikes: {recorder.n_events}."
)

###############################################################################
# Spike times per block column. With the synthetic camera, the bar shows up as a diagonal band.

events = recorder.events
column = (events["senders"] - neurons.tolist()[0]) % nx
fig, ax = plt.subplots()
ax.plot(events["times"], column, ".", markersize=2)
ax.set_xlabel("time (ms)")
ax.set_ylabel("block column")
ax.set_title("Spikes of the block neurons")
plt.show()
