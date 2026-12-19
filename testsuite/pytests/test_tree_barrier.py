# -*- coding: utf-8 -*-
#
# test_tree_barrier.py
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
Test that the spinning tree barrier of the update loop (kernel parameters tree_barrier, tree_barrier_fan_in and
single_cycle_barrier) gives exactly the same results as the OpenMP barriers.
"""

import nest
import numpy as np
import pytest

pytestmark = pytest.mark.skipif_missing_threads


def build_and_run(tree, threads, fan_in=8, single=False, groups=1):
    nest.ResetKernel()
    nest.local_num_threads = threads
    nest.rng_seed = 321
    nest.tree_barrier = tree
    nest.tree_barrier_fan_in = fan_in
    nest.single_cycle_barrier = single
    nest.collocation_groups = groups

    n_ex, n_in = 80, 20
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
    nest.Connect(
        neurons[n_ex:],
        neurons,
        {"rule": "fixed_indegree", "indegree": 10},
        {"weight": -80.0, "delay": nest.random.uniform(0.5, 3.0)},
    )
    nest.Connect(neurons, rec)
    nest.Simulate(100.0)
    nest.Simulate(100.0)
    ev = rec.events
    return ev["senders"], ev["times"], neurons.V_m


@pytest.mark.parametrize("threads, fan_in", [(1, 8), (2, 2), (2, 16), (3, 2), (5, 4), (8, 8), (9, 3), (16, 4)])
def test_identical_results(threads, fan_in):
    ref = build_and_run(False, threads)
    tree = build_and_run(True, threads, fan_in)
    assert len(ref[0]) > 100
    for a, b in zip(ref, tree):
        assert np.array_equal(a, b)


# One barrier per cycle, with the collocation of the groups and the master section as steps of the barrier.
@pytest.mark.parametrize(
    "threads, fan_in, groups", [(1, 8, 1), (2, 2, 2), (3, 2, 2), (4, 8, 1), (5, 2, 3), (8, 2, 4), (9, 3, 2), (16, 4, 4)]
)
def test_single_barrier_identical_results(threads, fan_in, groups):
    ref = build_and_run(False, threads, groups=groups)
    single = build_and_run(True, threads, fan_in, single=True, groups=groups)
    assert len(ref[0]) > 100
    for a, b in zip(ref, single):
        assert np.array_equal(a, b)


def test_parameters():
    nest.ResetKernel()
    assert nest.tree_barrier is False
    assert nest.tree_barrier_fan_in == 8
    assert nest.single_cycle_barrier is False
    with pytest.raises(nest.NESTErrors.BadProperty):
        nest.tree_barrier_fan_in = 1


# Switching tree_barrier on between two Simulate calls, without ResetKernel,
# must give the same results as using the OpenMP barriers throughout.
def test_switching_between_simulations():
    def run(switch):
        nest.ResetKernel()
        nest.local_num_threads = 4
        nest.rng_seed = 321
        nest.tree_barrier = False
        neurons = nest.Create("iaf_psc_exp", 100, params={"I_e": 300.0})
        neurons.V_m = nest.random.uniform(-70.0, -55.0)
        noise = nest.Create("poisson_generator", params={"rate": 8000.0})
        rec = nest.Create("spike_recorder")
        nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
        nest.Connect(neurons, neurons, {"rule": "fixed_indegree", "indegree": 20}, {"weight": 20.0, "delay": 1.0})
        nest.Connect(neurons, rec)
        nest.Simulate(100.0)
        if switch:
            nest.tree_barrier = True
        nest.Simulate(100.0)
        return rec.events["senders"], rec.events["times"]

    ref = run(False)
    switched = run(True)
    assert len(ref[0]) > 100
    assert np.array_equal(ref[0], switched[0]) and np.array_equal(ref[1], switched[1])


def order_probe(threads, probe_threads, tree=False, fan_in=8, single=False, groups=1):
    """
    Return the synaptic current of a target that receives weights 1, 1 and 1e16 in the same time step.

    Parrot neurons on the threads ``probe_threads`` send the three weights. All spikes that reach a neuron in the
    same step are added into one slot of its input buffer, in the order in which they are delivered. A double cannot
    resolve a difference of 1 at 1e16: if the two weights of 1 are added first, the slot holds 1e16 + 2; if 1e16 comes
    first, each 1 is lost to rounding and the slot holds 1e16.
    """
    nest.ResetKernel()
    nest.local_num_threads = threads
    nest.tree_barrier = tree
    nest.tree_barrier_fan_in = fan_in
    nest.single_cycle_barrier = single
    nest.collocation_groups = groups

    pool = nest.Create("parrot_neuron", 2 * threads)
    parrots = [next(p for p in pool if p.vp == t) for t in probe_threads]
    target = nest.Create("iaf_psc_exp", params={"V_th": 1e30, "tau_syn_ex": 1e6})
    trigger = nest.Create("spike_generator", params={"spike_times": [10.0]})
    mm = nest.Create("multimeter", params={"record_from": ["I_syn_ex"], "interval": nest.resolution})
    for parrot, weight in zip(parrots, (1.0, 1.0, 1e16)):
        nest.Connect(trigger, parrot, syn_spec={"delay": 0.1})
        nest.Connect(parrot, target, syn_spec={"weight": weight, "delay": 1.0})
    nest.Connect(mm, target)
    nest.Simulate(15.0)
    # in the step of arrival the current equals the sum in the slot; afterwards it decays
    return mm.events["I_syn_ex"].max()


# groups of threads: [ ceil( g * threads / groups ), ceil( ( g + 1 ) * threads / groups ) )
@pytest.mark.parametrize(
    "threads, fan_in, groups, probe_threads",
    [
        (8, 2, 1, (0, 1, 2)),  # one group: the master thread collocates in its step
        (8, 2, 2, (0, 1, 2)),  # all three in group 0: order of the threads within a group
        (8, 2, 2, (1, 2, 5)),  # weights 1 in group 0, 1e16 in group 1: order of the groups
        (7, 3, 3, (0, 3, 5)),  # one weight in each of three groups
    ],
)
def test_single_barrier_order_of_additions(threads, fan_in, groups, probe_threads):
    """
    With one barrier the last thread of each group collocates the group. The spikes must still reach a target in the
    order of the OpenMP barriers: groups in increasing order, and within a group the threads in increasing order. An
    equivalence test of a random network rarely detects a change of this order; this probe does. It fails if the
    threads of a group or the groups are visited in reverse.
    """
    assert order_probe(threads, probe_threads, groups=groups) == 1e16 + 2
    assert order_probe(threads, probe_threads, True, fan_in, single=True, groups=groups) == 1e16 + 2


@pytest.mark.parametrize("single", [False, True])
def test_order_of_additions_two_bitmap_words(single):
    """
    A group of 65 threads needs two words of the occupancy bitmap. The weight 1e16 comes from thread 64, the first
    thread of the second word; the probe fails if the marked threads are not visited in increasing order.
    """
    assert order_probe(130, (0, 1, 64), groups=2) == 1e16 + 2
    assert order_probe(130, (0, 1, 64), True, 8, single=single, groups=2) == 1e16 + 2
