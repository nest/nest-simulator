# -*- coding: utf-8 -*-
#
# test_issue_4046.py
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
MPI tests for SynapseCollection version-stamp invalidation (#4046).
"""

import nest
import pytest


def test_synapse_collection_invalidation_agrees_across_ranks():
    """All ranks invalidate pre-Simulate collections and keep post-Simulate ones when connectivity is unchanged."""

    nest.ResetKernel()
    assert nest.num_processes == 2

    pre = nest.Create("parrot_neuron")
    post = nest.Create("iaf_psc_alpha")
    nest.Connect(pre, post)

    conns_before = nest.GetConnections(pre, post)
    nest.Simulate(1.0)

    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns_before.get("weight")
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns_before.set({"weight": 2.0})

    conns_after = nest.GetConnections(pre, post)
    expected_weight = conns_after.get("weight")

    nest.Simulate(1.0)
    assert conns_after.get("weight") == expected_weight


def test_disconnect_on_some_ranks_and_invalidation():
    """GetConnections() after rank-local disconnect() does not deadlock, and Simulate() invalidates collections."""

    nest.ResetKernel()
    assert nest.num_processes == 2

    pre = nest.Create("parrot_neuron")
    post = nest.Create("iaf_psc_alpha")
    nest.Connect(pre, post)

    conns = nest.GetConnections(pre, post)
    if conns:
        conns.disconnect()

    conns_after = nest.GetConnections(pre, post)
    assert len(conns_after) == 0

    nest.Simulate(1.0)

    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.get("weight")
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns_after.get("weight")
