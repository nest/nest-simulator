# -*- coding: utf-8 -*-
#
# test_axonal_delay_set_status_mpi.py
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

from math import exp

import nest
import pytest


def test_set_status_axonal_delay_after_get_connections_mpi():
    """
    Verify that changing delays via SetStatus() after GetConnections() on only one MPI rank synchronizes delay extrema
    and axonal-delay corrections across ranks without deadlocking or diverging.
    """
    nest.ResetKernel()
    assert nest.num_processes == 2
    nest.resolution = 0.1

    syn_params = {"lambda": 0.1, "alpha": 0.1, "mu": 0.4, "tau_plus": 20.0}
    tau_minus = 33.7
    initial_weight = 0.5

    nest.SetDefaults("stdp_pl_synapse_hom_ax_delay", syn_params)

    pre = nest.Create("spike_train_injector", params={"spike_times": [2.0, 5.0]})
    post = nest.Create("iaf_psc_alpha", params={"tau_minus": tau_minus, "t_ref": 0.0})
    post_gen = nest.Create("spike_generator", params={"spike_times": [2.0]})
    nest.Connect(post_gen, post, syn_spec={"weight": 3000.0, "delay": 1.0})

    sr = nest.Create("spike_recorder")
    nest.Connect(post, sr)

    # Post has 1 neuron, so this connection exists on only one MPI rank.
    nest.Connect(
        pre,
        post,
        syn_spec={
            "synapse_model": "stdp_pl_synapse_hom_ax_delay",
            "weight": initial_weight,
            "Kplus": 1.0,
            "axonal_delay": 0.0,
            "dendritic_delay": 1.0,
        },
    )

    # GetConnections() communicates initial delay extrema; conns.set() then modifies max_delay on only one rank.
    # Querying conns.get() before Simulate() also verifies that rank-local GetKernelStatus() does not deadlock.
    conns = nest.GetConnections(pre, post)
    conns.set({"axonal_delay": 3.0, "dendritic_delay": 1.0})
    if len(conns) == 1:
        assert conns.get("axonal_delay") == 3.0

    nest.Simulate(20.0)

    assert nest.max_delay == 4.0

    # Compare local rank weight against causal reference when the connection resides on this rank.
    if len(conns) == 1:
        post_spikes = sorted(sr.events["times"])
        assert len(post_spikes) >= 1

        def facilitate(w, kplus):
            return w + syn_params["lambda"] * pow(w, syn_params["mu"]) * kplus

        def depress(w, kminus):
            new_w = w - syn_params["alpha"] * syn_params["lambda"] * w * kminus
            return new_w if new_w > 0.0 else 0.0

        w = initial_weight
        kplus = 1.0
        t_last = -3.0
        for t_pre in [2.0, 5.0]:
            t_arr = t_pre + 3.0 - 1.0
            for t_post in post_spikes:
                if t_last + 3.0 - 1.0 + 1e-6 < t_post <= t_arr + 1e-6:
                    minus_dt = t_last + 3.0 - (t_post + 1.0)
                    w = facilitate(w, kplus * exp(minus_dt / syn_params["tau_plus"]))
            kminus = sum(exp((t_post - t_arr) / tau_minus) for t_post in post_spikes if t_arr - t_post > 1e-6)
            w = depress(w, kminus)
            kplus = kplus * exp((t_last - t_pre) / syn_params["tau_plus"]) + 1.0
            t_last = t_pre

        assert conns.get("weight") == pytest.approx(w, rel=1e-12, abs=1e-12)
