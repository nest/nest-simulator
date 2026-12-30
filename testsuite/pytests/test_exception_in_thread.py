# -*- coding: utf-8 -*-
#
# test_exception_in_thread.py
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
Test that an exception raised by a node on one of several threads ends the simulation with this exception.

If the thread left the simulation loop alone, the other threads would wait for it at the next barrier forever. The
simulations therefore run in a process of their own with a time limit.
"""

import subprocess
import sys

import pytest

# Every script simulates once without an error, so that the exception does not arise in the first simulation cycle.
UPDATE = """
neurons = nest.Create("aeif_cond_exp", 8)
nest.Simulate(10.0)
# These parameters let the numerical solver of one neuron diverge.
neurons[{node}].set(V_peak=0.0, Delta_T=0.5, g_L=1e-3, C_m=1e-3, I_e=1e9)
"""

DELIVERY = """
astrocytes = nest.Create("astrocyte_lr_1994", 8)
# Astrocytes do not accept spikes with negative weight. The spike arrives in the second simulation.
generator = nest.Create("spike_generator", params={{"spike_times": [15.0]}})
parrot = nest.Create("parrot_neuron")
nest.Connect(generator, parrot)
nest.Connect(parrot, astrocytes[{node}], syn_spec={{"weight": -1.0}})
nest.Simulate(10.0)
"""

SCRIPT = """
import nest

nest.local_num_threads = {threads}
{build}
try:
    nest.Simulate(10.0)
except nest.NESTErrors.{error}:
    nest.ResetKernel()
    nest.local_num_threads = {threads}
    nest.Create("aeif_cond_exp", 8)
    nest.Simulate(10.0)
    print("exception raised and simulation completed after reset")
"""


@pytest.mark.skipif_missing_gsl
@pytest.mark.skipif_missing_threads
@pytest.mark.parametrize("build, error", [(UPDATE, "NumericalInstability"), (DELIVERY, "KernelException")])
@pytest.mark.parametrize("threads, node", [(1, 0), (2, 0), (2, 1), (4, 1)])
def test_exception_on_one_thread(build, error, threads, node):
    """
    The exception reaches the user from any thread. With two threads, node 0 is on thread 1, node 1 on thread 0.
    """

    script = SCRIPT.format(threads=threads, build=build.format(node=node), error=error)
    try:
        result = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True, timeout=60, check=False)
    except subprocess.TimeoutExpired:
        pytest.fail("The simulation hangs after an exception in one thread.")
    assert "exception raised and simulation completed after reset" in result.stdout, result.stderr
