# -*- coding: utf-8 -*-
#
# test_spike_buffer_resize_log.py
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
Test that the spike buffer resize log only contains entries for actual changes of the buffer size.

Previously, an entry was added in every spike-exchange round in which few or no spikes were sent, even though the
buffer was already at its minimum size, so that the log (and the time taken by ``GetKernelStatus()``) grew without bound.
"""

import time

import nest
import pytest


@pytest.fixture(autouse=True)
def reset():
    nest.ResetKernel()


def get_resize_log():
    return nest.GetKernelStatus("spike_buffer_resize_log")


def test_no_resize_log_entries_without_spikes():
    """Without any spikes, the buffer stays at its minimum size and nothing should be logged."""

    neurons = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(neurons[0], neurons[1])

    nest.Simulate(100.0)

    assert len(get_resize_log()["times"]) == 0


def test_resize_log_entries_only_for_size_changes():
    """A burst of spikes grows the buffer and subsequent silence shrinks it once; no further entries afterwards."""

    n_senders = 50
    generators = nest.Create("spike_generator", n_senders, params={"spike_times": [10.0]})
    parrots = nest.Create("parrot_neuron", n_senders)
    target = nest.Create("iaf_psc_alpha")
    nest.Connect(generators, parrots, "one_to_one")
    nest.Connect(parrots, target)

    nest.Simulate(100.0)

    log = get_resize_log()
    n_entries = len(log["times"])
    assert n_entries >= 2  # at least one grow and one shrink
    assert max(log["new_buffer_size"]) > 2  # buffer was grown to accommodate the burst
    assert log["new_buffer_size"][-1] == 2  # and shrunk back to its minimum size afterwards
    assert all(
        new_size != old_size for old_size, new_size in zip(log["new_buffer_size"][:-1], log["new_buffer_size"][1:])
    )

    # continued silence must not add any further entries
    nest.Simulate(100.0)

    assert len(get_resize_log()["times"]) == n_entries


def time_synapse_collection_get(conns, n_calls=100, n_repeats=5):
    """Return the time for a single ``SynapseCollection.get()`` call in ms, taking the best of ``n_repeats`` runs."""

    best = float("inf")
    for _ in range(n_repeats):
        t0 = time.perf_counter()
        for _ in range(n_calls):
            conns.get("weight")
        best = min(best, (time.perf_counter() - t0) / n_calls * 1000)

    return best


def test_synapse_collection_get_does_not_slow_down():
    """
    Calling ``Simulate()`` many times must not slow down ``SynapseCollection.get()``.

    ``SynapseCollection.get()`` calls ``GetKernelStatus()``, which converts the whole resize log. Before the fix, the
    log gained one entry per min-delay interval, so that after 1000 calls to ``Simulate(10.)`` (10000 entries) the
    call was about ten times slower than at the start, and kept getting slower.
    """

    neurons = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(neurons[0], neurons[1])
    conns = nest.GetConnections()

    nest.Simulate(10.0)
    t_initial = time_synapse_collection_get(conns)

    for n_sim in range(1, 3001):
        nest.Simulate(10.0)
        if n_sim % 1000 == 0:
            log_len = len(get_resize_log()["times"])
            t = time_synapse_collection_get(conns)
            print(
                f"after {n_sim:4d} Simulate() calls: resize log entries = {log_len:6d}, "
                f"SynapseCollection.get(): {t:.2f} ms (initially {t_initial:.2f} ms)"
            )

            assert log_len == 0
            assert t < 3 * t_initial
