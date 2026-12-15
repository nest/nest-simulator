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
