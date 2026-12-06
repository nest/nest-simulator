# -*- coding: utf-8 -*-
#
# test_event_stream.py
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
Tests of the ``event_stream`` stimulation backend and the ``event_stream_injector`` model.

No camera or camera SDK needed: events are pushed from Python, and a mock device stands in for
neuromorphic-drivers.
"""

import os
import threading
import time
from types import SimpleNamespace

import nest
import numpy as np
import numpy.testing as nptest
import pytest

WIDTH, HEIGHT = 4, 3
EVENT_DTYPE = [("t", "<u8"), ("x", "<u2"), ("y", "<u2"), ("on", "?")]


def thread_counts(*counts):
    """Parametrize values; more than one thread needs NEST built with OpenMP."""
    return [n if n == 1 else pytest.param(n, marks=pytest.mark.skipif_missing_threads) for n in counts]


def build(threads=1, precise=False, with_off=True, **stream_params):
    """Create ON/OFF pixel populations recorded by one spike recorder, and a stream feeding them."""
    nest.ResetKernel()
    nest.set(resolution=0.1, local_num_threads=threads)
    on = nest.Create("event_stream_injector", WIDTH * HEIGHT, params={"precise_times": precise})
    off = nest.Create("event_stream_injector", WIDTH * HEIGHT, params={"precise_times": precise})
    sr = nest.Create("spike_recorder")
    nest.Connect(on + off, sr)
    params = {"origin": 0.0, "time_origin": 0}
    params.update(stream_params)
    stream = nest.EventStream(WIDTH, HEIGHT, on_nodes=on, off_nodes=off if with_off else None, **params)
    return on, off, sr, stream


def recorded(sr):
    events = sr.events
    order = np.lexsort((events["senders"], events["times"]))
    return events["senders"][order], events["times"][order]


@pytest.mark.parametrize("threads", thread_counts(1, 2, 4))
def test_pixels_map_to_nodes_in_row_major_order(threads):
    """Each event reaches the node of its pixel and polarity, independent of the number of threads."""
    on, off, sr, stream = build(threads)

    t = np.array([1000, 2000, 3000, 4000, 5500])  # us
    x = np.array([0, 3, 1, 2, 3])
    y = np.array([0, 0, 1, 2, 2])
    polarity = np.array([True, False, True, True, False])
    stream.push(t=t, x=x, y=y, on=polarity)
    nest.Simulate(10.0)

    pixel = y * WIDTH + x
    expected_senders = np.where(polarity, on.tolist()[0] + pixel, off.tolist()[0] + pixel)
    # on-grid: an event at time t is emitted at the end of the step that contains t
    expected_times = np.ceil(t / 100) * 0.1

    senders, times = recorded(sr)
    nptest.assert_array_equal(senders, expected_senders)
    nptest.assert_allclose(times, expected_times)
    assert stream.get("events_delivered") == len(t)
    assert sum(on.events_emitted) + sum(off.events_emitted) == len(t)


def test_precise_times():
    """With precise_times, spikes carry the exact event time."""
    on, off, sr, stream = build(precise=True)
    t = np.array([1234, 1250, 7777])
    stream.push(t=t, x=[0, 1, 2], y=[0, 0, 0], on=[True, True, True])
    nest.Simulate(10.0)

    nptest.assert_allclose(np.sort(sr.events["times"]), t / 1000.0)


def test_structured_array_and_missing_off_population():
    """Structured arrays from neuromorphic-drivers work; OFF events without OFF nodes are dropped."""
    on, _, sr, stream = build(with_off=False)
    events = np.array([(500, 1, 1, True), (600, 2, 1, False)], dtype=EVENT_DTYPE)
    stream.push(events)
    nest.Simulate(2.0)

    senders, _ = recorded(sr)
    nptest.assert_array_equal(senders, [on.tolist()[0] + 1 * WIDTH + 1])


def test_binning_maps_pixel_blocks_to_nodes():
    """With binning, each node gets the events of a pixel block, including partial blocks at the border."""
    nest.ResetKernel()
    on = nest.Create("event_stream_injector", 2 * 2)  # 4 x 3 pixels in 2 x 2 blocks -> 2 x 2 nodes
    sr = nest.Create("spike_recorder")
    nest.Connect(on, sr)
    nest.EventStream(WIDTH, HEIGHT, on_nodes=on, binning=2, origin=0.0, time_origin=0).push(
        t=[1000, 2000, 3000, 4000], x=[0, 3, 1, 2], y=[0, 2, 1, 0], on=[True, True, True, True]
    )
    nest.Simulate(5.0)

    first = on.tolist()[0]
    nptest.assert_array_equal(recorded(sr)[0], [first, first + 3, first, first + 1])


def test_unordered_pushes():
    """Events need not be pushed in time order."""
    on, off, sr, stream = build()
    t = np.array([4000, 1000, 3000, 2000])
    stream.push(t=t[:2], x=[0, 1], y=[0, 0], on=[True, True])
    stream.push(t=t[2:], x=[2, 3], y=[0, 0], on=[True, True])
    nest.Simulate(5.0)

    senders, times = recorded(sr)
    nptest.assert_allclose(times, [1.0, 2.0, 3.0, 4.0])
    nptest.assert_array_equal(senders - on.tolist()[0], [1, 3, 2, 0])


def test_time_origin_defaults_to_first_event():
    """Without time_origin, the first pushed event falls on the stream's origin."""
    on, off, sr, stream = build(time_origin=-1, origin=2.0)
    stream.push(t=[1_000_000, 1_003_000], x=[0, 0], y=[0, 0], on=[True, True])
    nest.Simulate(10.0)

    _, times = recorded(sr)
    # an event exactly at the origin is emitted in the first step
    nptest.assert_allclose(times, [2.1, 5.0])
    assert stream.get("time_origin") == 1_000_000
    assert stream.get("events_late") == 0


def test_events_continue_across_runs():
    """Events pushed between runs are delivered in later runs; events in the past count as late."""
    on, off, sr, stream = build()
    stream.push(t=[1000], x=[0], y=[0], on=[True])
    nest.Simulate(5.0)

    stream.push(t=[3000, 8000], x=[1, 1], y=[0, 0], on=[True, True])  # 3 ms is already simulated
    nest.Simulate(5.0)

    _, times = recorded(sr)
    nptest.assert_allclose(times, [1.0, 8.0])
    assert stream.get("events_late") == 1
    assert stream.get("events_delivered") == 2


def test_prepare_run_cleanup():
    on, off, sr, stream = build()
    stream.push(t=[500, 1500, 2500], x=[0, 1, 2], y=[0, 0, 0], on=[True, True, True])
    with nest.RunManager():
        for _ in range(3):
            nest.Run(1.0)
    assert sr.n_events == 3


@pytest.mark.parametrize("threads", thread_counts(1, 2))
def test_live_stream_waits_for_producer(threads):
    """A live stream holds the simulation back until the producer's clock has passed each step."""
    on, off, sr, stream = build(threads)
    stream.set(live=True)
    n_packets, packet_duration_s = 20, 0.01  # 20 packets of 1 ms camera time, 10 ms apart in wall-clock time

    def producer():
        for i in range(n_packets):
            time.sleep(packet_duration_s)
            # one ON event per packet, plus the camera clock at the end of the packet
            stream.push(t=[i * 1000 + 500], x=[i % WIDTH], y=[0], on=[True], clock=(i + 1) * 1000)
        stream.close()

    thread = threading.Thread(target=producer)
    start = time.monotonic()
    thread.start()
    nest.Simulate(25.0)  # longer than the camera data: the stream is closed after 20 ms
    elapsed = time.monotonic() - start
    thread.join()

    assert sr.n_events == n_packets
    assert stream.get("events_late") == 0
    # The simulation cannot finish before the producer has delivered its data.
    assert elapsed >= 0.8 * n_packets * packet_duration_s


def test_live_stream_without_producer_times_out():
    on, off, sr, stream = build(timeout=0.3)
    stream.set(live=True)
    with pytest.raises(nest.NESTError, match="received no camera data"):
        nest.Simulate(1.0)


def test_rejects_nodes_that_cannot_receive_events():
    nest.ResetKernel()
    neurons = nest.Create("iaf_psc_alpha", WIDTH * HEIGHT)
    nest.EventStream(WIDTH, HEIGHT, on_nodes=neurons)
    with pytest.raises(nest.NESTError, match="event_stream_injector"):
        nest.Simulate(1.0)


def test_rejects_wrong_population_size():
    nest.ResetKernel()
    on = nest.Create("event_stream_injector", WIDTH * HEIGHT - 1)
    with pytest.raises(nest.NESTError, match="must contain"):
        nest.EventStream(WIDTH, HEIGHT, on_nodes=on)


def test_rejects_events_outside_sensor():
    on, off, sr, stream = build()
    with pytest.raises(nest.NESTError, match="outside"):
        stream.push(t=[0], x=[WIDTH], y=[0], on=[True])


@pytest.mark.parametrize(
    "field, values, match",
    [
        ("t", [-1], "t must lie in"),
        ("t", [1.5], "whole numbers"),
        ("x", [-1], "x must lie in"),
        ("y", [70000], "y must lie in"),
    ],
)
def test_rejects_values_the_cast_would_change(field, values, match):
    on, off, sr, stream = build()
    events = {"t": [1000], "x": [0], "y": [0], "on": [True]}
    events[field] = values
    with pytest.raises(ValueError, match=match):
        stream.push(**events)
    assert stream.get("events_pushed") == 0


def test_rejects_negative_clock():
    on, off, sr, stream = build()
    with pytest.raises(ValueError, match="clock"):
        stream.push(clock=-5)


def test_other_threads_may_only_use_event_streams_while_simulating():
    """With a stream, Simulate releases the GIL; other NEST calls from other threads raise."""
    on, off, sr, stream = build()
    stream.set(live=True)
    errors = []

    def producer():
        time.sleep(0.2)  # the simulation is now waiting for this producer
        try:
            nest.GetKernelStatus("biological_time")
        except RuntimeError as error:
            errors.append(error)
        stream.push(clock=5000)
        stream.close()

    thread = threading.Thread(target=producer)
    thread.start()
    nest.Simulate(5.0)
    thread.join()

    assert len(errors) == 1 and "only EventStream methods" in str(errors[0])
    assert nest.biological_time == 5.0


def test_push_after_close_is_counted_as_dropped():
    on, off, sr, stream = build()
    stream.close()
    stream.push(t=[1000], x=[0], y=[0], on=[True])
    assert stream.get("events_dropped") == 1
    assert stream.get("events_pushed") == 0


def test_full_queue_without_consumer_raises():
    on, off, sr, stream = build(max_queue_size=2, timeout=0.2)
    stream.push(t=[1000, 2000], x=[0, 1], y=[0, 0], on=[True, True])
    with pytest.raises(nest.NESTError, match="stayed full"):
        stream.push(t=[3000], x=[2], y=[0], on=[True])


def test_full_queue_holds_producer_back():
    """A producer far ahead of the simulation waits for queue space instead of growing the queue."""
    on, off, sr, stream = build(max_queue_size=12)
    stream.set(live=True)
    n_packets, per_packet = 20, 5  # 1 ms packets; one time slice needs at most two of them queued
    rng = np.random.default_rng(3)
    largest_queue = []

    def producer():
        for i in range(n_packets):
            t = np.sort(rng.integers(i * 1000, (i + 1) * 1000, per_packet))
            x, y = rng.integers(0, WIDTH, per_packet), rng.integers(0, HEIGHT, per_packet)
            stream.push(t=t, x=x, y=y, on=np.ones(per_packet, dtype=bool), clock=(i + 1) * 1000)
            largest_queue.append(stream.get("n_events"))
        stream.close()

    thread = threading.Thread(target=producer)
    thread.start()
    nest.Simulate(25.0)
    thread.join()

    assert sr.n_events == n_packets * per_packet
    assert stream.get("events_late") == 0
    assert max(largest_queue) < 12 + per_packet


class MockNeuromorphicDriversDevice:
    """Iterates like a neuromorphic-drivers device: (status, packet) pairs, in real time."""

    def __init__(self, n_packets, events_per_packet, packet_us=1000):
        self.n_packets = n_packets
        self.events_per_packet = events_per_packet
        self.packet_us = packet_us
        self.n_events = 0

    def __iter__(self):
        rng = np.random.default_rng(1234)
        for i in range(self.n_packets):
            time.sleep(self.packet_us * 1e-6)
            events = np.zeros(self.events_per_packet, dtype=EVENT_DTYPE)
            events["t"] = np.sort(rng.integers(i * self.packet_us, (i + 1) * self.packet_us, self.events_per_packet))
            events["x"] = rng.integers(0, WIDTH, self.events_per_packet)
            events["y"] = rng.integers(0, HEIGHT, self.events_per_packet)
            events["on"] = rng.integers(0, 2, self.events_per_packet).astype(bool)
            self.n_events += len(events)
            status = SimpleNamespace(ring=SimpleNamespace(current_t=(i + 1) * self.packet_us))
            yield status, SimpleNamespace(polarity_events=events)
            # a packet without events: only the clock advances
            yield SimpleNamespace(ring=SimpleNamespace(current_t=(i + 1) * self.packet_us)), SimpleNamespace(
                polarity_events=None
            )


@pytest.mark.parametrize("threads", thread_counts(1, 2))
def test_neuromorphic_drivers_feeder(threads):
    """The feeder streams a (mock) neuromorphic-drivers device into the simulation while it runs."""
    on, off, sr, stream = build(threads)
    device = MockNeuromorphicDriversDevice(n_packets=30, events_per_packet=50)

    with nest.NeuromorphicDriversFeeder(stream, device):
        nest.Simulate(40.0)  # 30 ms of device data, then the feeder closes the stream

    assert device.n_events == 30 * 50
    assert stream.get("events_late") == 0
    assert sr.n_events == device.n_events


@pytest.mark.skipif(not nest.build_info.get("have_openeb", False), reason="NEST built without OpenEB")
@pytest.mark.skipif("NEST_EVENT_STREAM_TEST_RECORDING" not in os.environ, reason="no OpenEB recording given")
@pytest.mark.skipif_missing_threads
def test_openeb_recording():
    """Replay a RAW/HDF5 recording through OpenEB.

    Set NEST_EVENT_STREAM_TEST_RECORDING to the recording and NEST_EVENT_STREAM_TEST_RESOLUTION to its
    sensor size (default 640x480).
    """
    path = os.environ["NEST_EVENT_STREAM_TEST_RECORDING"]
    width, height = (int(v) for v in os.environ.get("NEST_EVENT_STREAM_TEST_RESOLUTION", "640x480").split("x"))

    nest.ResetKernel()
    nest.local_num_threads = 2
    on = nest.Create("event_stream_injector", width * height)
    off = nest.Create("event_stream_injector", width * height)
    sr = nest.Create("spike_recorder")
    nest.Connect(on + off, sr)
    stream = nest.EventStream(width, height, on_nodes=on, off_nodes=off, source="openeb", file_path=path)
    nest.Simulate(50.0)

    assert sr.n_events > 0
    assert stream.get("events_late") == 0
    assert stream.get("events_delivered") == sr.n_events
