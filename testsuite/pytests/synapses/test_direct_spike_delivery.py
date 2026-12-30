# -*- coding: utf-8 -*-
#
# test_direct_spike_delivery.py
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
Test that direct spike delivery (kernel parameter ``direct_spike_delivery``) gives exactly the same
results as the regular delivery path.

Direct delivery applies to static_synapse_hpc connections onto neuron models that support it
(currently iaf_psc_exp, iaf_psc_exp_hpc and iaf_psc_alpha); all other targets must be served by the regular path.
"""

import nest
import numpy as np
import pytest

pytestmark = pytest.mark.skipif_missing_threads


def build_and_run(
    direct,
    target_model="iaf_psc_exp",
    synapse_model="static_synapse_hpc",
    extra_nodes=False,
    weight_recorder=False,
    mixed_targets=False,
):
    nest.ResetKernel()
    nest.local_num_threads = 2
    nest.rng_seed = 123
    nest.direct_spike_delivery = direct

    n_ex, n_in = 80, 20
    if mixed_targets:
        # targets with and without direct input in the same segment: the connections of a source on a thread
        # reach both models, so the direct call path hands some of them to Connection::send() within one loop
        neurons = nest.Create(target_model, n_ex // 2, params={"I_e": 300.0}) + nest.Create(
            "iaf_psc_delta", n_ex - n_ex // 2 + n_in, params={"I_e": 300.0}
        )
    else:
        neurons = nest.Create(target_model, n_ex + n_in, params={"I_e": 300.0})
    neurons.V_m = nest.random.uniform(-70.0, -55.0)
    noise = nest.Create("poisson_generator", params={"rate": 8000.0})
    rec = nest.Create("spike_recorder")
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": 0.1})

    syn_spec = {"synapse_model": synapse_model}
    if weight_recorder:
        wr = nest.Create("weight_recorder")
        nest.CopyModel(synapse_model, "static_wr", {"weight_recorder": wr})
        syn_spec = {"synapse_model": "static_wr"}
    nest.Connect(noise, neurons, syn_spec={"weight": 15.0, "delay": 1.0})
    nest.Connect(
        neurons[:n_ex],
        neurons,
        {"rule": "fixed_indegree", "indegree": 20},
        dict(syn_spec, weight=nest.random.normal(20.0, 4.0), delay=nest.random.uniform(0.5, 3.0)),
    )
    nest.Connect(
        neurons[n_ex:],
        neurons,
        {"rule": "fixed_indegree", "indegree": 10},
        dict(syn_spec, weight=-80.0, delay=nest.random.uniform(0.5, 3.0)),
    )
    nest.Connect(neurons, rec)
    nest.Connect(mm, neurons[:10])
    nest.Simulate(200.0)
    if extra_nodes:
        # new nodes and connections between two calls to Simulate:
        # input buffers are prepared again, tables must be rebuilt
        new = nest.Create(target_model, 20, params={"I_e": 300.0})
        nest.Connect(
            neurons[:n_ex],
            new,
            {"rule": "fixed_indegree", "indegree": 10},
            dict(syn_spec, weight=nest.random.normal(20.0, 4.0), delay=nest.random.uniform(0.5, 3.0)),
        )
        nest.Connect(
            new, neurons[:n_ex], {"rule": "fixed_indegree", "indegree": 5}, dict(syn_spec, weight=10.0, delay=1.5)
        )
        nest.Connect(new, rec)
        nest.Simulate(200.0)
    ev = rec.get("events")
    vm = mm.get("events")
    result = [ev["senders"], ev["times"], vm["V_m"]]
    if weight_recorder:
        # the events of the weight recorder, in an order independent of the threads
        w = wr.get("events")
        order = np.lexsort((w["targets"], w["senders"], w["times"]))
        result += [w[key][order] for key in ("times", "senders", "targets", "weights")]
        assert len(order) > 0, "weight recorder must record"
    return result


def assert_identical(a, b):
    for x, y in zip(a, b):
        np.testing.assert_array_equal(x, y)


def test_default_is_off_and_resets():
    nest.ResetKernel()
    assert nest.direct_spike_delivery is False
    nest.direct_spike_delivery = True
    assert nest.direct_spike_delivery is True
    nest.ResetKernel()
    assert nest.direct_spike_delivery is False


@pytest.mark.parametrize("target_model", ["iaf_psc_exp", "iaf_psc_exp_hpc", "iaf_psc_alpha"])
def test_identical_to_regular_delivery(target_model):
    ref = build_and_run(False, target_model=target_model)
    assert len(ref[0]) > 0, "network must spike"
    assert_identical(ref, build_and_run(True, target_model=target_model))


@pytest.mark.parametrize("target_model", ["iaf_psc_exp", "iaf_psc_exp_hpc", "iaf_psc_alpha"])
def test_identical_with_nodes_added_between_simulations(target_model):
    ref = build_and_run(False, target_model=target_model, extra_nodes=True)
    assert_identical(ref, build_and_run(True, target_model=target_model, extra_nodes=True))


def test_unsupported_target_model_uses_regular_path():
    ref = build_and_run(False, target_model="iaf_psc_delta")
    assert len(ref[0]) > 0, "network must spike"
    assert_identical(ref, build_and_run(True, target_model="iaf_psc_delta"))


def test_weight_recorder_still_receives_events():
    ref = build_and_run(False, weight_recorder=True)
    assert_identical(ref, build_and_run(True, weight_recorder=True))


def test_mixed_targets_in_one_segment():
    ref = build_and_run(False, mixed_targets=True)
    assert len(ref[0]) > 0, "network must spike"
    assert_identical(ref, build_and_run(True, mixed_targets=True))


def test_static_synapse_unaffected():
    """
    A synapse model that stores a pointer to its target, such as ``static_synapse``, keeps the regular path.
    """
    ref = build_and_run(False, synapse_model="static_synapse")
    assert_identical(ref, build_and_run(True, synapse_model="static_synapse"))


def run_sign_change(direct, target_model):
    """
    Simulate one target with input of both signs, flip the sign of some weights, simulate again.

    The target has different time constants for excitatory and inhibitory input, so that its membrane potential
    shows through which channel each spike arrived. Parrot neurons relay the spikes of the generators, so that
    the spikes reach the target through the connection infrastructure of neurons.
    """
    nest.ResetKernel()
    nest.local_num_threads = 2
    nest.direct_spike_delivery = direct
    n_src = 8
    generators = nest.Create("spike_generator", n_src)
    for k, g in enumerate(generators):
        g.spike_times = np.round(np.arange(1.0 + 0.3 * k, 100.0, 2.0 + 0.7 * k), 1)
    parrots = nest.Create("parrot_neuron", n_src)
    target = nest.Create(target_model, params={"tau_syn_ex": 1.5, "tau_syn_in": 6.0, "V_th": 1e6})
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": 0.1})
    nest.Connect(generators, parrots, "one_to_one")
    # positive, negative and zero weights, delays of one and of several steps
    weights = [40.0, -60.0, 25.0, -35.0, 0.0, 50.0, -20.0, 30.0]
    delays = [0.1, 0.5, 1.0, 1.7, 0.1, 2.3, 0.4, 1.1]
    for p, w, d in zip(parrots, weights, delays):
        nest.Connect(p, target, syn_spec={"synapse_model": "static_synapse_hpc", "weight": w, "delay": d})
    nest.Connect(mm, target)
    nest.Simulate(50.0)
    conns = nest.GetConnections(parrots, target)
    flipped = conns[::2]
    flipped.weight = [-w for w in flipped.weight]
    nest.Simulate(50.0)
    return mm.get("events")["V_m"], np.array(conns.weight)


@pytest.mark.parametrize("target_model", ["iaf_psc_exp", "iaf_psc_exp_hpc", "iaf_psc_alpha"])
def test_weights_that_change_sign(target_model):
    """
    Spikes over a connection whose weight changes sign between two simulations reach the channel of the new sign.
    """
    ref_vm, ref_w = run_sign_change(False, target_model)
    vm, w = run_sign_change(True, target_model)
    # the flip took place: four weights changed sign, the zero weight stays zero
    assert np.count_nonzero(np.sign(ref_w) != np.sign([40.0, -60.0, 25.0, -35.0, 0.0, 50.0, -20.0, 30.0])) == 3
    np.testing.assert_array_equal(w, ref_w)
    np.testing.assert_array_equal(vm, ref_vm)
