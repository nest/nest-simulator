# -*- coding: utf-8 -*-
#
# test_issue_2957.py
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
Regression test for #2957: iterating over an empty SynapseCollection must not raise.
"""

import nest
import pytest


@pytest.fixture(autouse=True)
def reset():
    nest.ResetKernel()


def test_iterate_empty_synapse_collection_from_none():
    """Iterating over ``SynapseCollection(None)`` yields nothing."""

    conns = nest.SynapseCollection(None)
    assert len(conns) == 0
    assert list(conns) == []


def test_iterate_empty_synapse_collection_from_get_connections():
    """Iterating over the result of ``GetConnections()`` on a network without connections yields nothing."""

    nest.Create("iaf_psc_alpha", 2)
    conns = nest.GetConnections()
    assert len(conns) == 0
    assert list(conns) == []


def test_iterate_nonempty_synapse_collection():
    """Iterating yields one single-connection SynapseCollection per connection, in order."""

    pre = nest.Create("iaf_psc_alpha", 2)
    post = nest.Create("iaf_psc_alpha", 3)
    nest.Connect(pre, post, "all_to_all")
    conns = nest.GetConnections()

    items = list(conns)
    assert len(items) == len(conns) == 6
    for i, conn in enumerate(items):
        assert isinstance(conn, nest.SynapseCollection)
        assert len(conn) == 1
        assert conn == conns[i]
