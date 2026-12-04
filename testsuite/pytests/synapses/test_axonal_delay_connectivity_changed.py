# -*- coding: utf-8 -*-
#
# test_axonal_delay_connectivity_changed.py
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


@pytest.mark.parametrize("ax_del_conn1, ax_del_conn2", [[0.0, 0.0], [1.0, 0.0], [0.0, 1.0], [1.0, 1.0]])
def test_axonal_delay_connectivity_changed(ax_del_conn1, ax_del_conn2):
    """
    Test that changing connectivity during simulation throws an exception when using axonal delays.
    """
    nest.ResetKernel()

    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha")

    nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": ax_del_conn1}
    )

    nest.Simulate(nest.resolution)

    nest.Connect(
        neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": ax_del_conn2}
    )

    if ax_del_conn1 > 0.0 or ax_del_conn2 > 0.0:
        with pytest.raises(nest.NESTError, match="Connections have changed during simulation"):
            nest.Simulate(nest.resolution)
    else:
        nest.Simulate(nest.resolution)


@pytest.mark.parametrize("axonal_delay", [0.0, 1.0])
@pytest.mark.parametrize("change", ["connect", "disconnect"])
def test_axonal_delay_connectivity_changed_between_run_calls(change, axonal_delay):
    """
    Test connectivity changes between Run() calls with axonal delays.
    """
    nest.ResetKernel()

    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha", 2)

    syn_spec = {"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": axonal_delay}
    nest.Connect(neuron[0], neuron[1], syn_spec=syn_spec)

    with nest.RunManager():
        nest.Run(1.0)

        if change == "connect":
            nest.Connect(neuron[1], neuron[0], syn_spec=syn_spec)
        else:
            conns = nest.GetConnections()
            if conns:
                conns.disconnect()

        if axonal_delay > 0.0:
            with pytest.raises(nest.NESTError, match="Connections have changed during simulation"):
                nest.Run(1.0)
        else:
            nest.Run(1.0)


@pytest.mark.parametrize("change", ["connect", "disconnect"])
def test_axonal_delay_connectivity_changed_after_prepare(change):
    """
    Test that connectivity changes after Prepare() raise on the first Run().
    """
    nest.ResetKernel()

    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha", 2)

    syn_spec = {"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 1.0}
    if change == "disconnect":
        nest.Connect(neuron[0], neuron[1], syn_spec=syn_spec)

    with nest.RunManager():
        if change == "connect":
            nest.Connect(neuron[0], neuron[1], syn_spec=syn_spec)
        else:
            conns = nest.GetConnections()
            if conns:
                conns.disconnect()

        with pytest.raises(nest.NESTError, match="Connections have changed during simulation"):
            nest.Run(nest.resolution)


def test_axonal_delay_connect_after_empty_run_and_cleanup():
    """
    Test that Connect() works after Prepare(), Run(0.0), and Cleanup().
    """
    nest.ResetKernel()

    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha", 2)

    with nest.RunManager():
        nest.Run(0.0)

    syn_spec = {"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 1.0}
    nest.Connect(neuron[0], neuron[1], syn_spec=syn_spec)
    nest.Simulate(1.0)
