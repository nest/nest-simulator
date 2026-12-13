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


def test_total_delay_user_interface_connect_success():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay in the Connect call.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom", "delay": 1.0}, return_synapsecollection=True
    )
    assert nest.GetStatus(conn)[0]["delay"] == 1.0


def test_total_delay_user_interface_set_status_success():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay when using SetStatus.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom"}, return_synapsecollection=True
    )
    nest.SetStatus(conn, {"delay": 1.0})
    assert nest.GetStatus(conn)[0]["delay"] == 1.0


def test_total_delay_user_interface_set_defaults_success():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay when using SetDefaults.
    """
    nest.ResetKernel()

    nest.SetDefaults("stdp_pl_synapse_hom", {"delay": 1.0})
    assert nest.GetDefaults("stdp_pl_synapse_hom")["delay"] == 1.0


@pytest.mark.parametrize("ax_delay, dend_delay", [[1.0, 0.0], [0.0, 1.0], [1.0, 1.0]])
def test_split_delay_user_interface_connect_success(ax_delay, dend_delay):
    """
    Make sure that one can only set the axonal or dendritic delay for synapses which support split axonal and dendritic
    delays and setting the total transmission delay via the "delay" parameter name must fail because of ambiguity.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "axonal_delay": ax_delay,
            "dendritic_delay": dend_delay,
        },
        return_synapsecollection=True,
    )
    assert nest.GetStatus(conn)[0]["axonal_delay"] == ax_delay
    assert nest.GetStatus(conn)[0]["dendritic_delay"] == dend_delay


@pytest.mark.parametrize("ax_delay, dend_delay", [[1.0, 0.0], [0.0, 1.0], [1.0, 1.0]])
def test_split_delay_user_interface_set_status_success(ax_delay, dend_delay):
    """
    Make sure that one can only set the axonal or dendritic delay for synapses which support split axonal and dendritic
    delays and setting the total transmission delay via the "delay" parameter name must fail because of ambiguity.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay"}, return_synapsecollection=True
    )
    nest.SetStatus(conn, {"axonal_delay": ax_delay, "dendritic_delay": dend_delay})
    assert nest.GetStatus(conn)[0]["axonal_delay"] == ax_delay
    assert nest.GetStatus(conn)[0]["dendritic_delay"] == dend_delay


@pytest.mark.parametrize("ax_delay, dend_delay", [[1.0, 0.0], [0.0, 1.0], [1.0, 1.0]])
def test_split_delay_user_interface_set_defaults_success(ax_delay, dend_delay):
    """
    Make sure that one can set the axonal or dendritic delay for synapses which support split axonal and dendritic
    delays and setting the total transmission delay via the "delay" parameter name must fail because of ambiguity.
    """
    nest.ResetKernel()

    nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", {"axonal_delay": ax_delay, "dendritic_delay": dend_delay})
    assert nest.GetDefaults("stdp_pl_synapse_hom_ax_delay")["axonal_delay"] == ax_delay
    assert nest.GetDefaults("stdp_pl_synapse_hom_ax_delay")["dendritic_delay"] == dend_delay


def test_total_delay_user_interface_connect_failure():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay in the Connect call.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    with pytest.raises(nest.NESTError):
        nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom", "axonal_delay": 1.0})
    with pytest.raises(nest.NESTError):
        nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom", "dendritic_delay": 1.0})


def test_total_delay_user_interface_set_status_failure():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay when using SetStatus.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom"}, return_synapsecollection=True
    )
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"dendritic_delay": 1.0})
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 1.0})


def test_total_delay_user_interface_set_defaults_failure():
    """
    Make sure that one can only set the total delay and not just the axonal or dendritic delay for synapses which only
    support a total transmission delay when using SetDefaults.
    """
    nest.ResetKernel()

    with pytest.raises(nest.NESTError):
        nest.SetDefaults("stdp_pl_synapse_hom", {"axonal_delay": 1.0})
    with pytest.raises(nest.NESTError):
        nest.SetDefaults("stdp_pl_synapse_hom", {"dendritic_delay": 1.0})


def test_split_delay_user_interface_connect_failure():
    """
    Make sure that setting the total transmission delay via the "delay" parameter name in Connect fails because of
    ambiguity.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    with pytest.raises(nest.NESTError):
        nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "delay": 1.0})


def test_split_delay_user_interface_set_status_failure():
    """
    Make sure that setting the total transmission delay via the "delay" parameter name in SetStatus fails because of
    ambiguity.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay"}, return_synapsecollection=True
    )
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"delay": 1.0})


def test_split_delay_user_interface_set_defaults_failure():
    """
    Make sure that setting the total transmission delay via the "delay" parameter name in SetDefaults fails because of
    ambiguity.
    """
    nest.ResetKernel()

    with pytest.raises(nest.NESTError):
        nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", {"delay": 1.0})


def test_split_delay_user_interface_connect_zero_delay_failure():
    """
    Make sure that either the dendritic or axonal delay is non-zero.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    with pytest.raises(nest.NESTError):
        nest.Connect(
            neuron,
            neuron,
            syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "dendritic_delay": 0.0, "axonal_delay": 0.0},
        )


def test_split_delay_user_interface_set_status_zero_delay_failure():
    """
    Make sure that either the dendritic or axonal delay is non-zero.
    """
    nest.ResetKernel()

    neuron = nest.Create("iaf_psc_alpha")

    conn = nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay"}, return_synapsecollection=True
    )
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"dendritic_delay": 0.0, "axonal_delay": 0.0})


def test_split_delay_user_interface_set_defaults_zero_delay_failure():
    """
    Make sure that either the dendritic or axonal delay is non-zero.
    """
    nest.ResetKernel()

    with pytest.raises(nest.NESTError):
        nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", {"dendritic_delay": 0.0, "axonal_delay": 0.0})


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

    with pytest.raises(Exception):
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
    conn = nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "axonal_delay": init_ax,
            "dendritic_delay": init_dend,
        },
        return_synapsecollection=True,
    )

    nest.Simulate(1.0)

    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError):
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
    conn = nest.Connect(
        neuron,
        neuron,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "dendritic_delay": 3.0,
            "axonal_delay": 0.0,
            "weight": 1.0,
        },
        return_synapsecollection=True,
    )

    nest.Prepare()
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"dendritic_delay": 2.0})
    nest.Cleanup()

    with pytest.raises(nest.NESTError):
        nest.SetStatus(conn, {"axonal_delay": 2.0})
    with pytest.raises(nest.NESTError):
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
