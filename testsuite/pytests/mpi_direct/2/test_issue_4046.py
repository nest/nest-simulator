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
Delay extrema after ``GetConnections()`` and a delay change on some MPI processes only (#4046).

``GetConnections()`` builds the connection infrastructure before the first simulation. A subsequent ``set()`` changes
the delay only on the process that holds the connection, so ``Prepare()`` must communicate the delay extrema.
"""

import nest


def test_delay_extrema_agree_after_set_on_some_ranks():
    """All processes agree on max_delay after a delay change on the process holding the only connection."""

    nest.ResetKernel()
    assert nest.num_processes == 2

    pre = nest.Create("parrot_neuron")
    post = nest.Create("iaf_psc_alpha")
    nest.Connect(pre, post, syn_spec={"synapse_model": "static_synapse", "delay": 1.0})

    conns = nest.GetConnections(pre, post)
    conns.set({"delay": 4.0})

    nest.Prepare()
    max_delay = nest.max_delay
    nest.Cleanup()

    assert max_delay == 4.0
