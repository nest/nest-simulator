# -*- coding: utf-8 -*-
#
# event_camera_push.py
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
Event-camera input pushed from Python
-------------------------------------

This example pushes camera events from Python into NEST with the ``event_stream`` stimulation backend.
Each 4 x 4 pixel block drives one ``event_stream_injector`` per polarity, and one integrate-and-fire
neuron per block integrates its ON events.

The events come from a synthetic camera that shows a vertical bar moving right: its leading edge
produces ON events, its trailing edge OFF events. Any NumPy source works the same way, e.g. a
recording read with a camera vendor's Python package. The simulation runs in chunks; before each
chunk, the events of that chunk are pushed.

See Also
~~~~~~~~

:doc:`event_camera_openeb`

"""

###############################################################################
# Import the required modules.

import matplotlib.pyplot as plt
import nest
import numpy as np

nest.verbosity = nest.VerbosityLevel.WARNING
nest.ResetKernel()
nest.local_num_threads = 2

width, height = 320, 240  # sensor size
simulation_time = 2000.0  # ms
chunk = 10.0  # ms simulated per nest.Run() call
binning = 4  # side length of the pixel blocks that drive one node

###############################################################################
# Events of the synthetic camera with times in ``(t0_us, t1_us]``. Times are in microseconds, like the
# timestamps of event cameras.

rng = np.random.default_rng(42)
bar_width, speed = 20, 0.4  # pixels, pixels per millisecond


def synthetic_events(t0_us, t1_us, packet_us=1000):
    t, x, y, on = [], [], [], []
    for t_us in range(t0_us, t1_us, packet_us):
        for edge, polarity in ((speed * t_us / 1000.0, True), (speed * t_us / 1000.0 - bar_width, False)):
            ys = np.flatnonzero(rng.random(height) < 0.3)  # not every pixel fires in every packet
            t.append(t_us + rng.integers(1, packet_us + 1, len(ys)))
            x.append(np.full(len(ys), int(edge) % width))
            y.append(ys)
            on.append(np.full(len(ys), polarity))
    return np.concatenate(t), np.concatenate(x), np.concatenate(y), np.concatenate(on)


###############################################################################
# One ``event_stream_injector`` per pixel block and polarity. Pixel ``(x, y)`` drives element
# ``(y // binning) * nx + x // binning``. NEST updates every node in every time slice, so binning keeps
# large sensors fast.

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
# Camera time 0 maps to simulation time 0. Before each chunk ``(start, start + chunk]``, push its events;
# ``clock`` tells the stream that no earlier events will follow. Like spikes, an event at time t belongs
# to the step that ends at t, so an event exactly at ``start`` belongs to the previous chunk.

stream = nest.EventStream(width, height, on_nodes=on_blocks, off_nodes=off_blocks, binning=binning, time_origin=0)

with nest.RunManager():
    for start in np.arange(0.0, simulation_time, chunk):
        t0_us, t1_us = int(start * 1000), int((start + chunk) * 1000)
        t, x, y, on = synthetic_events(t0_us, t1_us)
        stream.push(t=t, x=x, y=y, on=on, clock=t1_us)
        nest.Run(chunk)

status = stream.get()
print(
    f"Camera events: {status['events_pushed']} pushed, {status['events_delivered']} delivered, "
    f"{status['events_late']} late. Neuron spikes: {recorder.n_events}."
)

###############################################################################
# Spike times per block column. The bar shows up as a diagonal band.

events = recorder.events
column = (events["senders"] - neurons.tolist()[0]) % nx
fig, ax = plt.subplots()
ax.plot(events["times"], column, ".", markersize=2)
ax.set_xlabel("time (ms)")
ax.set_ylabel("block column")
ax.set_title("Spikes of the block neurons")
plt.show()
