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
Regression test for #4046.

A SynapseCollection obtained before the first ``Simulate()`` must remain valid after it, also when the connection
infrastructure sorts the connections by source.
"""

import nest
import pytest


@pytest.fixture(autouse=True)
def reset():
    nest.ResetKernel()


@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("from_connect", [False, True])
def test_synapse_collection_valid_after_first_simulate(num_threads, from_connect):
    """Weights set through a SynapseCollection before Simulate() are read back for the same connections."""

    nest.local_num_threads = num_threads
    pre = nest.Create("iaf_psc_alpha", 4)
    post = nest.Create("iaf_psc_alpha", 4)

    # all_to_all creates the connections target by target, so the sources of each target are not sorted
    conns = nest.Connect(pre, post, "all_to_all", return_synapsecollection=True)
    if not from_connect:
        conns = nest.GetConnections()

    expected = [10.0 * s + t for s, t in zip(conns.sources(), conns.targets())]
    conns.weight = expected

    nest.Simulate(1.0)

    assert [10.0 * s + t for s, t in zip(conns.sources(), conns.targets())] == expected
    assert conns.weight == expected


def test_get_connections_after_prepare_keeps_change_check():
    """GetConnections() after Prepare() leaves the check of the connection change to Run()."""

    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})
    neurons = nest.Create("iaf_psc_alpha", 2)

    nest.Prepare()
    nest.Connect(
        neurons[0], neurons[1], syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 1.0}
    )
    nest.GetConnections()

    with pytest.raises(nest.NESTError, match="Connections have changed during simulation"):
        nest.Run(1.0)
    nest.Cleanup()
