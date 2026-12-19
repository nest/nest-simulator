.. _threads:

Threading
=========

The smallest unit of executable program is known as a thread.

We can adjust the number of :ref:`MPI processes <mpi_process>` and threads, but the product of the two should ideally be the total number of cores.
For example, with 8 cores, we can have 2 processes and 4 threads per process or 1 process with 8 threads.
In NEST, we recommend only having one thread per core.

We can control the number and placement of threads with programs that implement standards such as `OpenMP <https://www.openmp.org/>`_.

For a detailed investigation, we recommend reading Kurth et al. 2022 :footcite:p:`Kurth2022`.

.. seealso::

    * :ref:`overview_hardware`
    * :ref:`mpi_process`
    * :ref:`slurm_script`
    * :ref:`simulation_limits`: Maximum threads, MPI ranks, synapse types, and delay bounds

.. _pinning_threads:

Pinning threads
---------------

Pinning threads allows you to control the distribution of threads across available cores on your system, and is particularly
useful in high performance computing (HPC) systems.

Allowing threads to move can be beneficial in some cases. But when threads move, the data that is to be processed needs to move too.
With NEST, each thread gets allocated a specific set of data objects to work with during simulation (due to the round robin distribution).
This means that when a thread moves, it cannot perform any computation until its specific data gets to the right place.
This is called *cache misses*. For this reason, pinning threads typically decreases run time.
See our overview :ref:`handling threads with virtual processes <sec_virt_proc>`.

There are different types of pinning schemes, and the optimal scheme will depend on your script.
Here we show two different example schemes.


Sequential pinning scheme
`````````````````````````

.. figure:: ../static/img/CPUs-lin-lin.gif

   Sequential placing

   In this scheme, the cores of 1 CPU are filled before going to next

   Setting to use for this case: ``export OMP_PROC_BIND = close``

Distant pinning scheme
``````````````````````

.. figure:: ../static/img/CPUs-lin-sparse.gif

   Distant placing

   Maximizes distance between threads in hardware

   Setting to use for this case: ``export OMP_PROC_BIND = spread``



Table of OpenMP settings
````````````````````````

.. list-table:: OpenMP settings
   :header-rows: 1

   * - Setting
     - Description
   * - ``export OMP_NUM_THREADS=#CPUSPERTASK#``
     - variable telling OpenMP how many threads are used on a MPI process
   * - ``export OMP_PROC_BIND=true``
     - no movement of threads between OpenMP threads and OpenMP places
   * - ``export OMP_PROC_BIND=close/spread``
     - no movement of threads between OpenMP threads and OpenMP places and OpenMP places are 'close' in a hardware sense
   * - ``export OMP_PLACES=threads/cores``
     - each OpenMP place corresponds to a hardware thread/core
   * - ``export OMP_PLACES="{a : b : c}"``
     - OpenMP places are a, a+b, a+2c, ... a+nc=b (numbering usually relates to cores/hardware threads)
   * - ``export OMP_DISPLAY_ENV=true``
     - display OpenMP variables

.. note::

   Using ```python``` on HPC systems might lead to inconsistencies in multi-threading libraries resulting in a degredation of performance.
   For instance, depending on the installation ```numpy``` uses the multi-threading library provided by the MKL.
   To resolve this one needs to set ```export MKL_THREADING_LAYER=GNU``` in order to pass the OpenMP settings correctly.


.. seealso::

   For general details on pinning in HPC systems see `the HPC wiki article <https://hpc-wiki.info/hpc/Binding/Pinning>`_.



.. _compressed_spike_data_copies:

Threads in several NUMA domains
-------------------------------

A compute node often has several NUMA domains, for example one per socket.
A core reads memory in its own domain faster than memory in another domain.
An MPI process whose threads span several domains can therefore lose time when its threads share data.

During spike delivery, every thread of a process reads one shared table, the compressed spike data.
For each incoming spike, the table tells each thread where its targets of the sending neuron begin.
By default, this table is a single structure in one place of memory.

The kernel parameter ``compressed_spike_data_copies`` divides the threads of each process into blocks of consecutive thread numbers.
Every block gets its own copy of the table, holding only the entries of its threads.
The first thread of a block writes the copy, so its memory lies in the domain of this thread.
If the threads are pinned (see :ref:`pinning_threads`) and the threads of a block run in one domain, the threads read local memory during delivery.
The copies together hold each entry of the table once, plus some bookkeeping for each row of each copy.

A typical value is the number of NUMA domains a process uses.
The parameter only affects simulations with ``use_compressed_spikes`` (the default), and it does not change the results.
Whether it makes a simulation faster depends on the network, the processor and the placement of the threads, so compare the run times with and without the parameter.

.. code-block:: python

    nest.local_num_threads = 128
    nest.compressed_spike_data_copies = 2  # for example two sockets per process

The copies are made when NEST builds its connection infrastructure at the start of the next simulation.
The value can be changed between two calls of ``Simulate()``.
The read-only kernel attribute ``compressed_spike_data_copies_in_use`` shows how many copies the current infrastructure uses.
It is at most the number of threads, and 1 means a single table without copies.


References
----------

.. footbibliography::
