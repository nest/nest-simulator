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
buffer was already at its minimum size, so that the log (and the time taken by ``GetKernelStatus()``) grew without
bound.
"""

import nest
import pytest


@pytest.fixture(autouse=True)
def reset():
    nest.ResetKernel()


def test_resize_log_entries_only_for_size_changes():
    """A burst of spikes grows the buffer and subsequent silence shrinks it once; no further entries afterwards."""

    n_senders = 50
    generators = nest.Create("spike_generator", n_senders, params={"spike_times": [10.0]})
    parrots = nest.Create("parrot_neuron", n_senders)
    target = nest.Create("iaf_psc_alpha")
    nest.Connect(generators, parrots, "one_to_one")
    nest.Connect(parrots, target)

    nest.Simulate(100.0)

    log = nest.GetKernelStatus("spike_buffer_resize_log")
    n_entries = len(log["times"])
    assert n_entries >= 2  # at least one grow and one shrink
    assert max(log["new_buffer_size"]) > 2  # buffer was grown to accommodate the burst
    assert log["new_buffer_size"][-1] == 2  # and shrunk back to its minimum size afterwards
    assert all(
        new_size != old_size for old_size, new_size in zip(log["new_buffer_size"][:-1], log["new_buffer_size"][1:])
    )

    # continued silence must not add any further entries
    nest.Simulate(100.0)

    assert len(nest.GetKernelStatus("spike_buffer_resize_log")["times"]) == n_entries


def test_no_resize_log_entries_without_spikes():
    """Without any spikes, the buffer stays at its minimum size and nothing should be logged."""

    neurons = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(neurons[0], neurons[1])

    for n_sim in range(1, 3001):
        nest.Simulate(10.0)
        if n_sim % 1000 == 0:
            log_len = len(nest.GetKernelStatus("spike_buffer_resize_log")["times"])
            assert log_len == 0
