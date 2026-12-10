# -*- coding: utf-8 -*-
#
# infection_neurons.py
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
Susceptible (S), Infected (I), Recovered (R) models of the spread of disease
-----------------------------------------------------------------------------

This script simulates a number of all-to-all connected neurons, once for each
of the three infection models ``sir_neuron``, ``sirs_neuron`` and
``sis_neuron``. One neuron is infected at the beginning of the simulation, all
other neurons are susceptible. The models differ in what happens after the
infection:

* ``sir_neuron``: infected neurons recover and stay recovered.
* ``sirs_neuron``: recovered neurons can become susceptible again.
* ``sis_neuron``: infected neurons become susceptible again; there is no
  recovered state.
"""

import matplotlib.pyplot as plt
import nest
import numpy as np

###############################################################################
# The function below simulates one population and counts, at every recorded
# time step, how many neurons are in each state.


def simulate_infection(neuron_model, params, num_neurons=100, simulated_time=1000.0):
    """Simulate an all-to-all connected population of infection neurons.

    Parameters
    ----------
    neuron_model : str
        One of ``"sir_neuron"``, ``"sirs_neuron"`` or ``"sis_neuron"``.
    params : dict
        Model parameters, e.g. ``{"beta": 0.01, "mu": 0.1}``.
    num_neurons : int
        Size of the population.
    simulated_time : float
        Simulation time in ms.

    Returns
    -------
    times : numpy.ndarray
        Recording times in ms.
    counts : dict
        Number of neurons in each state (``"S"``, ``"I"``, ``"R"``) at each recording time.
    """

    nest.ResetKernel()

    neurons = nest.Create(neuron_model, num_neurons, params=params)

    # connect all-to-all avoiding self-connections (autapses)
    nest.Connect(neurons, neurons, {"rule": "all_to_all", "allow_autapses": False})

    # infect the first neuron; NEST does not update h automatically when a
    # state is set by hand, so tell all other neurons that they have one
    # infected neighbor
    neurons[0].S = 1
    neurons[1:].h = 1

    multimeter = nest.Create("multimeter", {"record_from": ["S"]})
    nest.Connect(multimeter, neurons)

    nest.Simulate(simulated_time)

    events = multimeter.events
    times = np.unique(events["times"])
    states = np.reshape(events["S"], (len(times), num_neurons))

    counts = {name: np.sum(states == code, axis=1) for code, name in enumerate("SIR")}
    return times, counts


###############################################################################
# We simulate the three models with the same infectivity ``beta``, downscaled
# from the default 0.1, and the default probabilities ``mu = 0.1`` and
# ``eta = 0.1``.

models = {
    "sir_neuron": {"beta": 0.01},
    "sirs_neuron": {"beta": 0.01},
    "sis_neuron": {"beta": 0.01},
}

###############################################################################
# Finally, we run the simulations and plot the number of neurons in each
# state over time, one panel per model.

colors = {"S": "orange", "I": "red", "R": "blue"}
labels = {"S": "susceptible", "I": "infected", "R": "recovered"}

fig, axes = plt.subplots(1, 3, figsize=(15, 4), sharey=True)

for ax, (neuron_model, params) in zip(axes, models.items()):
    times, counts = simulate_infection(neuron_model, params)
    for state in "SIR":
        if neuron_model == "sis_neuron" and state == "R":
            continue  # the SIS model has no recovered state
        ax.plot(times, counts[state], label=labels[state], color=colors[state])
    ax.set_title(neuron_model)
    ax.set_xlabel("time (ms)")
    ax.legend()

axes[0].set_ylabel("number of neurons in state")
fig.tight_layout()
plt.show()
