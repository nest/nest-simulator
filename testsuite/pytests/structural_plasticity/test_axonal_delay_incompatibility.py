# -*- coding: utf-8 -*-
#
# test_axonal_delay_incompatibility.py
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

SP_AXONAL_DELAY_MSG = "Structural plasticity is not compatible with axonal delays!"


@pytest.mark.parametrize("use_simulate", [True, False])
def test_sp_axonal_delay_rejected_in_prepare_and_simulate(use_simulate):
    """
    Test that enabling structural plasticity with predominantly axonal delays raises on all MPI ranks
    and does not leave the kernel in a prepared state.
    """
    nest.ResetKernel()
    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha")
    nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 1.0})
    nest.EnableStructuralPlasticity()

    with pytest.raises(nest.NESTError, match=SP_AXONAL_DELAY_MSG):
        if use_simulate:
            nest.Simulate(1.0)
        else:
            nest.Prepare()

    # The rejected Prepare()/Simulate() must not leave prepared_ set.
    nest.DisableStructuralPlasticity()
    with pytest.raises(nest.NESTError):
        nest.Run(1.0)

    nest.Prepare()
    nest.Run(1.0)
    nest.Cleanup()


def test_sp_enabled_after_prepare_rejected_in_run():
    """
    Test that enabling structural plasticity after Prepare() or between Run() calls is rejected in Run().
    """
    nest.ResetKernel()
    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha")
    nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 1.0})

    nest.Prepare()
    nest.EnableStructuralPlasticity()
    with pytest.raises(nest.NESTError, match=SP_AXONAL_DELAY_MSG):
        nest.Run(1.0)

    nest.DisableStructuralPlasticity()
    nest.Run(1.0)

    nest.EnableStructuralPlasticity()
    with pytest.raises(nest.NESTError, match=SP_AXONAL_DELAY_MSG):
        nest.Run(1.0)

    nest.DisableStructuralPlasticity()
    nest.Run(1.0)
    nest.Cleanup()


def test_sp_allowed_with_zero_axonal_delay():
    """
    Test that structural plasticity is allowed when axonal_delay is 0.0 (not predominantly axonal).
    """
    nest.ResetKernel()
    nest.SetKernelStatus({"min_delay": 1.0, "max_delay": 2.0})

    neuron = nest.Create("iaf_psc_alpha")
    nest.Connect(neuron, neuron, syn_spec={"synapse_model": "stdp_pl_synapse_hom_ax_delay", "axonal_delay": 0.0})
    nest.EnableStructuralPlasticity()

    nest.Simulate(1.0)
