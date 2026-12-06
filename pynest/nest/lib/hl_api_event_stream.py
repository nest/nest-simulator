# -*- coding: utf-8 -*-
#
# hl_api_event_stream.py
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
Event streams: feed event-camera input into a running simulation
"""

import threading

import numpy

from .. import nestkernel_api as nestkernel

__all__ = [
    "EventStream",
    "NeuromorphicDriversFeeder",
]


class EventStream:
    """Polarity events from an event camera, fed into ``event_stream_injector`` nodes.

    Pixel ``(x, y)`` (origin top left) drives element ``y * width + x`` of ``on_nodes`` for ON events and
    of ``off_nodes`` for OFF events. Camera time ``t`` (us) maps to simulation time
    ``origin + (t - time_origin) / 1000`` ms.

    Events can be pushed from any thread, also while the simulation runs: while event streams exist,
    ``nest.Simulate`` and ``nest.Run`` release the GIL. Until they return, other threads may only call
    ``EventStream`` methods; any other NEST call raises a ``RuntimeError``.

    A live stream (``stream.set(live=True)``, set by the feeders) makes the simulation wait before each
    step until the camera clock has passed the end of that step. Otherwise it delivers what has been
    pushed and never waits.

    Parameters
    ----------
    width, height : int
        Sensor size. For ``source="openeb"`` they default to the camera's.
    on_nodes : NodeCollection
        ``event_stream_injector`` nodes for ON events, one per pixel in row-major order.
    off_nodes : NodeCollection, optional
        Nodes for OFF events. Without them, OFF events are dropped.
    binning : int, optional
        Map ``binning x binning`` pixel blocks onto one node (default 1). The collections then hold
        ``ceil(width / binning) * ceil(height / binning)`` nodes. NEST updates every node in every time
        slice, so fewer nodes run faster.
    source : str
        ``"push"`` (default): events come from :meth:`push`. ``"openeb"``: NEST reads a camera
        (``serial_number`` or the first one found) or a RAW/HDF5 recording (``file_path``) through
        OpenEB. Needs NEST built with ``-Dwith-openeb``.
    origin : float, optional
        Simulation time (ms) of ``time_origin``. Default: the simulation time at creation.
    time_origin : int, optional
        Camera time (us) that maps to ``origin``. Default: the first event time or clock pushed.
    timeout : float
        Seconds a live stream may lag behind, or :meth:`push` may wait for queue space, before an error
        is raised (default 10).
    max_queue_size : int, optional
        Maximum number of queued events (default 10 million). At this size, OpenEB pauses reading and
        :meth:`push` waits for the simulation to consume events.
    clock_tolerance : int, optional
        How far (us) events may be out of order (default 1000). Without an explicit clock, the stream
        clock is the latest event time minus this value.

    Examples
    --------
    >>> on = nest.Create("event_stream_injector", 640 * 480)
    >>> stream = nest.EventStream(640, 480, on_nodes=on)
    >>> stream.push(t=[1000, 2500], x=[10, 11], y=[0, 0], on=[True, True])
    >>> nest.Simulate(10.0)
    """

    def __init__(
        self,
        width=None,
        height=None,
        on_nodes=None,
        off_nodes=None,
        source="push",
        *,
        binning=None,
        file_path=None,
        serial_number=None,
        origin=None,
        time_origin=None,
        timeout=None,
        max_queue_size=None,
        clock_tolerance=None,
    ):
        params = {"source": source}
        if width is not None:
            params["width"] = int(width)
        if height is not None:
            params["height"] = int(height)
        if on_nodes is not None:
            params["on_nodes"] = on_nodes
        if off_nodes is not None:
            params["off_nodes"] = off_nodes
        if binning is not None:
            params["binning"] = int(binning)
        if file_path is not None:
            params["file_path"] = str(file_path)
        if serial_number is not None:
            params["serial_number"] = str(serial_number)
        if origin is not None:
            params["origin"] = float(origin)
        if time_origin is not None:
            params["time_origin"] = int(time_origin)
        if timeout is not None:
            params["timeout"] = float(timeout)
        if max_queue_size is not None:
            params["max_queue_size"] = int(max_queue_size)
        if clock_tolerance is not None:
            params["clock_tolerance"] = int(clock_tolerance)
        self._id = nestkernel.llapi_create_event_stream(params)

    @property
    def id(self):
        """Id of the stream in the ``event_stream`` backend."""
        return self._id

    def push(self, events=None, *, t=None, x=None, y=None, on=None, clock=None):
        """Add events. Thread-safe, also while the simulation runs.

        Parameters
        ----------
        events : numpy structured array, optional
            Fields ``t``, ``x``, ``y`` and ``on`` (bool) or ``p`` (> 0 for ON), e.g.
            ``packet.polarity_events`` from neuromorphic-drivers. Alternative to ``t``, ``x``, ``y``, ``on``.
        t, x, y, on : array_like, optional
            Event times (us), pixel coordinates and polarities.
        clock : int, optional
            Camera clock (us): later pushes contain no events before it. Lets a live stream advance while
            the scene is static. Default: the latest event time minus ``clock_tolerance``.

        Events pushed after :meth:`close` are dropped and counted in the status entry ``events_dropped``.

        Raises
        ------
        ValueError
            If a time, coordinate or clock is negative, not a whole number or too large.
        NESTError
            If a pixel lies outside the sensor, or the queue stays full for ``timeout`` seconds.
        """
        if events is not None:
            names = events.dtype.names or ()
            t, x, y = events["t"], events["x"], events["y"]
            if "on" in names:
                on = events["on"]
            elif "p" in names:
                on = events["p"] > 0
            else:
                raise ValueError("events needs a field 'on' or 'p' with the polarity.")
        elif t is None:
            t = x = y = on = numpy.empty(0, dtype=numpy.uint64)
        if on is None or x is None or y is None:
            raise ValueError("push() needs t, x, y and on.")
        if clock is not None and clock < 0:
            raise ValueError("clock must be non-negative.")
        nestkernel.llapi_push_event_stream_events(self._id, t, x, y, on, -1 if clock is None else int(clock))

    def set(self, **params):
        """Set stream parameters, e.g., ``live``, ``closed``, ``origin``, ``time_origin``, ``timeout``."""
        nestkernel.llapi_set_event_stream_status(self._id, params)

    def get(self, key=None):
        """Return the stream status, or one entry of it."""
        status = nestkernel.llapi_get_event_stream_status(self._id)
        return status if key is None else status[key]

    def close(self):
        """No more events will come; the simulation stops waiting for them."""
        self.set(closed=True)

    def __repr__(self):
        return f"<EventStream {self._id}>"


class NeuromorphicDriversFeeder:
    """Read a `neuromorphic-drivers <https://github.com/neuromorphicsystems/neuromorphic-drivers>`_ device
    on a background thread and push its events into an :class:`EventStream` while the simulation runs.

    The feeder marks the stream as live, so the simulation waits for the camera before each step and
    never runs ahead of it. The device clock (``status.ring.current_t``) lets the simulation advance
    while the scene is static.

    Open the device with ``iterator_timeout`` so the feeder can stop when no data arrives. With MPI, run
    the feeder on one process only.

    Examples
    --------
    >>> import neuromorphic_drivers as nd
    >>> with nd.open(iterator_timeout=0.1) as device:
    ...     width, height = device.properties().width, device.properties().height
    ...     on = nest.Create("event_stream_injector", width * height)
    ...     stream = nest.EventStream(width, height, on_nodes=on)
    ...     with nest.NeuromorphicDriversFeeder(stream, device):
    ...         nest.Simulate(1000.0)
    """

    def __init__(self, stream, device):
        self.stream = stream
        self.device = device
        self.error = None
        self._stop = threading.Event()
        self._thread = None

    def start(self):
        """Mark the stream as live and start reading from the device."""
        if self._thread is not None:
            raise RuntimeError("The feeder has already been started.")
        self.stream.set(live=True)
        self._thread = threading.Thread(target=self._run, name="nest-event-stream-feeder", daemon=True)
        self._thread.start()
        return self

    def stop(self):
        """Stop reading and close the stream, so that the simulation no longer waits for it."""
        self._stop.set()
        if self._thread is not None:
            self._thread.join()
        self.stream.close()
        if self.error is not None:
            raise RuntimeError("Reading from the event camera failed.") from self.error

    def __enter__(self):
        return self.start()

    def __exit__(self, exc_type, exc_value, traceback):
        self._stop.set()
        if self._thread is not None:
            self._thread.join()
        self.stream.close()
        if exc_type is None and self.error is not None:
            raise RuntimeError("Reading from the event camera failed.") from self.error
        return False

    def _run(self):
        try:
            for status, packet in self.device:
                if self._stop.is_set():
                    break
                ring = getattr(status, "ring", None)
                clock = getattr(ring, "current_t", None) if ring is not None else None
                events = getattr(packet, "polarity_events", None) if packet is not None else None
                if events is not None and len(events) > 0:
                    self.stream.push(events, clock=clock)
                elif clock is not None:
                    self.stream.push(clock=clock)
        except Exception as error:  # noqa: BLE001 - re-raised in stop()
            self.error = error
        finally:
            # don't leave the simulation waiting for a dead camera
            self.stream.close()
