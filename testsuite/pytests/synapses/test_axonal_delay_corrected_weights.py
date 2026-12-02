# -*- coding: utf-8 -*-
#
# test_axonal_delay_corrected_weights.py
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
Verify retrospective weight correction for ``stdp_pl_synapse_hom_ax_delay``.

``test_stdp_pl_synapse_hom`` compares weights recorded by a weight recorder,
which reflect pre-correction transmitted weights. Here we check the corrected
results against a causal reference evaluated with the full post-synaptic spike
train:

- Final synapse weights once all pending corrections have completed.
- Delivered post-synaptic input (via the target neuron's ``V_m`` trace), to
  catch incorrect ``WeightCorrectionEvent`` deltas.

All neuron models supporting predominantly axonal delays are tested, including
the boundary ``axonal_delay == dendritic_delay`` where the buffer is active
but no corrections should fire.
"""

from math import exp

import nest
import numpy as np
import pytest

RESOLUTION = 0.1
SIMTIME = 120.0
DRIVE_DELAY = 1.0
DRIVE_WEIGHT = 3000.0
N_PRE = 8
N_POST = 5
INITIAL_WEIGHT = 0.5
TAU_MINUS = 33.7
SYNAPSE_PARAMS = {"lambda": 0.1, "alpha": 0.1, "mu": 0.4, "tau_plus": 20.0}
EPS = 1e-6

# Neuron models supporting predominantly axonal delays (see ``Node::supports_axonal_delay_corrections()``).
SUPPORTED_NEURONS = ["iaf_psc_alpha", "iaf_psc_exp", "iaf_psc_delta", "parrot_neuron"]


def _facilitate(weight, kplus):
    return weight + SYNAPSE_PARAMS["lambda"] * pow(weight, SYNAPSE_PARAMS["mu"]) * kplus


def _depress(weight, kminus):
    new_weight = weight - SYNAPSE_PARAMS["alpha"] * SYNAPSE_PARAMS["lambda"] * weight * kminus
    return new_weight if new_weight > 0.0 else 0.0


def _causal_spike_weights(pre_spikes, post_spikes, axonal_delay, dendritic_delay):
    """Compute per-spike weights as ``send()`` would with full post history.

    Mirrors ``stdp_pl_synapse_hom_ax_delay::send()``: facilitation integrates
    over ``(t_last_pre + d_axon - d_dend, t_pre + d_axon - d_dend]`` (matching
    ``get_history()``), and depression reads the post-synaptic trace strictly
    before ``t_pre + d_axon - d_dend`` (matching ``get_K_value()``).
    ``t_lastspike_`` starts at ``-d_axon`` so the synapse starts at t = 0.
    """
    weight = INITIAL_WEIGHT
    kplus = 0.0
    t_last_pre = -axonal_delay
    spike_weights = []

    for t_pre in pre_spikes:
        t_arrival = t_pre + axonal_delay - dendritic_delay
        for t_post in post_spikes:
            if t_last_pre + axonal_delay - dendritic_delay + EPS < t_post <= t_arrival + EPS:
                minus_dt = t_last_pre + axonal_delay - (t_post + dendritic_delay)
                weight = _facilitate(weight, kplus * exp(minus_dt / SYNAPSE_PARAMS["tau_plus"]))
        kminus = sum(exp((t_post - t_arrival) / TAU_MINUS) for t_post in post_spikes if t_arrival - t_post > EPS)
        weight = _depress(weight, kminus)
        spike_weights.append(weight)
        kplus = kplus * exp((t_last_pre - t_pre) / SYNAPSE_PARAMS["tau_plus"]) + 1.0
        t_last_pre = t_pre

    return spike_weights


def _causal_weight(pre_spikes, post_spikes, axonal_delay, dendritic_delay):
    """Return the final weight produced by ``_causal_spike_weights``."""
    spike_weights = _causal_spike_weights(pre_spikes, post_spikes, axonal_delay, dendritic_delay)
    return spike_weights[-1] if spike_weights else INITIAL_WEIGHT


def _simulate(axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model="iaf_psc_alpha"):
    """Drive prescribed spike trains through an all-to-all ax-delay projection."""
    nest.ResetKernel()
    nest.set(resolution=RESOLUTION, local_num_threads=num_threads)

    # Stop generating spikes well before SIMTIME (at 80 ms of 120 ms) so all
    # in-flight spikes and weight corrections settle before reading final weights.
    # Each pre and post neuron gets its own start offset (0.1 * i, 0.1 * j) and
    # firing interval (+ 0.1 * (i % 5) for pre, + 0.1 * (j % 7) for post) so the
    # all-to-all synapses see varied spike timings instead of firing in lockstep.
    # Rounding to 1 decimal removes float drift accumulated by np.arange() (e.g.
    # 4.300000000000001), which Time::ms_stamp() would round up to the next
    # 0.1 ms step.
    stop = SIMTIME - 2.0 * (SIMTIME / 6.0)
    pre_drive = [np.round(np.arange(1.0 + 0.1 * i, stop, pre_interval + 0.1 * (i % 5)), 1) for i in range(N_PRE)]
    post_drive = [np.round(np.arange(2.0 + 0.1 * j, stop, 1.3 + 0.1 * (j % 7)), 1) for j in range(N_POST)]

    # parrot_neuron repeats its input spikes at known times. Post-synaptic spike times are read back from the recorder.
    pre = nest.Create("parrot_neuron", N_PRE)
    # parrot_neuron has no refractory period and repeats port 0 only, so connect
    # plastic synapses to port 1 to avoid perturbing a parrot target's firing.
    is_parrot = neuron_model == "parrot_neuron"
    post_params = {"tau_minus": TAU_MINUS} if is_parrot else {"tau_minus": TAU_MINUS, "t_ref": 0.0}
    post = nest.Create(neuron_model, N_POST, params=post_params)
    pre_gen = nest.Create("spike_generator", N_PRE, params=[{"spike_times": t} for t in pre_drive])
    post_gen = nest.Create("spike_generator", N_POST, params=[{"spike_times": t} for t in post_drive])

    nest.Connect(pre_gen, pre, "one_to_one", syn_spec={"synapse_model": "static_synapse", "delay": DRIVE_DELAY})
    nest.Connect(
        post_gen,
        post,
        "one_to_one",
        syn_spec={"synapse_model": "static_synapse", "weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY},
    )

    recorder = nest.Create("spike_recorder")
    nest.Connect(pre + post, recorder, syn_spec={"synapse_model": "static_synapse"})

    nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", SYNAPSE_PARAMS)
    syn_spec = {
        "synapse_model": "stdp_pl_synapse_hom_ax_delay",
        "weight": INITIAL_WEIGHT,
        "axonal_delay": axonal_delay,
        "dendritic_delay": dendritic_delay,
    }
    if is_parrot:
        syn_spec["receptor_type"] = 1
    nest.Connect(pre, post, "all_to_all", syn_spec=syn_spec)

    nest.Simulate(SIMTIME)

    senders = recorder.events["senders"]
    times = recorder.events["times"]
    recorded = {node: np.sort(times[senders == node]) for node in pre.tolist() + post.tolist()}

    # Under MPI, spike_recorder only sees local senders, whereas connections
    # live on the target rank. Derive pre-synaptic times from pre_drive and
    # verify them against the recorder wherever the parrot neuron is local.
    trains = {}
    for node, drive in zip(pre.tolist(), pre_drive):
        trains[node] = np.round(drive + DRIVE_DELAY, 10)
        if len(recorded[node]) > 0:
            assert recorded[node] == pytest.approx(trains[node]), f"parrot {node} did not repeat its input"
    # Post-synaptic targets are local to this rank, so their recorded trains are complete.
    for node in post.tolist():
        trains[node] = recorded[node]

    return nest.GetConnections(synapse_model="stdp_pl_synapse_hom_ax_delay"), trains


def _record_vm(neuron_model, post_drive, simtime, connect_pre):
    """Simulate a driven target neuron and return its V_m trace and spike times."""
    nest.ResetKernel()
    nest.set(resolution=RESOLUTION, local_num_threads=1)

    post = nest.Create(neuron_model, params={"tau_minus": TAU_MINUS, "t_ref": 0.0})
    post_gen = nest.Create("spike_generator", params={"spike_times": post_drive})
    nest.Connect(post_gen, post, syn_spec={"weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY})

    connect_pre(post)

    sr = nest.Create("spike_recorder")
    nest.Connect(post, sr)
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": RESOLUTION})
    nest.Connect(mm, post)

    nest.Simulate(simtime)
    return mm.events["V_m"], np.sort(sr.events["times"])


@pytest.mark.parametrize(
    "axonal_delay, dendritic_delay, pre_interval",
    [
        (2.0, 0.5, 0.7),  # multiple spikes in flight on one connection
        (2.0, 0.0, 0.7),  # purely axonal delay, same regime
        (3.0, 0.1, 0.7),  # axonal delay spanning several min-delay intervals
        (2.0, 0.5, 3.0),  # interval > axonal - dendritic: no hand-off needed
        (1.0, 0.5, 0.7),  # critical window shorter than one min-delay interval
        (1.5, 1.5, 0.7),  # axonal == dendritic: no corrections required
    ],
)
# NEST raises on local_num_threads > 1 when built without OpenMP support.
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("neuron_model", SUPPORTED_NEURONS)
def test_corrected_weights_match_causal_reference(
    axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model
):
    """Verify that final synapse weights match the causal reference."""
    connections, trains = _simulate(axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model)

    sources = connections.source
    targets = connections.target
    weights = connections.weight
    if not isinstance(sources, (list, tuple)):
        sources, targets, weights = [sources], [targets], [weights]

    assert len(sources) > 0, "no local ax-delay connections to check"

    reference = {}
    for source, target, weight in zip(sources, targets, weights):
        if (source, target) not in reference:
            reference[(source, target)] = _causal_weight(trains[source], trains[target], axonal_delay, dendritic_delay)
        expected = reference[(source, target)]
        assert weight == pytest.approx(
            expected, rel=1e-9
        ), f"synapse {source}->{target} ended at {weight!r}, expected {expected!r}"


@pytest.mark.parametrize("neuron_model", SUPPORTED_NEURONS)
def test_corrections_actually_fire(neuron_model):
    """Verify that corrections fire when axonal > dendritic and never when equal."""
    _simulate(axonal_delay=2.0, dendritic_delay=0.5, pre_interval=0.7, num_threads=1, neuron_model=neuron_model)
    assert nest.num_corrections > 0

    _simulate(axonal_delay=1.5, dendritic_delay=1.5, pre_interval=0.7, num_threads=1, neuron_model=neuron_model)
    assert nest.num_corrections == 0


@pytest.mark.parametrize(
    "axonal_delay, dendritic_delay, pre_interval",
    [
        (2.0, 0.5, 0.5),  # multiple spikes in flight on one connection
        (3.0, 0.5, 0.5),  # axonal delay spanning several min-delay intervals
        (2.0, 0.5, 3.0),  # interval > axonal - dendritic: no hand-off needed
        (1.0, 0.5, 0.5),  # critical window shorter than one min-delay interval
        (1.5, 1.5, 0.5),  # axonal == dendritic: no corrections required
    ],
)
@pytest.mark.parametrize("neuron_model", ["iaf_psc_alpha", "iaf_psc_exp", "iaf_psc_delta"])
def test_delivered_weights_match_causal_reference(axonal_delay, dendritic_delay, pre_interval, neuron_model):
    """Verify that delivered spike weights match the causal reference.

    Compares the target neuron's ``V_m`` trace against a reference neuron
    driven with the exact causal per-spike weights. Requires
    ``dendritic_delay > 0`` so pending spikes remain in the target's ring
    buffer when corrections arrive.
    """

    TEST_SIMTIME = 40.0
    # Binary-exact intervals keep t_spike on exact grid steps in Time::ms_stamp().
    PRE_DRIVE = np.arange(1.0, 30.0, pre_interval)
    POST_DRIVE = np.arange(2.0, 30.0, 1.5)
    PRE_SPIKES = PRE_DRIVE + DRIVE_DELAY

    def connect_plastic(post):
        pre = nest.Create("parrot_neuron")
        pre_gen = nest.Create("spike_generator", params={"spike_times": PRE_DRIVE})
        nest.Connect(pre_gen, pre, syn_spec={"delay": DRIVE_DELAY})
        nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", SYNAPSE_PARAMS)
        nest.Connect(
            pre,
            post,
            syn_spec={
                "synapse_model": "stdp_pl_synapse_hom_ax_delay",
                "weight": INITIAL_WEIGHT,
                "axonal_delay": axonal_delay,
                "dendritic_delay": dendritic_delay,
            },
        )

    def connect_reference(post, weights):
        pre_gen = nest.Create("spike_generator", params={"spike_times": PRE_SPIKES, "spike_weights": weights})
        nest.Connect(pre_gen, post, syn_spec={"delay": axonal_delay + dendritic_delay})

    vm_actual, post_spikes = _record_vm(neuron_model, POST_DRIVE, TEST_SIMTIME, connect_plastic)
    causal_weights = _causal_spike_weights(PRE_SPIKES, post_spikes, axonal_delay, dendritic_delay)
    vm_ref, _ = _record_vm(neuron_model, POST_DRIVE, TEST_SIMTIME, lambda post: connect_reference(post, causal_weights))

    assert vm_actual == pytest.approx(vm_ref, rel=1e-9, abs=1e-9)


def _run_set_status_equivalence(
    init_axonal,
    init_dendritic,
    set_params,
    final_axonal,
    final_dendritic,
    synapse_model="stdp_pl_synapse_hom_ax_delay",
    neuron_model="iaf_psc_alpha",
    num_threads=1,
    receptor_type=0,
    use_spike_train_injector=False,
):
    """Run two simulations (SetStatus after Connect vs direct Connect) and return weights, V_m/spikes, and counts."""
    pre_drive = np.round(np.arange(1.0, 25.0, 0.5), 1)
    post_drive = np.round(np.arange(2.0, 25.0, 1.5), 1)
    is_parrot = neuron_model == "parrot_neuron"

    def run_case(via_set_status):
        nest.ResetKernel()
        nest.set(resolution=RESOLUTION, local_num_threads=num_threads)

        actual_syn = synapse_model
        if synapse_model == "custom_ax_delay":
            nest.CopyModel("stdp_pl_synapse_hom_ax_delay", "custom_ax_delay")

        nest.SetDefaults(actual_syn, SYNAPSE_PARAMS)

        if use_spike_train_injector:
            pre = nest.Create("spike_train_injector", params={"spike_times": pre_drive + DRIVE_DELAY})
        else:
            pre = nest.Create("parrot_neuron")
            pre_gen = nest.Create("spike_generator", params={"spike_times": pre_drive})
            nest.Connect(pre_gen, pre, syn_spec={"delay": DRIVE_DELAY})

        post_params = {"tau_minus": TAU_MINUS} if is_parrot else {"tau_minus": TAU_MINUS, "t_ref": 0.0}
        post = nest.Create(neuron_model, params=post_params)
        post_gen = nest.Create("spike_generator", params={"spike_times": post_drive})
        nest.Connect(post_gen, post, syn_spec={"weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY})

        sr = nest.Create("spike_recorder")
        nest.Connect(post, sr)
        mm = None
        if not is_parrot:
            mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": RESOLUTION})
            nest.Connect(mm, post)

        syn_spec = {
            "synapse_model": actual_syn,
            "weight": INITIAL_WEIGHT,
            "axonal_delay": init_axonal if via_set_status else final_axonal,
            "dendritic_delay": init_dendritic if via_set_status else final_dendritic,
        }
        if is_parrot:
            syn_spec["receptor_type"] = receptor_type

        conn = nest.Connect(pre, post, syn_spec=syn_spec, return_synapsecollection=True)
        if via_set_status:
            conn.set(set_params)

        nest.Simulate(40.0)

        vm = mm.events["V_m"] if mm is not None else None
        return conn.get("weight"), vm, np.sort(sr.events["times"]), nest.num_corrections

    return run_case(True), run_case(False)


@pytest.mark.parametrize(
    "init_ax, init_dend, set_params, final_ax, final_dend",
    [
        (0.0, 1.0, {"axonal_delay": 2.0, "dendritic_delay": 0.5}, 2.0, 0.5),
        (0.0, 1.0, {"axonal_delay": 1.5, "dendritic_delay": 1.5}, 1.5, 1.5),
        (2.0, 3.0, {"dendritic_delay": 1.0}, 2.0, 1.0),
        (2.0, 0.5, {"axonal_delay": 4.0}, 4.0, 0.5),
        (2.0, 1.0, {"axonal_delay": 0.0, "dendritic_delay": 2.0}, 0.0, 2.0),
    ],
)
@pytest.mark.parametrize(
    "synapse_model",
    [
        "stdp_pl_synapse_hom_ax_delay",
        "stdp_pl_synapse_hom_ax_delay_hpc",
        "stdp_pl_synapse_hom_ax_delay_lbl",
        "custom_ax_delay",
    ],
)
@pytest.mark.parametrize("num_threads", [1, pytest.param(2, marks=pytest.mark.skipif_missing_threads)])
def test_set_status_delay_change_matches_direct_connect(
    init_ax, init_dend, set_params, final_ax, final_dend, synapse_model, num_threads
):
    """Changing delays via SetStatus() before Simulate() matches direct Connect() across variants and threads."""
    (w_set, vm_set, sp_set, _), (w_dir, vm_dir, sp_dir, _) = _run_set_status_equivalence(
        init_ax,
        init_dend,
        set_params,
        final_ax,
        final_dend,
        synapse_model=synapse_model,
        num_threads=num_threads,
    )

    assert w_set == pytest.approx(w_dir, rel=1e-12, abs=1e-12)
    assert vm_set == pytest.approx(vm_dir, rel=1e-9, abs=1e-9)
    assert sp_set == pytest.approx(sp_dir, rel=1e-12, abs=1e-12)


@pytest.mark.parametrize("neuron_model", SUPPORTED_NEURONS)
def test_set_status_delay_change_all_supported_neurons(neuron_model):
    """Changing non-predominant to predominant via SetStatus() works for all supported target neuron models."""
    cases = [1, 0] if neuron_model == "parrot_neuron" else [0]
    for rport in cases:
        (w_set, vm_set, sp_set, corr_set), (w_dir, vm_dir, sp_dir, corr_dir) = _run_set_status_equivalence(
            0.0,
            1.0,
            {"axonal_delay": 2.0, "dendritic_delay": 0.5},
            2.0,
            0.5,
            neuron_model=neuron_model,
            receptor_type=rport,
        )
        assert w_set == pytest.approx(w_dir, rel=1e-12, abs=1e-12)
        assert corr_set == corr_dir
        assert corr_set > 0
        assert sp_set == pytest.approx(sp_dir, rel=1e-12, abs=1e-12)
        if vm_set is not None:
            assert vm_set == pytest.approx(vm_dir, rel=1e-9, abs=1e-9)


def test_set_status_delay_change_spike_train_injector():
    """Verify SetStatus() delay changes work with spike_train_injector -> neuron."""
    (w_set, vm_set, _, corr_set), (w_dir, vm_dir, _, corr_dir) = _run_set_status_equivalence(
        0.0,
        1.0,
        {"axonal_delay": 2.0, "dendritic_delay": 0.5},
        2.0,
        0.5,
        use_spike_train_injector=True,
    )
    assert w_set == pytest.approx(w_dir, rel=1e-12, abs=1e-12)
    assert vm_set == pytest.approx(vm_dir, rel=1e-9, abs=1e-9)
    assert corr_set == corr_dir
    assert corr_set > 0


def test_set_status_resets_t_lastspike():
    """Verify SetStatus() updates t_lastspike_ = -axonal_delay so early post spikes are facilitated when Kplus > 0."""

    def run_early_post(via_set_status):
        nest.ResetKernel()
        nest.resolution = RESOLUTION
        nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", SYNAPSE_PARAMS)

        pre = nest.Create("spike_train_injector", params={"spike_times": [5.0]})
        post = nest.Create("iaf_psc_alpha", params={"tau_minus": TAU_MINUS, "t_ref": 0.0})
        post_gen = nest.Create("spike_generator", params={"spike_times": [1.0]})
        nest.Connect(post_gen, post, syn_spec={"weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY})

        syn_spec = {
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "weight": INITIAL_WEIGHT,
            "Kplus": 1.0,
            "axonal_delay": 0.0 if via_set_status else 3.0,
            "dendritic_delay": 1.0 if via_set_status else 0.5,
        }
        conn = nest.Connect(pre, post, syn_spec=syn_spec, return_synapsecollection=True)
        if via_set_status:
            conn.set({"axonal_delay": 3.0, "dendritic_delay": 0.5})

        nest.Simulate(20.0)
        return conn.get("weight")

    w_set = run_early_post(True)
    w_dir = run_early_post(False)
    assert w_set == pytest.approx(w_dir, rel=1e-12, abs=1e-12)
    # Verify the early post spike at t=2.0 actually facilitated the synapse (t_lastspike_ was reset to -3.0).
    assert w_set > INITIAL_WEIGHT
