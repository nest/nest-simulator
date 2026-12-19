.. _axonal_delays_dev:

Axonal Delays
=============

With spike-timing dependent plasticity (STDP), weight changes depend on the order in which pre- and
post-synaptic spikes reach the synapse. Because pre-synaptic spikes travel along the axon and
post-synaptic spikes travel back along the dendrite, a post-synaptic spike emitted later can reach the
synapse first whenever the axonal delay exceeds the dendritic delay.

For example, with an axonal delay of 3 ms and a dendritic delay of 1 ms, a pre-synaptic spike emitted at
10 ms reaches the synapse at 13 ms, whereas a post-synaptic spike emitted at 11 ms arrives at 12 ms.
Because NEST delivers spikes and evaluates STDP right after communication rather than waiting for the
axonal delay to elapse, the pre-synaptic spike may already have been processed before the target fires.
In that case, the synapse rolls back and recalculates its weight, and sends a correction for the spike
already buffered in the target. At low firing rates this happens rarely, making retrospective correction
cheaper than buffering pre-synaptic spikes or restructuring spike communication.

NEST keeps the data needed to repeat the weight calculation until the end of the critical interval,
which for a pre-synaptic spike emitted at time *t* ends at *t* plus the axonal delay minus the dendritic
delay. Only post-synaptic spikes emitted up to that time can reach the synapse before or at the same time
as the pre-synaptic spike.

Changes to the kernel and neuron models
---------------------------------------

The kernel uses the sum of the axonal and dendritic delays to determine the minimum and maximum
transmission delays. By default, the axonal delay is 0 ms and the dendritic delay is 1 ms.

``AxonalDelayArchivingNode`` stores correction entries for incoming pre-synaptic spikes in a ring buffer.
This buffer is separate from the history of post-synaptic spikes maintained by ``ArchivingNode``.

A ``WeightCorrectionEvent`` carries both the original and the corrected weight so that each neuron model
can update the appropriate input buffer. For example, reducing an excitatory weight from 5 to 3 requires
subtracting 2 from the excitatory buffer. A regular ``SpikeEvent`` with weight -2 could instead go to the
inhibitory buffer.

Neuron models that support predominantly axonal delays must call ``AxonalDelayArchivingNode::pre_run_hook_()``
from ``pre_run_hook()``, accept and handle ``WeightCorrectionEvent`` (via ``handles_test_event()`` and
``handle()``), and return true from ``supports_axonal_delay_corrections()``.

``ArchivingNode::set_spiketime()`` records each post-synaptic spike and calls ``correct_synapses_stdp_ax_delay_()``
once per spike. A spike of multiplicity *m* therefore produces *m* history entries and *m* calls.
Models that maintain their own spike history must make these calls themselves. For each spike, add the returned
number of corrected connections to the access counter of its history entry.

During preparation, neurons with incoming predominantly axonal STDP connections register with the ``NodeManager``.
Frozen neurons also register because they still receive spikes. After each update, the ``SimulationManager``
retires entries for the completed time steps, even when a run ends partway through a slice.

When a slot expires, the final weight of the last spike on each connection becomes the base weight for the
next spike on that connection. Before applying corrections for a post-synaptic spike,
``correct_synapses_stdp_ax_delay_()`` therefore retires earlier slots in the current slice.

Currently, the ``iaf_psc_alpha``, ``iaf_psc_exp``, ``iaf_psc_delta`` and ``parrot_neuron`` models support STDP with
axonal delays. Connecting a
synapse with a predominantly axonal delay to any other neuron model raises ``IllegalConnection``, rather than
silently computing wrong weights.

Synapse models only support dendritic delay by default. ``Connection`` is templated on the container that holds its
delay, and a synapse opts in purely by that template argument: ``TotalDelay`` stores one delay and throws
``BadProperty`` on any axonal or dendritic accessor, while ``AxonalDendriticDelay`` stores both. The two are defined in
``nestkernel/delay_types.h``.

``AxonalDendriticDelay`` splits the existing 32-bit delay field into 14 bits for the dendritic delay
(``NUM_BITS_DENDRITIC_DELAY``) and 18 bits for the axonal delay. Static assertions in ``nestkernel/connection.h``
verify that both delay types give the same size for ``Connection`` (24 bytes with ``TargetIdentifierPtrRport``
and 8 bytes with ``TargetIdentifierIndex``).

The consequence for the delay range is that a dendritic delay is limited to 2^14 - 1 steps. The remaining differences
compared to synapses with purely dendritic delays are the handling of delays inside the ``send`` function and the
addition of ``correct_weight_stdp_ax_delay``, which is called by the ``ConnectionManager`` when a synapse needs to
re-calculate its weight given a new post-synaptic spike and a previous pre-synaptic one.
Currently, only the ``stdp_pl_synapse_hom_ax_delay`` synapse model supports axonal delays, together with the
``_hpc``, ``_lbl`` and ``_hpc_lbl`` variants generated from it.

Changes to the Python interface
-------------------------------

In general, the kernel was made axonal-delay-aware and this is reflected in the Python interface: synapse models which
support split delays, currently ``stdp_pl_synapse_hom_ax_delay``, take the parameters ``dendritic_delay`` and
``axonal_delay`` *instead of* the total ``delay``. The following rules apply, whether the parameters are given to
``nest.Connect()`` (via ``syn_spec``), to ``set()`` on a ``SynapseCollection``, or to ``nest.SetDefaults()``:

- Passing ``delay`` to a synapse model with split delays raises an error, because it is ambiguous how the total delay
  should be split into a dendritic and an axonal contribution.
- Passing ``axonal_delay`` or ``dendritic_delay`` to any other synapse model raises an error.
- Each of the two parameters can be set on its own. If only one is given, the other one keeps its value, which is
  ``1.0`` ms for the dendritic delay and ``0.0`` ms for the axonal delay by default.
- ``dendritic_delay`` must be at least one time step (``>= resolution``), and ``axonal_delay`` must be non-negative.

The total delay can still be read from the connection via ``get()``, and the number of corrections performed so far is
available as ``nest.num_corrections``.

Remaining work
---------------

Other neuron models that support STDP can add support for axonal delays by following the steps above.

To support split delays, an STDP synapse model must select ``AxonalDendriticDelay`` as its ``Connection``
delay type, account for both delays in ``send()`` and implement ``correct_weight_stdp_ax_delay()``.
