# -*- coding: utf-8 -*-
#
# test_single_cycle_barrier_mpi.py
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
Test that one barrier per cycle (kernel parameter ``single_cycle_barrier``) gives exactly the same results as the
OpenMP barriers and as two tree barriers, with several MPI processes. With MPI the master thread exchanges the spikes in
its step of the barrier, after all groups have collocated. The reference is the plain path: OpenMP barriers, and the
master thread collocates alone. A fault in the code that all barriers share, such as the concatenation of the group
buffers, then also shows. To be run with mpirun; each process compares the results of its own neurons.
"""

import nest
import numpy as np
import pytest


def build_and_run(threads, groups, tree, single):
    nest.ResetKernel()
    nest.local_num_threads = threads
    nest.rng_seed = 321
    nest.tree_barrier = tree
    nest.tree_barrier_fan_in = 2
    nest.single_cycle_barrier = single
    nest.collocation_groups = groups

    n_ex, n_in = 160, 40
    neurons = nest.Create("iaf_psc_exp", n_ex + n_in, params={"I_e": 300.0})
    neurons.V_m = nest.random.uniform(-70.0, -55.0)
    noise = nest.Create("poisson_generator", params={"rate": 8000.0})
    rec = nest.Create("spike_recorder")
    nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
    nest.Connect(
        neurons[:n_ex],
        neurons,
        {"rule": "fixed_indegree", "indegree": 20},
        {"weight": nest.random.normal(20.0, 4.0), "delay": nest.random.uniform(0.5, 3.0)},
    )
    nest.Connect(neurons[n_ex:], neurons, {"rule": "fixed_indegree", "indegree": 10}, {"weight": -80.0, "delay": 1.0})
    nest.Connect(neurons, rec)
    # spikes of the last cycle of the first call are delivered at the start of the second call
    nest.Simulate(100.0)
    nest.Simulate(100.0)
    ev = rec.events
    order = np.lexsort((ev["senders"], ev["times"]))
    # neurons.get() returns NaN for the neurons of other processes
    v_m = np.atleast_1d(np.asarray(neurons.get("V_m"), dtype=float))
    return ev["senders"][order], ev["times"][order], v_m, nest.local_spike_counter


@pytest.mark.parametrize(
    "threads, groups",
    [
        (1, 1),
        pytest.param(2, 1, marks=pytest.mark.skipif_missing_threads),
        pytest.param(2, 2, marks=pytest.mark.skipif_missing_threads),
        pytest.param(3, 2, marks=pytest.mark.skipif_missing_threads),
        pytest.param(4, 2, marks=pytest.mark.skipif_missing_threads),
        pytest.param(4, 3, marks=pytest.mark.skipif_missing_threads),
        pytest.param(4, 4, marks=pytest.mark.skipif_missing_threads),
    ],
)
def test_identical_results(threads, groups):
    ref = build_and_run(threads, 1, tree=False, single=False)
    assert nest.local_spike_counter > 0
    for tree, single in [(False, False), (True, False), (True, True)]:
        res = build_and_run(threads, groups, tree, single)
        for a, b in zip(ref, res):
            assert np.array_equal(a, b, equal_nan=True)
