# -*- coding: utf-8 -*-
#
# test_issue_4039.py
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

import nest
import pytest


def _get_conns(tgt):
    """Return sorted list of connections to given targets."""

    c = nest.GetConnections(target=tgt)
    if len(c) > 1:
        return sorted(c.target)
    elif len(c) == 1:
        return [c.target]
    else:
        return []


@pytest.mark.parametrize("compressed", [False, True])
@pytest.mark.parametrize("disconnect_syncoll", [False, True])
@pytest.mark.parametrize("conn_after_disconn", [False, True])
def test_disconnect_first_connection_of_source_keeps_following_connections(
    compressed, disconnect_syncoll, conn_after_disconn
):
    """
    Confirm that disconnecting the first of consecutive connections of a source does not cut off the others.

    With one thread, the source table holds a -> t1 and a -> t2 next to each other, after b -> t3. After a -> t1 is
    disconnected and the connection infrastructure is updated again, t2 must still receive the spikes of a.
    """

    nest.ResetKernel()
    nest.use_compressed_spikes = compressed
    a, b = nest.Create("parrot_neuron", 2)
    t = nest.Create("parrot_neuron", 3)
    g = nest.Create("spike_generator", params={"spike_times": [1.0, 12.0]})
    sr = nest.Create("spike_recorder")
    nest.Connect(g, a + b)
    nest.Connect(b, t[2])
    nest.Connect(a, t[:2])
    nest.Connect(t, sr)

    nest.Simulate(10.0)

    # Each neuron in t with an incoming connection shall receive exactly one spike in the first phase
    # Collect after Simulate() to avoid interference of GetConnections() with connection infrastructure update.
    early_expected = _get_conns(t)

    if disconnect_syncoll:
        nest.GetConnections(source=a, target=t[0]).disconnect()
    else:
        nest.Disconnect(a, t[0])
    if conn_after_disconn:
        nest.Connect(b, t[0])  # changes the connections, so that the next Simulate() updates the infrastructure
    nest.Simulate(10.0)

    # Each neuron in t with an incoming connection shall receive exactly one spike in the second phase
    # Collect after Simulate() to avoid interference of GetConnections() with connection infrastructure update.
    late_expected = _get_conns(t)

    early_senders = sr.events["senders"][sr.events["times"] <= 10.0]
    late_senders = sr.events["senders"][sr.events["times"] > 10.0]
    assert sorted(early_senders) == early_expected  # consistency check
    assert sorted(late_senders) == late_expected  # actual test
