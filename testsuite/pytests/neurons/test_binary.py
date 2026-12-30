# -*- coding: utf-8 -*-
#
# test_binary.py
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
import numpy as np
import pytest

"""Test of binary neuron models.

Test basic communication patterns employed by binary neurons"""


@pytest.mark.parametrize("neuron_model", ["ginzburg_neuron", "mcculloch_pitts_neuron", "erfc_neuron"])
def test_binary(neuron_model):
    r"""Test, whether the communication mechanism for binary neurons works. Two spikes indicate an up-transition,
    a single spike indicate a down transition."""

    h = 0.1  # resolution [ms]

    nest.ResetKernel()
    nest.resolution = h

    print(f'Testing model "{neuron_model}"')

    # check, if double spikes are correctly interpreted as up transition and single spikes are interpreted as
    # down transition

    # expected read out at target neuron
    expected = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0]

    nrn = nest.Create(neuron_model)
    sg = nest.Create("spike_generator")
    sg.spike_times = [10.0, 10.0, 15.0]
    nest.Connect(sg, nrn)
    multi = nest.Create("multimeter", params={"record_from": ["h"]})
    nest.Connect(multi, nrn)

    nest.Simulate(20.0)

    h_recorded = multi.events["h"]
    np.testing.assert_allclose(expected, h_recorded)


@pytest.mark.parametrize("neuron_model", ["ginzburg_neuron", "mcculloch_pitts_neuron", "erfc_neuron"])
def test_binary_neuron_state_change(neuron_model):
    r"""check, if binary_neuron correctly transmits its state change"""

    h = 0.1  # resolution [ms]

    nest.ResetKernel()
    nest.SetKernelStatus({"resolution": h})

    nrn1 = nest.Create(neuron_model)
    sr = nest.Create("spike_recorder")

    # set threshold so that neuron makes transition to 1
    nrn1.theta = -10.0
    nrn1.tau_m = 1.0

    nest.Connect(nrn1, sr)

    nest.Simulate(100.0)

    # should have two events
    assert len(sr.events["senders"]) == 2

    # both events should be at same time point
    assert len(np.unique(sr.events["times"])) == 1

    assert len(sr.events["senders"]) == 2

    # set threshold so that neuron makes transition to 0
    nrn1.theta = 10.0

    nest.Simulate(100.0)

    # should have one more event now
    assert len(sr.events["senders"]) == 3


def test_connecting_binary():
    binary = nest.Create("mcculloch_pitts_neuron")
    spiking = nest.Create("iaf_psc_alpha")
    sg = nest.Create("spike_generator")
    sr = nest.Create("spike_recorder")

    # check if connecting a binary to a spiking neuron throws exception
    with pytest.raises(nest.NESTError):
        nest.Connect(binary, spiking)

    # check if connecting a spiking neuron to a binary throws exception
    with pytest.raises(nest.NESTError):
        nest.Connect(spiking, binary)

    # check if connecting a binary or a spiking neuron to general device works
    nest.Connect(sg, spiking)
    nest.Connect(sg, binary)
    nest.Connect(spiking, sr)
    nest.Connect(binary, sr)


def test_keep_source_table():
    r"""Check if simulating with two connected binary neurons when keep_source_table is set to false throws
    exception"""
    nest.ResetKernel()
    nest.SetKernelStatus({"keep_source_table": False})
    ginzburg = nest.Create("ginzburg_neuron")
    mcculloch = nest.Create("mcculloch_pitts_neuron")

    nest.Connect(ginzburg, mcculloch)

    with pytest.raises(nest.NESTError):
        nest.Simulate(100.0)


@pytest.mark.parametrize("synapse_model, direct", [("static_synapse", False), ("static_synapse_hpc", True)])
@pytest.mark.parametrize("compressed_spikes", [True, False])
def test_binary_signal(compressed_spikes, synapse_model, direct):
    """
    Confirm that state transition signalling between binary neurons works.

    Binary neurons send a single spike to signal state transition in one direction
    and a spike with multiplicity two to signal the opposite transition. Multiplicity
    is unrolled into two spikes for delivery, at the latest for MPI transmission.
    Binary neurons thus detect a multiplicity-two spike as two spikes from the same
    sender in the same time step. This requires correct sender information, and this
    test confirms that correct sender information is present.

    Ten ginzburg_neuron senders draw state 0 or 1 at each update (g = 0.5); four ginzburg_neuron receivers never
    update their state (tau_m = 1e6 ms). A sender signals 0->1 by two spikes in one step and 1->0 by one spike.
    The input h of each receiver must equal w times the number of senders in state 1 one delay earlier:

        h(t) = w * sum_i s_i(t - d) at every recorded step.

    The test can detect wrong sender information only in steps in which several senders make a transition; ten
    senders make such steps frequent. With four receivers, a sender has several connections in one
    Connector::send() call; all of them must see the sender. The test runs with compressed and uncompressed spike
    delivery, which reach Connector::send() on different paths. With static_synapse_hpc and direct spike delivery,
    Connector::send() hands the binary receivers, which take no direct input, to Connection::send(); this path
    needs the sender information as well.

    Testing with one binary model suffices since we check the general signalling mechanism, which is the same
    for all binary models.
    """

    model = "ginzburg_neuron"
    nest.ResetKernel()
    nest.set(use_compressed_spikes=compressed_spikes, direct_spike_delivery=direct, rng_seed=1)
    w, d, t_sim = 1.0, 1.0, 50.0

    senders = nest.Create(model, 10, {"c_1": 0.0, "c_2": 1.0, "c_3": 0.0, "tau_m": 1.0})
    receivers = nest.Create(model, 4, {"c_1": 0.0, "c_2": 0.0, "c_3": 0.0, "tau_m": 1e6})
    nest.Connect(senders, receivers, syn_spec={"synapse_model": synapse_model, "weight": w, "delay": d})

    sr = nest.Create("spike_recorder")
    nest.Connect(senders, sr)
    mm = nest.Create("multimeter", {"record_from": ["h"], "interval": nest.resolution})
    nest.Connect(mm, receivers)

    nest.Simulate(t_sim)

    def to_steps(t):
        """Convert times in ms to integer simulation steps, so that times compare exactly."""
        return np.round(np.asarray(t) / nest.resolution).astype(int)

    num_steps, delay_steps = to_steps(t_sim) + 1, to_steps(d)

    # states[i, k]: state of sender i after its last transition in step k or earlier (0 before the first one).
    # Each step with spikes of a sender is one transition: two spikes mean 0->1, one spike means 1->0.
    spike_steps, spike_senders = to_steps(sr.events["times"]), sr.events["senders"]
    states = np.zeros((len(senders), num_steps), dtype=int)
    transitions_per_step = np.zeros(num_steps, dtype=int)
    for i, sender in enumerate(senders.tolist()):
        steps, spikes_in_step = np.unique(spike_steps[spike_senders == sender], return_counts=True)
        for step, n in zip(steps, spikes_in_step):
            states[i, step:] = 1 if n == 2 else 0
        transitions_per_step[steps] += 1

    # The test probes the sender information only if several senders make a transition in the same step.
    assert transitions_per_step.max() >= 2

    # Each receiver sees in step k the sum of the sender states in step k - delay_steps.
    recorded_steps = to_steps(mm.events["times"])
    active_senders = states.sum(axis=0)
    expected = np.where(
        recorded_steps >= delay_steps, w * active_senders[np.maximum(recorded_steps - delay_steps, 0)], 0.0
    )
    np.testing.assert_array_equal(mm.events["h"], expected)
