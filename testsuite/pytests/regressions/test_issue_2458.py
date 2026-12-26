# -*- coding: utf-8 -*-
#
# test_issue_2458.py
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
Regression test for Issue #2458 (GitHub).

Plotting functions must report missing Matplotlib with a clear error instead of
failing on the lazy ``matplotlib.pyplot`` import.
"""

import subprocess
import sys

import pytest

PLOTTING_WITHOUT_MATPLOTLIB = """
import sys


class BlockMatplotlib:
    def find_spec(self, fullname, path=None, target=None):
        if fullname == "matplotlib" or fullname.startswith("matplotlib."):
            raise ModuleNotFoundError("No module named 'matplotlib'")
        return None


sys.meta_path.insert(0, BlockMatplotlib())

import nest

nest.ResetKernel()
layer = nest.Create("iaf_psc_alpha", positions=nest.spatial.grid(shape=[2, 2]))
calls = {
    "PlotLayer": lambda: nest.PlotLayer(layer),
    "PlotTargets": lambda: nest.PlotTargets(layer[0], layer),
    "PlotProbabilityParameter": lambda: nest.PlotProbabilityParameter(layer[0], nest.spatial.distance),
}

try:
    calls[sys.argv[1]]()
except ImportError as error:
    print(f"ERROR_TYPE={type(error).__name__}")
    print(f"ERROR_MESSAGE={error}")
else:
    raise SystemExit(f"{sys.argv[1]} did not raise ImportError")
"""


@pytest.mark.parametrize("function_name", ["PlotLayer", "PlotTargets", "PlotProbabilityParameter"])
def test_plotting_functions_report_missing_matplotlib(function_name):
    """Plotting functions must report missing matplotlib with a clear ImportError."""
    result = subprocess.run(
        [sys.executable, "-c", PLOTTING_WITHOUT_MATPLOTLIB, function_name],
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0, result.stderr
    assert "ERROR_TYPE=ImportError" in result.stdout.splitlines()
    assert "ERROR_MESSAGE=Matplotlib could not be imported" in result.stdout.splitlines()
