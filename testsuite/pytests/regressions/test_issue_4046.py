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
Tests for SynapseCollection version-stamp invalidation (#4046).
"""

import nest
import pytest


@pytest.fixture(autouse=True)
def reset():
    nest.ResetKernel()


@pytest.mark.parametrize("from_connect", [False, True])
def test_synapse_collection_invalid_after_first_simulate(from_connect):
    """A SynapseCollection obtained before the first Simulate() raises after Simulate() reorders tables."""

    pre = nest.Create("iaf_psc_alpha", 2)
    post = nest.Create("iaf_psc_alpha", 2)
    conns = nest.Connect(pre, post, "all_to_all", return_synapsecollection=True)
    if not from_connect:
        conns = nest.GetConnections()

    conns.weight = 5.0
    assert conns.get("weight") == [5.0] * 4

    nest.Simulate(1.0)

    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.get("weight")
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.set({"weight": 2.0})
    with pytest.raises(nest.NESTError, match="no longer valid"):
        list(conns.sources())
    with pytest.raises(nest.NESTError, match="no longer valid"):
        list(conns.targets())
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.disconnect()
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns[0].get("weight")
    with pytest.raises(nest.NESTError, match="no longer valid"):
        next(iter(conns)).get("weight")


def test_synapse_collection_valid_across_simulate_without_conn_changes():
    """A SynapseCollection obtained after the first Simulate() stays valid when connectivity does not change."""

    pre = nest.Create("iaf_psc_alpha", 4)
    post = nest.Create("iaf_psc_alpha", 4)
    nest.Connect(pre, post, "all_to_all")

    nest.Simulate(1.0)
    conns = nest.GetConnections()
    expected = [10.0 * s + t for s, t in zip(conns.sources(), conns.targets())]
    conns.weight = expected

    nest.Create("iaf_psc_alpha", 2)
    nest.Simulate(1.0)

    assert [10.0 * s + t for s, t in zip(conns.sources(), conns.targets())] == expected
    assert conns.weight == expected


def test_synapse_collection_valid_across_run_after_prepare():
    """A SynapseCollection obtained after Prepare() stays valid across Run() calls without connectivity changes."""

    pre = nest.Create("iaf_psc_alpha", 3)
    post = nest.Create("iaf_psc_alpha", 3)
    nest.Connect(pre, post, "all_to_all")

    nest.Prepare()
    conns = nest.GetConnections()
    expected = [10.0 * s + t for s, t in zip(conns.sources(), conns.targets())]
    conns.weight = expected

    nest.Run(1.0)
    assert conns.weight == expected

    nest.Run(1.0)
    assert conns.weight == expected
    nest.Cleanup()


def test_synapse_collection_invalid_after_mid_simulation_connect():
    """A SynapseCollection obtained after Simulate() becomes invalid when a new Connect() takes effect."""

    pre = nest.Create("iaf_psc_alpha", 2)
    post = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(pre, post, "all_to_all")
    nest.Simulate(1.0)

    conns = nest.GetConnections()
    nest.Connect(pre, post, "one_to_one")

    # Still valid before the next Simulate() applies the new connections
    assert len(conns.get("weight")) == 4

    nest.Simulate(1.0)
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.get("weight")


def test_synapse_collection_invalid_after_reset_kernel():
    """A SynapseCollection obtained before ResetKernel() raises afterwards."""

    pre = nest.Create("iaf_psc_alpha", 2)
    post = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(pre, post, "all_to_all")
    nest.Simulate(1.0)

    conns = nest.GetConnections()
    nest.ResetKernel()

    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.get("weight")
    with pytest.raises(nest.NESTError, match="no longer valid"):
        conns.set({"weight": 1.0})
