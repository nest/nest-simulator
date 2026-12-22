# -*- coding: utf-8 -*-
#
# test_axonal_delay_user_interface.py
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

import nest
import pytest


def _apply_delay_spec(synapse_model, via, delay_spec):
    """Apply delay_spec via Connect, SetStatus, or SetDefaults and return the resulting status/defaults dict."""
    if via == "Connect":
        neuron = nest.Create("iaf_psc_alpha")
        conn = nest.Connect(
            neuron,
            neuron,
            syn_spec={"synapse_model": synapse_model} | delay_spec,
            return_synapsecollection=True,
        )
        return nest.GetStatus(conn)[0]
    if via == "SetStatus":
        neuron = nest.Create("iaf_psc_alpha")
        conn = nest.Connect(neuron, neuron, syn_spec={"synapse_model": synapse_model}, return_synapsecollection=True)
        nest.SetStatus(conn, delay_spec)
        return nest.GetStatus(conn)[0]
    if via == "SetDefaults":
        nest.SetDefaults(synapse_model, delay_spec)
        return nest.GetDefaults(synapse_model)
    raise ValueError(f"Unknown API mode: {via}")


@pytest.mark.parametrize("via", ["Connect", "SetStatus", "SetDefaults"])
def test_total_delay_user_interface(via):
    """Total-delay synapses accept ``delay`` and reject ``axonal_delay`` / ``dendritic_delay``."""
    nest.ResetKernel()
    status = _apply_delay_spec("stdp_pl_synapse_hom", via, {"delay": 1.0})
    assert status["delay"] == 1.0

    for bad_key in ("axonal_delay", "dendritic_delay"):
        nest.ResetKernel()
        with pytest.raises(nest.NESTError):
            _apply_delay_spec("stdp_pl_synapse_hom", via, {bad_key: 1.0})


@pytest.mark.parametrize("via", ["Connect", "SetStatus", "SetDefaults"])
@pytest.mark.parametrize(
    "ax_delay, dend_delay, expected_ax, expected_dend",
    [
        (1.0, 0.1, 1.0, 0.1),
        (0.0, 1.0, 0.0, 1.0),
        (1.0, 1.0, 1.0, 1.0),
        (1.0, None, 1.0, 1.0),
        (None, 0.5, 0.0, 0.5),
    ],
)
def test_split_delay_user_interface_success(via, ax_delay, dend_delay, expected_ax, expected_dend):
    """Split-delay synapses accept ``axonal_delay`` and ``dendritic_delay`` individually or together."""
    nest.ResetKernel()
    delay_spec = {}
    if ax_delay is not None:
        delay_spec["axonal_delay"] = ax_delay
    if dend_delay is not None:
        delay_spec["dendritic_delay"] = dend_delay

    status = _apply_delay_spec("stdp_pl_synapse_hom_ax_delay", via, delay_spec)
    assert status["axonal_delay"] == expected_ax
    assert status["dendritic_delay"] == expected_dend


@pytest.mark.parametrize("via", ["Connect", "SetStatus", "SetDefaults"])
def test_split_delay_user_interface_total_delay_failure(via):
    """Setting ``delay`` on split-delay synapses raises because the split is ambiguous."""
    nest.ResetKernel()
    with pytest.raises(nest.NESTError):
        _apply_delay_spec("stdp_pl_synapse_hom_ax_delay", via, {"delay": 1.0})


@pytest.mark.parametrize("via", ["Connect", "SetStatus", "SetDefaults"])
@pytest.mark.parametrize("dend_delay, ax_delay", [(0.0, 0.0), (0.0, 1.0), (0.04, 1.0)])
def test_split_delay_user_interface_invalid_dendritic_delay_failure(via, dend_delay, ax_delay):
    """Setting ``dendritic_delay < resolution`` is rejected."""
    nest.ResetKernel()
    with pytest.raises(nest.NESTError):
        _apply_delay_spec(
            "stdp_pl_synapse_hom_ax_delay",
            via,
            {"dendritic_delay": dend_delay, "axonal_delay": ax_delay},
        )


def test_split_delay_set_status_unsupported_target_rejected():
    """
    Changing delays on an unsupported target to predominantly axonal must fail without mutating connection or
    kernel delay bounds.
    """
    nest.ResetKernel()

    pre = nest.Create("iaf_psc_alpha")
    post = nest.Create("izhikevich")

    conn = nest.Connect(
        pre,
        post,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "dendritic_delay": 1.0,
            "axonal_delay": 0.0,
            "weight": 1.0,
        },
        return_synapsecollection=True,
    )
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 2.0, "weight": 99.0})

    status = nest.GetStatus(conn)[0]
    assert status["axonal_delay"] == 0.0
    assert status["dendritic_delay"] == 1.0
    assert status["weight"] == 1.0
    assert nest.max_delay == 1.0


def test_split_delay_set_status_exception_safety():
    """
    Failed SetStatus calls must leave connection properties and DelayChecker extrema unmodified.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")
    conn = nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "dendritic_delay": 1.0,
            "axonal_delay": 0.5,
            "weight": 2.5,
        },
        return_synapsecollection=True,
    )

    with pytest.raises(nest.NESTErrors.TypeMismatch):
        nest.SetStatus(conn, {"axonal_delay": 5.0, "weight": "bad"})

    status = nest.GetStatus(conn)[0]
    assert status["axonal_delay"] == 0.5
    assert status["dendritic_delay"] == 1.0
    assert status["weight"] == 2.5
    assert nest.max_delay == 1.5

    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"dendritic_delay": 0.0, "axonal_delay": 0.0})

    status = nest.GetStatus(conn)[0]
    assert status["axonal_delay"] == 0.5
    assert status["dendritic_delay"] == 1.0


@pytest.mark.parametrize(
    "bad_params",
    [
        {"dendritic_delay": float("nan")},
        {"axonal_delay": float("nan")},
        {"dendritic_delay": float("inf")},
        {"axonal_delay": float("inf")},
        {"dendritic_delay": 1e300},
        {"axonal_delay": 1e300},
        {"dendritic_delay": 2000.0},
        {"axonal_delay": 27000.0},
    ],
)
def test_split_delay_set_status_nonfinite_and_overflow_rejected(bad_params):
    """
    Non-finite and bitfield-overflowing delays must be rejected cleanly without altering existing delays.
    """
    nest.ResetKernel()
    nest.resolution = 0.1

    neuron = nest.Create("iaf_psc_alpha")
    conn = nest.Connect(
        neuron,
        neuron,
        syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "dendritic_delay": 1.0, "axonal_delay": 0.5},
        return_synapsecollection=True,
    )

    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, bad_params)

    status = nest.GetStatus(conn)[0]
    assert status["dendritic_delay"] == 1.0
    assert status["axonal_delay"] == 0.5
    assert nest.max_delay == 1.5


def test_split_delay_set_status_subresolution_rounding():
    """
    Sub-resolution axonal delays round to steps before checking predominant-delay target compatibility.
    """
    nest.ResetKernel()
    nest.resolution = 0.1

    pre = nest.Create("iaf_psc_alpha")
    post = nest.Create("izhikevich")
    conn = nest.Connect(
        pre,
        post,
        syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "dendritic_delay": 0.1, "axonal_delay": 0.0},
        return_synapsecollection=True,
    )

    nest.SetStatus(conn, {"axonal_delay": 0.04})
    assert nest.GetStatus(conn)[0]["axonal_delay"] == 0.0

    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 0.05})
    assert nest.GetStatus(conn)[0]["axonal_delay"] == 0.0


@pytest.mark.parametrize("init_ax, init_dend", [(0.0, 1.0), (1.5, 0.5)])
def test_split_delay_set_status_rejected_after_simulate(init_ax, init_dend):
    """
    Changing dendritic or axonal delays on existing connections after Simulate() must be rejected, while updating
    non-delay properties and SetDefaults() remain allowed.
    """
    nest.ResetKernel()
    nest.SetKernelStatus({"min_delay": 0.5, "max_delay": 3.0})

    neuron = nest.Create("iaf_psc_alpha")
    nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "axonal_delay": init_ax,
            "dendritic_delay": init_dend,
        },
    )

    nest.Simulate(1.0)
    conn = nest.GetConnections(neuron, neuron)

    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"dendritic_delay": 1.0})

    assert nest.GetStatus(conn)[0]["axonal_delay"] == init_ax
    assert nest.GetStatus(conn)[0]["dendritic_delay"] == init_dend

    nest.SetStatus(conn, {"weight": 3.0})
    assert nest.GetStatus(conn)[0]["weight"] == 3.0
    nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", {"axonal_delay": 2.0})
    assert nest.GetDefaults("stdp_pl_synapse_hom_ax_delay")["axonal_delay"] == 2.0


def test_split_delay_set_status_prepare_cleanup_lifecycle():
    """
    Delay changes must be rejected once Prepare() has been called, both while prepared and after Cleanup()
    even if Simulate()/Run() has not been called, while non-delay updates remain allowed.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")
    nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "dendritic_delay": 3.0,
            "axonal_delay": 0.0,
            "weight": 1.0,
        },
    )

    nest.Prepare()
    conn = nest.GetConnections(neuron, neuron)
    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"dendritic_delay": 2.0})
    nest.Cleanup()

    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError, match="cannot be changed after Prepare"):
        nest.SetStatus(conn, {"dendritic_delay": 1.0})

    status = nest.GetStatus(conn)[0]
    assert status["dendritic_delay"] == 3.0
    assert status["axonal_delay"] == 0.0

    nest.SetStatus(conn, {"weight": 2.5})
    assert nest.GetStatus(conn)[0]["weight"] == 2.5
    nest.Simulate(10.0)


def test_split_delay_spike_generator_rejected():
    """
    spike_generator sends DSSpikeEvent and cannot connect with stdp_pl_synapse_hom_ax_delay.
    """
    nest.ResetKernel()

    gen = nest.Create("spike_generator", params={"spike_times": [1.0]})
    post = nest.Create("iaf_psc_alpha")

    with pytest.raises(nest.NESTError):
        nest.Connect(
            gen,
            post,
            syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "dendritic_delay": 1.0, "axonal_delay": 0.0},
        )
