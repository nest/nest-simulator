# -*- coding: utf-8 -*-
#
# test_kernel_status_local_mpi.py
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


def test_local_queries_without_collective_deadlock():
    """Verify rank-local single/multi/local_only queries do not deadlock before collective delay sync."""
    nest.ResetKernel()
    assert nest.NumProcesses() == 4

    nrns = nest.Create("iaf_psc_alpha", 4)
    for i in range(4):
        nest.Connect(nrns[i], nrns[i], syn_spec={"delay": 1.0 + (i + 1) * 0.5})

    if nest.Rank() == 0:
        local_indices = [i for i in range(4) if nrns[i].local]
        assert len(local_indices) == 1
        expected_local_delay = 1.0 + (local_indices[0] + 1) * 0.5

        # Non-delay single/multi-key and KernelAttribute queries on rank 0 only
        assert nest.GetKernelStatus("num_connections") == 1
        assert nest.num_connections == 1
        assert nest.GetKernelStatus(["resolution", "network_size"]) == (0.1, 4)

        # local_only=True delay queries on rank 0 only must not trigger MPI communication
        assert nest.GetKernelStatus("min_delay", local_only=True) == expected_local_delay
        local_full = nest.GetKernelStatus(local_only=True)
        assert local_full["min_delay"] == expected_local_delay
        assert local_full["max_delay"] == expected_local_delay

    # Collective queries across all ranks must synchronize global extrema cleanly afterwards
    assert nest.GetKernelStatus("min_delay") == 1.5
    assert nest.GetKernelStatus("max_delay") == 3.0

    # Rank-local queries reuse synchronized bounds without triggering another collective.
    if nest.Rank() == 0:
        assert nest.GetKernelStatus(["min_delay", "max_delay"], local_only=True) == (1.5, 3.0)

    assert nest.GetKernelStatus(["min_delay", "max_delay"]) == (1.5, 3.0)
