# -*- coding: utf-8 -*-
#
# test_issue_3489.py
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
Spikes in transit across a change of connectivity between two ``Simulate()`` calls.

The spikes of the last time slice of a ``Simulate()`` call are delivered at the beginning of the next call. A
``Connect()`` or ``Disconnect()`` in between must not change where these spikes go (#3489). The tests compare
compressed and uncompressed spike delivery; each MPI process compares the spikes it records.
"""

import nest
import numpy as np
import pytest


def recorded(sr):
    ev = sr.events
    order = np.lexsort((ev["senders"], ev["times"]))
    return list(zip(ev["times"][order], ev["senders"][order]))


def parrot_case(compressed):
    """
    p_a spikes at 9.5 ms, in the last slice of the first Simulate(), and is connected to p_t only. The new
    connection p_new -> p_x has a smaller source node ID than p_a and shifts the compressed indices.
    """

    nest.ResetKernel()
    nest.use_compressed_spikes = compressed
    p_new, p_a, p_t, p_x = nest.Create("parrot_neuron", 4)
    sg = nest.Create("spike_generator", params={"spike_times": [8.5]})
    sr = nest.Create("spike_recorder")
    nest.Connect(sg, p_a, syn_spec={"delay": 1.0})
    nest.Connect(p_a, p_t, syn_spec={"delay": 1.0})
    nest.Connect(p_a + p_t + p_x, sr)
    nest.Simulate(10.0)
    nest.Connect(p_new, p_x, syn_spec={"delay": 1.0})
    nest.Simulate(5.0)
    return recorded(sr), (p_a.global_id, p_t.global_id)


def network_case(compressed, rng_seed):
    """Build network using two threads, since error was thread-dependent."""

    nest.ResetKernel()
    nest.set(
        local_num_threads=2, rng_seed=rng_seed, use_compressed_spikes=compressed, verbosity=nest.VerbosityLevel.ERROR
    )
    nest.CopyModel("static_synapse", "syn_new", {"weight": -20.0, "delay": 1.0})
    n_ex, n_in = 80, 20
    neurons = nest.Create("iaf_psc_exp", n_ex + n_in, params={"I_e": 300.0})
    neurons.V_m = nest.random.uniform(-70.0, -55.0)
    noise = nest.Create("poisson_generator", params={"rate": 8000.0})
    sr = nest.Create("spike_recorder")
    nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
    nest.Connect(neurons[:n_ex], neurons, {"rule": "fixed_indegree", "indegree": 20}, {"weight": 10.0, "delay": 1.0})
    nest.Connect(neurons[n_ex:], neurons, {"rule": "fixed_indegree", "indegree": 10}, {"weight": -40.0, "delay": 1.0})
    nest.Connect(neurons, sr)
    nest.Simulate(100.0)
    nest.Connect(neurons[n_ex:], neurons[:n_ex], {"rule": "pairwise_bernoulli", "p": 0.2}, {"synapse_model": "syn_new"})

    # This disconnection caused problems in form of different spike times
    # in the second part of the simulation
    nest.GetConnections(synapse_model="syn_new")[::2].disconnect()

    nest.Simulate(100.0)
    return recorded(sr)


def test_parrot_spike_in_transit_reaches_original_target():
    """Test that adding a connection does not cause changes in delivered spikes."""

    spikes = {compressed: parrot_case(compressed) for compressed in (False, True)}
    assert spikes[True] == spikes[False]
    events, (p_a, p_t) = spikes[True]
    if nest.NumProcesses() == 1:
        assert events == [(9.5, p_a), (10.5, p_t)]


@pytest.mark.skipif_missing_threads
@pytest.mark.parametrize("run_no", range(5))
@pytest.mark.parametrize("rng_seed", range(11, 22, 3))
def test_network_compressed_equals_uncompressed(rng_seed, run_no):
    """Test that network delivers the same spikes if some connections are removed between Simulate() calls."""

    assert network_case(True, rng_seed) == network_case(False, rng_seed)


def gap_junction_case(connect_between_calls, first_secondary):
    """
    Return the membrane potential of a neuron coupled by a gap junction from the second Simulate() call on.

    The gap junction is either connected between the calls or connected before the first call with weight 0 and set to
    its weight between the calls, which leaves the connection infrastructure unchanged. With ``first_secondary``, it is
    the first secondary connection of the network.
    """

    nest.ResetKernel()
    nest.resolution = 0.05
    n = nest.Create("hh_psc_alpha_gap", 4)
    n[0].I_e = 200.0
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": 0.05})
    nest.Connect(mm, n)
    gap_spec = {"rule": "one_to_one", "make_symmetric": True}
    if not first_secondary:
        nest.Connect(n[2], n[3], gap_spec, {"synapse_model": "gap_junction", "weight": 0.5})
    if not connect_between_calls:
        nest.Connect(n[0], n[1], gap_spec, {"synapse_model": "gap_junction", "weight": 0.0})
    nest.Simulate(10.0)
    if connect_between_calls:
        nest.Connect(n[0], n[1], gap_spec, {"synapse_model": "gap_junction", "weight": 0.5})
    else:
        nest.GetConnections(source=n[0] + n[1], target=n[0] + n[1], synapse_model="gap_junction").set(weight=0.5)
    nest.Simulate(10.0)
    events = mm.events
    return events["V_m"][events["senders"] == n[1].global_id]


@pytest.mark.skipif_missing_gsl
@pytest.mark.parametrize("first_secondary", [True, False])
def test_gap_junction_connected_between_simulate_calls(first_secondary):
    """Test that a gap junction connected between Simulate() calls acts from the start of the second call."""

    np.testing.assert_allclose(
        gap_junction_case(True, first_secondary), gap_junction_case(False, first_secondary), rtol=0, atol=1e-6
    )


@pytest.mark.parametrize("use_run", [False, True])
def test_disconnect_only_where_connections_exist(use_run):
    """Test that disconnecting on the processes that hold connections only does not hang the next Simulate() or Run()."""

    nest.ResetKernel()
    n = nest.Create("parrot_neuron", 2)
    nest.Connect(n[0], n[1])
    if use_run:
        with nest.RunManager():
            nest.Run(1.0)
            conns = nest.GetConnections()
            if conns:
                conns.disconnect()
            nest.Run(1.0)
    else:
        nest.Simulate(1.0)
        conns = nest.GetConnections()
        if conns:
            conns.disconnect()
        nest.Simulate(1.0)
    assert len(nest.GetConnections()) == 0
