# -*- coding: utf-8 -*-
#
# test_collocation_groups.py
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
Test that the collocation of the spike registers by several threads (kernel parameter ``collocation_groups``) gives
exactly the same results as the collocation by the master thread alone, for a single MPI process (no MPI buffers are
used then) and for several MPI processes.
"""

import nest
import numpy as np
import pytest

pytestmark = pytest.mark.skipif_missing_threads


def build_and_run(
    groups, threads=4, two_simulations=True, synapse_model="static_synapse", connect_between=False, chunk=None
):
    nest.ResetKernel()
    nest.local_num_threads = threads
    nest.rng_seed = 321
    nest.collocation_groups = groups

    n_ex, n_in = 80, 20
    neurons = nest.Create("iaf_psc_exp", n_ex + n_in, params={"I_e": 300.0})
    neurons.V_m = nest.random.uniform(-70.0, -55.0)
    noise = nest.Create("poisson_generator", params={"rate": 8000.0})
    rec = nest.Create("spike_recorder")
    syn = {"synapse_model": synapse_model}
    nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
    nest.Connect(
        neurons[:n_ex],
        neurons,
        {"rule": "fixed_indegree", "indegree": 20},
        dict(syn, weight=nest.random.normal(20.0, 4.0), delay=nest.random.uniform(0.5, 3.0)),
    )
    nest.Connect(
        neurons[n_ex:],
        neurons,
        {"rule": "fixed_indegree", "indegree": 10},
        dict(syn, weight=-80.0, delay=nest.random.uniform(0.5, 3.0)),
    )
    nest.Connect(neurons, rec)
    if chunk is None:
        nest.Simulate(100.0)
    else:
        for _ in range(round(100.0 / chunk)):
            nest.Simulate(chunk)
    if connect_between:
        # Connect between two Simulate calls rebuilds the connection infrastructure.
        # The spikes of the last cycle of the first call must still be delivered.
        nest.Connect(neurons[:5], neurons[:5], syn_spec={"weight": 5.0, "delay": 1.0})
    if two_simulations:
        # spikes of the last cycle of the first call must be delivered at the start of the second call
        nest.Simulate(100.0)
    ev = rec.events
    return ev["senders"], ev["times"], neurons.get("V_m"), nest.local_spike_counter


@pytest.mark.parametrize("threads, groups", [(1, 2), (4, 2), (4, 3), (4, 4), (7, 2), (7, 3), (7, 16)])
@pytest.mark.parametrize("synapse_model", ["static_synapse", "static_synapse_hpc"])
def test_identical_results(threads, groups, synapse_model):
    ref = build_and_run(1, threads, synapse_model=synapse_model)
    grp = build_and_run(groups, threads, synapse_model=synapse_model)
    assert len(ref[0]) > 100
    assert np.array_equal(ref[0], grp[0])
    assert np.array_equal(ref[1], grp[1])
    assert np.array_equal(ref[2], grp[2])
    assert ref[3] == grp[3]


def test_identical_results_single_simulation():
    ref = build_and_run(1, two_simulations=False)
    grp = build_and_run(2, two_simulations=False)
    assert np.array_equal(ref[0], grp[0]) and np.array_equal(ref[1], grp[1])


def test_parameter():
    nest.ResetKernel()
    assert nest.collocation_groups == 1
    with pytest.raises(nest.NESTErrors.BadProperty):
        nest.collocation_groups = 0
    nest.collocation_groups = 2
    n = nest.Create("iaf_psc_exp", 2)
    nest.Connect(n, n)
    nest.Simulate(1.0)
    with pytest.raises(nest.NESTErrors.BadProperty):
        nest.collocation_groups = 3


def test_parameter_after_short_simulation():
    """
    A simulation shorter than one minimum delay leaves the slice origin at 0, but the buffers are already sized.
    """
    nest.ResetKernel()
    nest.collocation_groups = 2
    n = nest.Create("iaf_psc_exp", 2)
    nest.Connect(n, n, syn_spec={"delay": 1.0})
    nest.Simulate(0.5)
    with pytest.raises(nest.NESTErrors.BadProperty):
        nest.collocation_groups = 3


# Simulate calls of 0.4 ms are shorter than the minimum delay, so many simulation cycles end before a full
# minimum delay. The groups must collocate only in the cycles in which the master thread gathers the spikes.
def test_identical_results_short_simulations():
    ref = build_and_run(1, two_simulations=False, chunk=0.4)
    grp = build_and_run(2, two_simulations=False, chunk=0.4)
    assert len(ref[0]) > 100
    assert np.array_equal(ref[0], grp[0]) and np.array_equal(ref[1], grp[1])


# Connect between the two Simulate calls rebuilds the connection infrastructure.
# The spikes of the last cycle of the first call are in the group buffers at that
# moment and must still be delivered, with the same result as without groups.
def test_identical_results_connect_between_simulations():
    ref = build_and_run(1, connect_between=True)
    grp = build_and_run(2, connect_between=True)
    assert np.array_equal(ref[0], grp[0]) and np.array_equal(ref[1], grp[1])


# One Prepare call, then two Run calls, then Cleanup. The spikes of the last
# cycle of the first Run call are in the group buffers at the start of the
# second Run call, with no prepare step in between. The test checks only that
# the result is the same as without groups.
def test_identical_results_prepare_run_run_cleanup():
    def run(groups):
        nest.ResetKernel()
        nest.local_num_threads = 4
        nest.rng_seed = 321
        nest.collocation_groups = groups
        neurons = nest.Create("iaf_psc_exp", 100, params={"I_e": 400.0})
        neurons.V_m = nest.random.uniform(-70.0, -55.0)
        nest.Connect(neurons, neurons, {"rule": "fixed_indegree", "indegree": 10}, {"weight": 20.0, "delay": 1.0})
        rec = nest.Create("spike_recorder")
        nest.Connect(neurons, rec)
        nest.Prepare()
        nest.Run(50.0)
        nest.Run(50.0)
        nest.Cleanup()
        return rec.events["senders"], rec.events["times"]

    ref, grp = run(1), run(2)
    assert len(ref[0]) > 0
    assert np.array_equal(ref[0], grp[0]) and np.array_equal(ref[1], grp[1])


def order_probe(groups, threads, probe_threads):
    """
    Return the synaptic current of a target that receives weights 1, 1 and 1e16 in the same time step.

    Parrot neurons on the threads ``probe_threads`` send the three weights. All spikes that reach a neuron in the
    same step are added into one slot of its input buffer, in the order in which they are delivered. A double cannot
    resolve a difference of 1 at 1e16: if the two weights of 1 are added first, the slot holds 1e16 + 2; if 1e16 comes
    first, each 1 is lost to rounding and the slot holds 1e16.
    """
    nest.ResetKernel()
    nest.local_num_threads = threads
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
    "threads, groups, probe_threads",
    [
        (8, 2, (0, 1, 2)),  # all three in group 0: order of the threads within a group
        (8, 2, (1, 2, 5)),  # weights 1 in group 0, 1e16 in group 1: order of the groups
        (7, 3, (0, 3, 5)),  # one weight in each of three groups
    ],
)
def test_order_of_additions(threads, groups, probe_threads):
    """
    The groups deliver the spikes in the order of the master thread: groups in increasing order, and within a group
    the threads in increasing order. An equivalence test of a random network rarely detects a change of this order;
    this probe does. It fails if the threads of a group or the groups are visited in reverse.
    """
    assert order_probe(1, threads, probe_threads) == 1e16 + 2
    assert order_probe(groups, threads, probe_threads) == 1e16 + 2
