# -*- coding: utf-8 -*-
#
# test_disconnect_after_create.py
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
Disconnecting a ``SynapseCollection`` after nodes have been created.

``GetConnections()`` answers for the current network, so connections obtained after a ``Create()`` can be
disconnected. Nodes created between ``GetConnections()`` and ``disconnect()`` make the collection outdated.
"""

import nest
import pytest


@pytest.fixture
def connected_pair():
    nest.ResetKernel()
    a, b = nest.Create("parrot_neuron", 2)
    nest.Connect(a, b)
    return a, b


def test_disconnect_after_connect(connected_pair):
    a, _ = connected_pair
    nest.GetConnections(source=a).disconnect()
    assert len(nest.GetConnections(source=a)) == 0


def test_disconnect_after_create(connected_pair):
    a, _ = connected_pair
    nest.Create("parrot_neuron")
    nest.GetConnections(source=a).disconnect()
    assert len(nest.GetConnections(source=a)) == 0


def test_disconnect_after_simulate_and_create(connected_pair):
    a, _ = connected_pair
    nest.Simulate(1.0)
    nest.Create("parrot_neuron")
    nest.GetConnections(source=a).disconnect()
    assert len(nest.GetConnections(source=a)) == 0


def test_disconnect_outdated_collection_raises(connected_pair):
    a, _ = connected_pair
    conns = nest.GetConnections(source=a)
    nest.Create("parrot_neuron")
    with pytest.raises(nest.NESTErrors.KernelException):
        conns.disconnect()
