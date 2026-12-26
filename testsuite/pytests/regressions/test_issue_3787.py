# -*- coding: utf-8 -*-
#
# test_issue_3787.py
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


@pytest.mark.parametrize("model", ("step_current_generator", "step_rate_generator"))
@pytest.mark.parametrize("amplitude_times", ([5.0, 12.0], [10.0, 12.0], [10.0001]))
def test_step_generators_reject_past_amplitude_times(model, amplitude_times):
    """Amplitude changes cannot resolve to or before simulation time."""

    nest.ResetKernel()
    nest.Simulate(10.0)

    with pytest.raises(nest.NESTErrors.BadProperty, match="strictly in the future"):
        nest.Create(
            model,
            params={
                "amplitude_times": amplitude_times,
                "amplitude_values": [500.0, -1000.0][: len(amplitude_times)],
            },
        )


@pytest.mark.parametrize("model", ("step_current_generator", "step_rate_generator"))
def test_step_generators_accept_next_time_step(model):
    """The first grid point after the current time remains valid."""

    nest.ResetKernel()
    nest.Simulate(10.0)

    nest.Create(
        model,
        params={"amplitude_times": [10.1], "amplitude_values": [500.0]},
    )
