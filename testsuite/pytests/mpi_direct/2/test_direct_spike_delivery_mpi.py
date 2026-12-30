# -*- coding: utf-8 -*-
#
# test_direct_spike_delivery_mpi.py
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
Direct spike delivery with two MPI processes.

Each process compares the spikes and membrane potentials of its own neurons between the kernel parameter
``direct_spike_delivery`` off and on. With two processes, part of the spikes reach a thread from the other
process; the direct call path must give the same results for them.
"""

import numpy as np
import pytest


def build_and_run(direct):
    import nest

    nest.ResetKernel()
    nest.total_num_virtual_procs = 4
    nest.rng_seed = 123
    nest.direct_spike_delivery = direct

    n_ex, n_in = 80, 20
    neurons = nest.Create("iaf_psc_exp", n_ex + n_in, params={"I_e": 300.0})
    neurons.V_m = nest.random.uniform(-70.0, -55.0)
    noise = nest.Create("poisson_generator", params={"rate": 8000.0})
    rec = nest.Create("spike_recorder")
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": 0.1})

    nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
    syn = {"synapse_model": "static_synapse_hpc", "delay": nest.random.uniform(0.5, 3.0)}
    nest.Connect(
        neurons[:n_ex],
        neurons,
        {"rule": "fixed_indegree", "indegree": 20},
        dict(syn, weight=nest.random.normal(20.0, 4.0)),
    )
    nest.Connect(neurons[n_ex:], neurons, {"rule": "fixed_indegree", "indegree": 10}, dict(syn, weight=-80.0))
    nest.Connect(neurons, rec)
    nest.Connect(mm, neurons[:10])
    nest.Simulate(200.0)

    ev = rec.get("events")
    vm = mm.get("events")
    order = np.lexsort((ev["senders"], ev["times"]))
    vm_order = np.lexsort((vm["senders"], vm["times"]))
    return ev["senders"][order], ev["times"][order], vm["V_m"][vm_order]


@pytest.mark.skipif_missing_threads
def test_direct_spike_delivery_mpi():
    ref = build_and_run(False)
    assert len(ref[0]) > 0, "the neurons of each process must spike"
    out = build_and_run(True)
    for x, y in zip(ref, out):
        np.testing.assert_array_equal(x, y)
