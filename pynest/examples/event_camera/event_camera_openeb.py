# -*- coding: utf-8 -*-
#
# event_camera_openeb.py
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
Event-camera input through OpenEB
---------------------------------

This example feeds a Prophesee camera or recording into NEST through
`OpenEB <https://github.com/prophesee-ai/openeb>`_, the open-source part of the Metavision SDK. NEST reads
the camera itself on OpenEB's threads, so no Python code runs during the simulation. To push events
from Python instead, see :doc:`event_camera_push`.

NEST must be built with ``-Dwith-openeb=ON`` (plus ``-DMetavisionSDK_ROOT=<OpenEB install>`` for a
non-system install). HDF5 recordings also need ``HDF5_PLUGIN_PATH=<OpenEB install>/lib/hdf5/plugin``.

Usage: ``python event_camera_openeb.py [recording.raw|recording.hdf5] [width height]``. Without a
recording, the first connected camera is used.

"""

import sys

import nest

if not nest.build_info["have_openeb"]:
    sys.exit("This example needs NEST built with -Dwith-openeb=ON.")

file_path = sys.argv[1] if len(sys.argv) > 1 else None
width, height = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (1280, 720)

nest.verbosity = nest.VerbosityLevel.WARNING
nest.ResetKernel()
nest.local_num_threads = 4

###############################################################################
# One ``event_stream_injector`` per pixel and polarity, all recorded by one spike recorder.

on_pixels = nest.Create("event_stream_injector", width * height)
off_pixels = nest.Create("event_stream_injector", width * height)
recorder = nest.Create("spike_recorder", params={"record_to": "memory"})
nest.Connect(on_pixels + off_pixels, recorder)

###############################################################################
# Reading starts with the simulation. Recordings are read as fast as the simulation consumes them;
# cameras stream in real time and the simulation waits for them.

stream_params = {"source": "openeb", "on_nodes": on_pixels, "off_nodes": off_pixels}
if file_path:
    stream_params["file_path"] = file_path
stream = nest.EventStream(width, height, **stream_params)

nest.Simulate(1000.0)

status = stream.get()
print(
    f"Events delivered: {status['events_delivered']}, late: {status['events_late']}, "
    f"spikes recorded: {recorder.n_events}"
)
