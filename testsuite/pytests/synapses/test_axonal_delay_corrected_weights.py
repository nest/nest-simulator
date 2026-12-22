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
but no corrections should fire, and parrot targets that emit spikes with
multiplicity.

Finally, the weights must not depend on how the simulation time is split into
calls of ``Run()``: the kernel retires expired correction entries after the
update of each ``min_delay`` interval, or of the part of it that a run covers.
This also holds for frozen targets, which receive spikes but are not updated.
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
SYNAPSE_MODEL = "stdp_pl_synapse_hom_ax_delay"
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


def _simulate(
    axonal_delay,
    dendritic_delay,
    pre_interval,
    num_threads,
    neuron_model="iaf_psc_alpha",
    run_chunk=None,
    frozen_until=None,
    post_multiplicity=1,
    synapse_models=(SYNAPSE_MODEL,),
):
    """Drive prescribed spike trains through an all-to-all ax-delay projection.

    With ``run_chunk``, the simulation time is split into calls of ``Run()`` of this duration. With ``frozen_until``,
    the post-synaptic neurons are frozen until this time. Each post-synaptic drive spike has multiplicity
    ``post_multiplicity``, which a parrot target repeats. The pre-synaptic neurons connect through the
    ``synapse_models`` in turn; models other than ``SYNAPSE_MODEL`` are created as copies of it.
    """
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
    post_gen = nest.Create(
        "spike_generator",
        N_POST,
        params=[{"spike_times": t, "spike_multiplicities": [post_multiplicity] * len(t)} for t in post_drive],
    )

    nest.Connect(pre_gen, pre, "one_to_one", syn_spec={"synapse_model": "static_synapse", "delay": DRIVE_DELAY})
    nest.Connect(
        post_gen,
        post,
        "one_to_one",
        syn_spec={"synapse_model": "static_synapse", "weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY},
    )

    recorder = nest.Create("spike_recorder")
    nest.Connect(pre + post, recorder, syn_spec={"synapse_model": "static_synapse"})

    syn_spec = {
        "weight": INITIAL_WEIGHT,
        "axonal_delay": axonal_delay,
        "dendritic_delay": dendritic_delay,
    }
    if is_parrot:
        syn_spec["receptor_type"] = 1
    for i, model in enumerate(synapse_models):
        if model != SYNAPSE_MODEL:
            nest.CopyModel(SYNAPSE_MODEL, model)
        nest.SetDefaults(model, SYNAPSE_PARAMS)
        nest.Connect(pre[i :: len(synapse_models)], post, "all_to_all", syn_spec=syn_spec | {"synapse_model": model})

    if frozen_until is not None:
        post.frozen = True
        nest.Simulate(frozen_until)
        post.frozen = False
        nest.Simulate(SIMTIME - frozen_until)
    elif run_chunk is None:
        nest.Simulate(SIMTIME)
    else:
        n_chunks = round(SIMTIME / run_chunk)
        assert n_chunks * run_chunk == pytest.approx(SIMTIME)
        with nest.RunManager():
            for _ in range(n_chunks):
                nest.Run(run_chunk)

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

    return nest.GetConnections(pre, post), trains


def _record_vm(
    neuron_model,
    post_drive,
    simtime,
    connect_pre,
    resolution=RESOLUTION,
    num_threads=1,
    drive_delay=DRIVE_DELAY,
):
    """Simulate a driven target neuron and return its V_m trace, spike times, and NodeCollection."""
    nest.ResetKernel()
    nest.set(resolution=resolution, local_num_threads=num_threads)

    post = nest.Create(neuron_model, params={"tau_minus": TAU_MINUS, "t_ref": 0.0})
    post_gen = nest.Create("spike_generator", params={"spike_times": post_drive})
    nest.Connect(post_gen, post, syn_spec={"weight": DRIVE_WEIGHT, "delay": drive_delay})

    connect_pre(post)

    sr = nest.Create("spike_recorder")
    nest.Connect(post, sr, syn_spec={"delay": drive_delay})
    mm = nest.Create("multimeter", params={"record_from": ["V_m"], "interval": resolution})
    nest.Connect(mm, post, syn_spec={"delay": drive_delay})

    nest.Simulate(simtime)
    return mm.events["V_m"], np.sort(sr.events["times"]), post


def _assert_vm_matches_causal_reference(
    neuron_model,
    post_drive,
    simtime,
    pre_specs,
    connect_plastic,
    resolution=RESOLUTION,
    num_threads=1,
    drive_delay=DRIVE_DELAY,
    check_weights=False,
    check_archiver_bound=False,
):
    """Verify delivered V_m (and optionally final weights and archiver length) against a causal reference."""
    plastic_nodes = {}

    def _connect_and_track(post):
        plastic_nodes["pre_and_specs"] = connect_plastic(post)

    vm_actual, post_spikes, post = _record_vm(
        neuron_model, post_drive, simtime, _connect_and_track, resolution, num_threads, drive_delay
    )
    is_local = post.local

    if is_local:
        assert len(post_spikes) > 0
        if check_weights:
            for pre_node, pre_spikes, ax, dend, syn_model in plastic_nodes["pre_and_specs"]:
                conns = nest.GetConnections(pre_node, post, synapse_model=syn_model)
                assert len(conns) == 1
                expected = _causal_weight(pre_spikes, post_spikes, ax, dend)
                assert conns.weight == pytest.approx(expected, rel=1e-9)
        if check_archiver_bound:
            assert post.get("archiver_length") < len(post_spikes) // 2

    def connect_reference(post_ref):
        for pre_spikes, ax, dend in pre_specs:
            weights = (
                _causal_spike_weights(pre_spikes, post_spikes, ax, dend)
                if is_local
                else [INITIAL_WEIGHT] * len(pre_spikes)
            )
            pre_gen = nest.Create("spike_generator", params={"spike_times": pre_spikes, "spike_weights": weights})
            nest.Connect(pre_gen, post_ref, syn_spec={"delay": round(ax + dend, 10)})

    vm_ref, _, _ = _record_vm(
        neuron_model, post_drive, simtime, connect_reference, resolution, num_threads, drive_delay
    )

    if is_local:
        assert len(vm_actual) > 0
        assert vm_actual == pytest.approx(vm_ref, rel=1e-9, abs=1e-9)


def _assert_weights_match_causal_reference(connections, trains, axonal_delay, dendritic_delay):
    """Compare the final weight of each connection with the causal reference."""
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


CORRECTED_WEIGHTS_CASES = [
    (2.0, 0.5, 0.7),  # multiple spikes in flight on one connection
    (3.0, 0.1, 0.7),  # axonal delay spanning several min-delay intervals, minimal dendritic delay
    (2.0, 0.5, 3.0),  # interval > axonal - dendritic: no hand-off needed
    (1.0, 0.5, 0.7),  # critical window shorter than one min-delay interval
    (1.5, 1.5, 0.7),  # axonal == dendritic: no corrections required
]

REPRESENTATIVE_WEIGHTS_CASES = [
    (2.0, 0.5, 0.7),  # multiple spikes in flight on one connection
    (3.0, 0.1, 0.7),  # axonal delay spanning several min-delay intervals
    (1.5, 1.5, 0.7),  # axonal == dendritic: no corrections required
]


@pytest.mark.parametrize("axonal_delay, dendritic_delay, pre_interval", CORRECTED_WEIGHTS_CASES)
# NEST raises on local_num_threads > 1 when built without OpenMP support.
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("neuron_model", SUPPORTED_NEURONS)
def test_corrected_weights_match_causal_reference(
    axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model
):
    """Verify final weights match the causal reference and corrections fire only when axonal > dendritic."""
    connections, trains = _simulate(axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model)
    _assert_weights_match_causal_reference(connections, trains, axonal_delay, dendritic_delay)
    if axonal_delay > dendritic_delay:
        assert nest.num_corrections > 0
    else:
        assert nest.num_corrections == 0


@pytest.mark.parametrize("axonal_delay, dendritic_delay, pre_interval", REPRESENTATIVE_WEIGHTS_CASES)
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
def test_corrected_weights_match_causal_reference_for_post_multiplicity(
    axonal_delay, dendritic_delay, pre_interval, num_threads
):
    """Verify final synapse weights for a target that emits spikes with multiplicity.

    The parrot targets repeat each drive spike with multiplicity 2. The spike history read by ``send()`` and the
    causal reference both count such a spike as two post-synaptic spikes at the same time, so corrections have to
    account for both as well.
    """
    multiplicity = 2
    connections, trains = _simulate(
        axonal_delay, dendritic_delay, pre_interval, num_threads, "parrot_neuron", post_multiplicity=multiplicity
    )

    for target in set(np.atleast_1d(connections.target)):
        _, counts = np.unique(trains[target], return_counts=True)
        assert counts.size > 0
        assert np.all(counts == multiplicity), f"parrot {target} did not repeat its input with multiplicity"

    _assert_weights_match_causal_reference(connections, trains, axonal_delay, dendritic_delay)


@pytest.mark.parametrize("axonal_delay, dendritic_delay, pre_interval", REPRESENTATIVE_WEIGHTS_CASES)
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
def test_corrected_weights_match_causal_reference_for_two_synapse_models(
    axonal_delay, dendritic_delay, pre_interval, num_threads
):
    """Verify final synapse weights if connections of two synapse models target the same neurons.

    Local connection indices are only unique among the connections of one synapse model, so the connections of the
    original model and of its copy share them. Corrections must not mix up their entries.
    """
    copy_model = SYNAPSE_MODEL + "_copy"
    connections, trains = _simulate(
        axonal_delay, dendritic_delay, pre_interval, num_threads, synapse_models=(SYNAPSE_MODEL, copy_model)
    )
    assert set(connections.synapse_model) == {SYNAPSE_MODEL, copy_model}

    _assert_weights_match_causal_reference(connections, trains, axonal_delay, dendritic_delay)


@pytest.mark.parametrize("pre_multiplicity", [1, 2, 3])
def test_sparse_connection_sees_post_spikes_while_another_has_spikes_in_flight(pre_multiplicity):
    """Check both connections when one is silent and the other has several spikes in flight.

    A connection with several spikes in flight is corrected for each of them, but sees the post-synaptic spike only
    once. If the target counted every correction as a read of its spike history, it would prune post-synaptic spikes
    before the silent connection has read them, and that connection would miss their facilitation.
    """
    axonal_delay, dendritic_delay = 3.0, 0.1
    simtime = 200.0
    # Bursts 2 ms apart overlap in the 2.9 ms correction window. Their entries span both shared and distinct slots.
    interval = 0.3 if pre_multiplicity == 1 else 2.0
    dense_drive = np.repeat(np.round(np.arange(1.0, 150.0, interval), 1), pre_multiplicity)
    pre_drive = [np.array([10.0, 140.0]), dense_drive]
    post_drive = np.arange(12.0, 140.0, 5.0)

    nest.ResetKernel()
    nest.set(resolution=RESOLUTION)
    # The parrot target ignores port 1, so its spikes do not depend on the plastic weights.
    post = nest.Create("parrot_neuron", params={"tau_minus": TAU_MINUS})
    post_gen = nest.Create("spike_generator", params={"spike_times": post_drive})
    nest.Connect(post_gen, post, syn_spec={"delay": DRIVE_DELAY})
    pre = nest.Create("parrot_neuron", len(pre_drive))
    pre_gen = nest.Create("spike_generator", len(pre_drive), params=[{"spike_times": t} for t in pre_drive])
    nest.Connect(pre_gen, pre, "one_to_one", syn_spec={"delay": DRIVE_DELAY})
    nest.SetDefaults(SYNAPSE_MODEL, SYNAPSE_PARAMS)
    nest.Connect(
        pre,
        post,
        syn_spec={
            "synapse_model": SYNAPSE_MODEL,
            "weight": INITIAL_WEIGHT,
            "axonal_delay": axonal_delay,
            "dendritic_delay": dendritic_delay,
            "receptor_type": 1,
        },
    )
    recorder = nest.Create("spike_recorder")
    nest.Connect(post, recorder)

    nest.Simulate(simtime)

    if post.local:
        post_spikes = np.sort(recorder.events["times"])
        assert len(post_spikes) == len(post_drive)
        for neuron, drive in zip(pre, pre_drive):
            weight = nest.GetConnections(neuron, post).weight
            expected = _causal_weight(np.round(drive + DRIVE_DELAY, 10), post_spikes, axonal_delay, dendritic_delay)
            assert weight == pytest.approx(
                expected, rel=1e-9
            ), f"synapse from {neuron.global_id} ended at {weight!r}, expected {expected!r}"


@pytest.mark.parametrize(
    "axonal_delay, dendritic_delay, pre_interval",
    [
        (3.0, 0.1, 0.7),  # multi-slice, minimal dendritic delay, non-binary-exact
        (2.0, 0.5, 0.7),  # multiple spikes in flight on one connection
        (1.0, 0.5, 0.7),  # critical window shorter than one min-delay interval
        (1.5, 1.5, 0.7),  # axonal == dendritic: no corrections required
    ],
)
@pytest.mark.parametrize("neuron_model", ["iaf_psc_alpha", "iaf_psc_exp", "iaf_psc_delta"])
def test_delivered_weights_match_causal_reference(axonal_delay, dendritic_delay, pre_interval, neuron_model):
    """Verify that delivered spike weights match the causal reference.

    Compares the target neuron's ``V_m`` trace against a reference neuron
    driven with the exact causal per-spike weights.
    """
    TEST_SIMTIME = 40.0
    PRE_DRIVE = np.round(np.arange(1.0, 30.0, pre_interval), 1)
    POST_DRIVE = np.round(np.arange(2.0, 30.0, 1.5), 1)
    PRE_SPIKES = np.round(PRE_DRIVE + DRIVE_DELAY, 10)

    def connect_plastic(post):
        pre = nest.Create("parrot_neuron")
        pre_gen = nest.Create("spike_generator", params={"spike_times": PRE_DRIVE})
        nest.Connect(pre_gen, pre, syn_spec={"delay": DRIVE_DELAY})
        nest.SetDefaults(SYNAPSE_MODEL, SYNAPSE_PARAMS)
        nest.Connect(
            pre,
            post,
            syn_spec={
                "synapse_model": SYNAPSE_MODEL,
                "weight": INITIAL_WEIGHT,
                "axonal_delay": axonal_delay,
                "dendritic_delay": dendritic_delay,
            },
        )
        return [(pre, PRE_SPIKES, axonal_delay, dendritic_delay, SYNAPSE_MODEL)]

    _assert_vm_matches_causal_reference(
        neuron_model,
        POST_DRIVE,
        TEST_SIMTIME,
        [(PRE_SPIKES, axonal_delay, dendritic_delay)],
        connect_plastic,
    )


@pytest.mark.parametrize(
    "axonal_delay, dendritic_delay, pre_interval",
    [
        (3.0, 0.1, 0.7),  # axonal delay spanning several min-delay intervals
        (1.0, 0.5, 0.7),  # critical window shorter than one min-delay interval
    ],
)
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("neuron_model", ["iaf_psc_alpha", "parrot_neuron"])
def test_weights_do_not_depend_on_run_chunks(axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model):
    """Verify that runs ending within a min-delay interval give the same weights as a single run.

    With a minimum delay of 1 ms, runs of 0.3 ms repeatedly split a slice. Only entries for the completed
    steps should expire at the end of each run.
    """

    def final_weights(run_chunk):
        connections, _ = _simulate(axonal_delay, dendritic_delay, pre_interval, num_threads, neuron_model, run_chunk)
        assert nest.min_delay == pytest.approx(DRIVE_DELAY)
        sources, targets, weights = connections.source, connections.target, connections.weight
        if not isinstance(sources, (list, tuple)):
            sources, targets, weights = [sources], [targets], [weights]
        return dict(zip(zip(sources, targets), weights)), nest.num_corrections

    weights_single, corrections_single = final_weights(run_chunk=None)
    weights_chunked, corrections_chunked = final_weights(run_chunk=0.3)

    assert corrections_single > 0
    assert corrections_chunked == corrections_single
    assert weights_chunked == weights_single


# A frozen parrot_neuron accumulates the spikes it receives and repeats them with multiplicity once it is unfrozen.
@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("neuron_model", SUPPORTED_NEURONS)
def test_frozen_target_matches_causal_reference(num_threads, neuron_model):
    """Verify that correction entries expire while the target is frozen.

    Frozen targets still receive spikes. If expired entries remain in the buffer, the first spike after
    unfreezing can trigger a correction for a time step that has already passed.
    """
    axonal_delay, dendritic_delay = 2.0, 0.5
    connections, trains = _simulate(
        axonal_delay, dendritic_delay, 0.7, num_threads, neuron_model, frozen_until=SIMTIME / 3.0
    )
    assert nest.num_corrections > 0
    _assert_weights_match_causal_reference(connections, trains, axonal_delay, dendritic_delay)


@pytest.mark.parametrize("num_threads", [1, pytest.param(4, marks=pytest.mark.skipif_missing_threads)])
@pytest.mark.parametrize("neuron_model", ["iaf_psc_alpha", "iaf_psc_exp", "iaf_psc_delta"])
def test_random_mixed_network_weights_vm_and_history(num_threads, neuron_model):
    """Verify final weights, delivered V_m, and bounded spike history in a randomized mixed-synapse network.

    Combines randomly timed (non-binary-exact) spike trains with a mix of predominantly axonal, equal, and
    predominantly dendritic ``stdp_pl_synapse_hom_ax_delay`` connections alongside regular ``stdp_pl_synapse_hom``
    connections onto the same target neuron.
    """
    simtime = 300.0
    rng = np.random.default_rng(42)

    # Mix predominantly axonal, equal, predominantly dendritic, and regular STDP connections.
    conn_configs = [
        (SYNAPSE_MODEL, 3.0, 0.1),
        (SYNAPSE_MODEL, float(rng.integers(15, 35)) * RESOLUTION, float(rng.integers(1, 6)) * RESOLUTION),
        (SYNAPSE_MODEL, 1.0, 1.0),
        (SYNAPSE_MODEL, 0.0, 1.2),
        (SYNAPSE_MODEL, 0.4, 1.1),
        ("stdp_pl_synapse_hom", 0.0, 1.4),
    ]
    pre_drives = [np.sort(np.round(rng.integers(10, 2600, size=65) * RESOLUTION, 1)) for _ in conn_configs]
    post_drive = np.sort(np.round(rng.choice(np.arange(15, 2600), size=80, replace=False) * RESOLUTION, 1))
    pre_specs = [
        (np.round(drive + DRIVE_DELAY, 10), round(ax, 10), round(dend, 10))
        for drive, (_, ax, dend) in zip(pre_drives, conn_configs)
    ]

    def connect_plastic(post):
        pre = nest.Create("parrot_neuron", len(conn_configs))
        pre_gen = nest.Create("spike_generator", len(conn_configs), params=[{"spike_times": t} for t in pre_drives])
        nest.Connect(pre_gen, pre, "one_to_one", syn_spec={"delay": DRIVE_DELAY})

        nest.SetDefaults(SYNAPSE_MODEL, SYNAPSE_PARAMS)
        nest.SetDefaults("stdp_pl_synapse_hom", SYNAPSE_PARAMS)

        tracked = []
        for idx, ((syn_model, ax, dend), (pre_spikes, _, _)) in enumerate(zip(conn_configs, pre_specs)):
            if syn_model == SYNAPSE_MODEL:
                syn_spec = {
                    "synapse_model": syn_model,
                    "weight": INITIAL_WEIGHT,
                    "axonal_delay": round(ax, 10),
                    "dendritic_delay": round(dend, 10),
                }
            else:
                syn_spec = {
                    "synapse_model": syn_model,
                    "weight": INITIAL_WEIGHT,
                    "delay": round(dend, 10),
                }
            nest.Connect(pre[idx], post, syn_spec=syn_spec)
            tracked.append((pre[idx], pre_spikes, round(ax, 10), round(dend, 10), syn_model))
        return tracked

    _assert_vm_matches_causal_reference(
        neuron_model,
        post_drive,
        simtime,
        pre_specs,
        connect_plastic,
        num_threads=num_threads,
        check_weights=True,
        check_archiver_bound=True,
    )


@pytest.mark.parametrize(
    "resolution, drive_delay, axonal_delay, dendritic_delay",
    [
        (0.1, 0.1, 1.0, 0.1),  # min_delay == resolution
        (0.1, 0.4, 2.0, 0.3),  # non-default min_delay, non-binary-exact
        (0.2, 0.6, 2.4, 0.2),  # coarser resolution, dendritic_delay == resolution
        (0.25, 2.0, 3.0, 0.5),  # min_delay > 1.0 ms
    ],
)
@pytest.mark.parametrize("neuron_model", ["iaf_psc_alpha", "iaf_psc_delta"])
def test_varying_resolution_and_min_delay(resolution, drive_delay, axonal_delay, dendritic_delay, neuron_model):
    """Verify final weights and delivered V_m across simulation resolutions and min_delay values."""
    simtime = 50.0
    pre_step = round(3 * resolution, 10)
    post_step = round(7 * resolution, 10)
    pre_drive = np.round(np.arange(1.0, 30.0, pre_step), 6)
    post_drive = np.round(np.arange(2.0, 30.0, post_step), 6)
    pre_spikes = np.round(pre_drive + drive_delay, 10)

    def connect_plastic(post):
        pre = nest.Create("parrot_neuron")
        pre_gen = nest.Create("spike_generator", params={"spike_times": pre_drive})
        nest.Connect(pre_gen, pre, syn_spec={"delay": drive_delay})
        nest.SetDefaults(SYNAPSE_MODEL, SYNAPSE_PARAMS)
        nest.Connect(
            pre,
            post,
            syn_spec={
                "synapse_model": SYNAPSE_MODEL,
                "weight": INITIAL_WEIGHT,
                "axonal_delay": axonal_delay,
                "dendritic_delay": dendritic_delay,
            },
        )
        assert nest.min_delay == pytest.approx(drive_delay)
        return [(pre, pre_spikes, axonal_delay, dendritic_delay, SYNAPSE_MODEL)]

    _assert_vm_matches_causal_reference(
        neuron_model,
        post_drive,
        simtime,
        [(pre_spikes, axonal_delay, dendritic_delay)],
        connect_plastic,
        resolution=resolution,
        drive_delay=drive_delay,
        check_weights=True,
    )


def _assert_local_weights_match(w_set, w_dir):
    """Both simulations must place the synapse on the same MPI rank."""
    if w_dir is None:
        assert w_set is None
    else:
        assert w_set == pytest.approx(w_dir, rel=1e-12, abs=1e-12)


def _run_set_status_equivalence(
    init_axonal,
    init_dendritic,
    set_params,
    final_axonal,
    final_dendritic,
    synapse_model=SYNAPSE_MODEL,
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

        if synapse_model == "custom_ax_delay":
            nest.CopyModel(SYNAPSE_MODEL, "custom_ax_delay")

        nest.SetDefaults(synapse_model, SYNAPSE_PARAMS)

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
            "synapse_model": synapse_model,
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
        conn = nest.GetConnections(pre, post)

        vm = mm.events["V_m"] if mm is not None else None
        # Only the target rank owns the connection and counts its corrections.
        assert len(conn) == int(post.local)
        weight = conn.weight if post.local else None
        return weight, vm, np.sort(sr.events["times"]), nest.num_corrections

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
        SYNAPSE_MODEL,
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

    _assert_local_weights_match(w_set, w_dir)
    assert vm_set == pytest.approx(vm_dir, rel=1e-9, abs=1e-9)
    assert sp_set == pytest.approx(sp_dir, rel=1e-12, abs=1e-12)


@pytest.mark.parametrize("neuron_model, rport", [(model, 0) for model in SUPPORTED_NEURONS] + [("parrot_neuron", 1)])
def test_set_status_delay_change_all_supported_neurons(neuron_model, rport):
    """Changing non-predominant to predominant via SetStatus() works for all supported target neuron models."""
    (w_set, vm_set, sp_set, corr_set), (w_dir, vm_dir, sp_dir, corr_dir) = _run_set_status_equivalence(
        0.0,
        1.0,
        {"axonal_delay": 2.0, "dendritic_delay": 0.5},
        2.0,
        0.5,
        neuron_model=neuron_model,
        receptor_type=rport,
    )
    _assert_local_weights_match(w_set, w_dir)
    assert corr_set == corr_dir
    if w_set is not None:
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
    _assert_local_weights_match(w_set, w_dir)
    assert vm_set == pytest.approx(vm_dir, rel=1e-9, abs=1e-9)
    assert corr_set == corr_dir
    if w_set is not None:
        assert corr_set > 0


def test_set_status_resets_t_lastspike():
    """Verify SetStatus() updates t_lastspike_ = -axonal_delay so early post spikes are facilitated when Kplus > 0."""

    def run_early_post(via_set_status):
        nest.ResetKernel()
        nest.resolution = RESOLUTION
        nest.SetDefaults(SYNAPSE_MODEL, SYNAPSE_PARAMS)

        pre = nest.Create("spike_train_injector", params={"spike_times": [5.0]})
        post = nest.Create("iaf_psc_alpha", params={"tau_minus": TAU_MINUS, "t_ref": 0.0})
        post_gen = nest.Create("spike_generator", params={"spike_times": [1.0]})
        nest.Connect(post_gen, post, syn_spec={"weight": DRIVE_WEIGHT, "delay": DRIVE_DELAY})

        syn_spec = {
            "synapse_model": SYNAPSE_MODEL,
            "weight": INITIAL_WEIGHT,
            "Kplus": 1.0,
            "axonal_delay": 0.0 if via_set_status else 3.0,
            "dendritic_delay": 1.0 if via_set_status else 0.5,
        }
        conn = nest.Connect(pre, post, syn_spec=syn_spec, return_synapsecollection=True)
        if via_set_status:
            conn.set({"axonal_delay": 3.0, "dendritic_delay": 0.5})

        nest.Simulate(20.0)
        conn = nest.GetConnections(pre, post)
        assert len(conn) == int(post.local)
        return conn.weight if post.local else None

    w_set = run_early_post(True)
    w_dir = run_early_post(False)
    _assert_local_weights_match(w_set, w_dir)
    # Verify the early post spike at t=2.0 actually facilitated the synapse (t_lastspike_ was reset to -3.0).
    if w_set is not None:
        assert w_set > INITIAL_WEIGHT
