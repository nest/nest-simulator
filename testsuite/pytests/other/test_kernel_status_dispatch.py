# -*- coding: utf-8 -*-
#
# test_kernel_status_dispatch.py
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


def _values_equal(a, b):
    if isinstance(a, dict) and isinstance(b, dict):
        return a.keys() == b.keys() and all(_values_equal(a[k], b[k]) for k in a)
    if isinstance(a, np.ndarray) or isinstance(b, np.ndarray):
        return np.array_equal(a, b)
    return a == b


def test_single_multi_and_full_consistency():
    """Verify single-key, multi-key, and full-dict kernel status consistency."""
    nest.ResetKernel()
    nest.Create("iaf_psc_alpha", 3)

    full_status = nest.GetKernelStatus()
    assert isinstance(full_status, dict)
    assert "shrink_factor_buffer_spike_data" not in full_status

    # Process memory can change between queries. Unsupported platforms report -1.
    for size in (full_status.pop("memory_size"), nest.GetKernelStatus("memory_size")):
        assert isinstance(size, int) and (size == -1 or size > 0)

    for key, expected in full_status.items():
        single = nest.GetKernelStatus(key)
        assert _values_equal(single, expected), f"Mismatch for key {key}"

    keys_list = ["resolution", "network_size", "num_processes", "biological_time"]
    assert nest.GetKernelStatus(keys_list) == tuple(full_status[k] for k in keys_list)
    assert nest.GetKernelStatus(tuple(keys_list)) == tuple(full_status[k] for k in keys_list)
    assert nest.GetKernelStatus(k for k in keys_list) == tuple(full_status[k] for k in keys_list)

    repeated = ("resolution",) * 3
    assert nest.GetKernelStatus(repeated) == (full_status["resolution"],) * 3


def test_unknown_and_write_only_keys():
    """Verify KeyError on unknown, non-str, and write-only keys in GetKernelStatus."""
    nest.ResetKernel()

    with pytest.raises(KeyError):
        nest.GetKernelStatus("nonexistent_status_key")

    with pytest.raises(KeyError):
        nest.GetKernelStatus(["resolution", "nonexistent_status_key"])

    with pytest.raises(KeyError):
        nest.GetKernelStatus(["resolution", 42])

    with pytest.raises(KeyError):
        nest.GetKernelStatus("shrink_factor_buffer_spike_data")

    with pytest.raises(KeyError):
        nest.GetKernelStatus(["resolution", "shrink_factor_buffer_spike_data"])

    with pytest.raises(TypeError):
        nest.GetKernelStatus(123)

    # Write-only key must be accepted by kernel C++ set_status without UnaccessedDictionaryEntry
    nest.ll_api.nestkernel.llapi_set_kernel_status({"shrink_factor_buffer_spike_data": 0.5})


def test_paired_and_ordered_setters(tmp_path):
    """Verify paired setters and order-dependent setters under reverse insertion order."""
    nest.ResetKernel()

    # Reverse order: buffer_size_target_data inserted BEFORE max_buffer_size_target_data
    nest.SetKernelStatus({"buffer_size_target_data": 4, "max_buffer_size_target_data": 8})
    assert nest.GetKernelStatus(["buffer_size_target_data", "max_buffer_size_target_data"]) == (4, 8)

    # Reverse order: wfr_comm_interval inserted BEFORE use_wfr
    nest.SetKernelStatus({"wfr_comm_interval": 0.5, "use_wfr": True})
    assert nest.GetKernelStatus(["use_wfr", "wfr_comm_interval"]) == (True, 0.5)

    # Reverse order: eprop_learning_window inserted BEFORE eprop_update_interval
    nest.SetKernelStatus({"eprop_learning_window": 2.0, "eprop_update_interval": 3.0})
    assert nest.GetKernelStatus(["eprop_update_interval", "eprop_learning_window"]) == (3.0, 2.0)

    # Paired setters: tics_per_ms + resolution, rng_seed + rng_type, data_path + data_prefix
    orig_data_path, orig_data_prefix = nest.GetKernelStatus(["data_path", "data_prefix"])
    tmpdir = str(tmp_path)
    try:
        nest.SetKernelStatus(
            {
                "resolution": 0.25,
                "tics_per_ms": 2000,
                "rng_seed": 12345,
                "rng_type": nest.GetKernelStatus("rng_types")[0],
                "data_path": tmpdir,
                "data_prefix": "ksr_test_",
            }
        )
        assert nest.GetKernelStatus("tics_per_ms") == 2000
        assert nest.GetKernelStatus("resolution") == 0.25
        assert nest.GetKernelStatus("rng_seed") == 12345
        assert nest.GetKernelStatus("data_path") == tmpdir
        assert nest.GetKernelStatus("data_prefix") == "ksr_test_"
    finally:
        nest.SetKernelStatus({"data_path": orig_data_path or ".", "data_prefix": orig_data_prefix})
        nest.ResetKernel()

    # Paired setter: min_delay + max_delay
    nest.SetKernelStatus({"max_delay": 2.5, "min_delay": 0.5})
    assert nest.GetKernelStatus(["min_delay", "max_delay"]) == (0.5, 2.5)


@pytest.mark.skipif_missing_threads
def test_paired_thread_vp_setter():
    """Verify paired local_num_threads / total_num_virtual_procs setter."""
    nest.ResetKernel()
    n_procs = nest.GetKernelStatus("num_processes")

    nest.SetKernelStatus({"local_num_threads": 2})
    assert nest.GetKernelStatus(["local_num_threads", "total_num_virtual_procs"]) == (2, 2 * n_procs)

    nest.SetKernelStatus({"total_num_virtual_procs": 4 * n_procs, "local_num_threads": 4})
    assert nest.GetKernelStatus(["local_num_threads", "total_num_virtual_procs"]) == (4, 4 * n_procs)


def test_local_only_dispatch():
    """Verify local_only flag across single-key, multi-key, and full-dict queries."""
    nest.ResetKernel()
    nrns = nest.Create("iaf_psc_alpha", 2)
    nest.Connect(nrns[0], nrns[1], syn_spec={"delay": 1.5})

    assert nest.GetKernelStatus("min_delay", local_only=True) == 1.5
    assert nest.GetKernelStatus(["min_delay", "max_delay"], local_only=True) == (1.5, 1.5)
    local_full = nest.GetKernelStatus(local_only=True)
    assert local_full["min_delay"] == 1.5
    assert local_full["max_delay"] == 1.5


def test_dict_miss_is_error_c_level():
    """Verify dict_miss_is_error handling on unknown and read-only keys at C++ level."""
    nest.ResetKernel()

    with pytest.raises(nest.NESTErrors.UnaccessedDictionaryEntry):
        nest.ll_api.nestkernel.llapi_set_kernel_status({"nonexistent_status_key": 1})

    with pytest.raises(nest.NESTErrors.UnaccessedDictionaryEntry):
        nest.ll_api.nestkernel.llapi_set_kernel_status({"network_size": 10})

    nest.ll_api.nestkernel.llapi_set_kernel_status(
        {"dict_miss_is_error": False, "nonexistent_status_key": 1, "network_size": 10}
    )
    assert nest.GetKernelStatus("dict_miss_is_error") is False
