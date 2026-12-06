# -*- coding: utf-8 -*-
#
# test_event_stream_mpi.py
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
Event streams with MPI: events pushed on one process reach the pixel nodes on all processes.

Run with ``mpirun -np 2 pytest test_event_stream_mpi.py``.
"""

import threading
import time
import warnings

import nest
import numpy as np
import numpy.testing as nptest
import pytest

WIDTH, HEIGHT = 8, 4


def build(threads):
    nest.ResetKernel()
    nest.local_num_threads = threads
    on = nest.Create("event_stream_injector", WIDTH * HEIGHT)
    off = nest.Create("event_stream_injector", WIDTH * HEIGHT)
    sr = nest.Create("spike_recorder")
    nest.Connect(on + off, sr)
    stream = nest.EventStream(WIDTH, HEIGHT, on_nodes=on, off_nodes=off, origin=0.0, time_origin=0)
    return on, off, sr, stream


def events():
    rng = np.random.default_rng(7)
    n = 500
    t = np.sort(rng.integers(1, 20_000, n))
    return t, rng.integers(0, WIDTH, n), rng.integers(0, HEIGHT, n), rng.integers(0, 2, n).astype(bool)


def expected_local(on, off, t, x, y, polarity):
    """Senders and times of the events whose pixel node lives on this process."""
    pixel = y * WIDTH + x
    senders = np.where(polarity, on.tolist()[0] + pixel, off.tolist()[0] + pixel)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)  # only used to compute the expected results
        local = set(nest.GetLocalNodeCollection(on + off).tolist())
    mask = np.array([s in local for s in senders])
    times = np.ceil(t / 100) * 0.1
    order = np.lexsort((senders[mask], times[mask]))
    return senders[mask][order], times[mask][order]


def recorded(sr):
    ev = sr.events
    order = np.lexsort((ev["senders"], ev["times"]))
    return ev["senders"][order], ev["times"][order]


@pytest.mark.skipif_missing_mpi
@pytest.mark.parametrize("threads", [1, pytest.param(2, marks=pytest.mark.skipif_missing_threads)])
def test_events_pushed_on_one_process_reach_all(threads):
    assert nest.num_processes == 2
    on, off, sr, stream = build(threads)
    t, x, y, polarity = events()
    if nest.Rank() == 0:
        stream.push(t=t, x=x, y=y, on=polarity)
    nest.Simulate(25.0)

    senders, times = recorded(sr)
    exp_senders, exp_times = expected_local(on, off, t, x, y, polarity)
    nptest.assert_array_equal(senders, exp_senders)
    nptest.assert_allclose(times, exp_times)


@pytest.mark.skipif_missing_mpi
def test_live_producer_on_one_process():
    """Only rank 0 has a live producer; rank 1 follows through the collective exchange."""
    on, off, sr, stream = build(1)
    t, x, y, polarity = events()

    def producer():
        for start in range(0, 20_000, 1000):  # 20 packets of 1 ms camera time
            time.sleep(0.005)
            sel = (t >= start) & (t < start + 1000)
            stream.push(t=t[sel], x=x[sel], y=y[sel], on=polarity[sel], clock=start + 1000)
        stream.close()

    thread = None
    if nest.Rank() == 0:
        stream.set(live=True)
        thread = threading.Thread(target=producer)
        thread.start()
    nest.Simulate(25.0)
    if thread is not None:
        thread.join()

    senders, times = recorded(sr)
    exp_senders, exp_times = expected_local(on, off, t, x, y, polarity)
    nptest.assert_array_equal(senders, exp_senders)
    nptest.assert_allclose(times, exp_times)
    assert stream.get("events_late") == 0
