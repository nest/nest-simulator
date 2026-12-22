.. _noenv:

Install from source without a virtual environment
=================================================

The following are the basic steps to compile and install NEST from source code. See the
:ref:`CMake Options <cmake_options>` instructions to
further adjust settings for your system.

* If not already installed on your system, the following packages are recommended.

.. important::

   The list below does not include the requirements for building documentation or running NEST server.
   The complete list of packages for an entire development environment can be found in the `environment.yml
   <https://github.com/nest/nest-simulator/blob/main/environment.yml>`_ file.
   For more information see the :ref:`doc_workflow` and :ref:`nest_server` docs.

.. code-block:: bash

    sudo apt install -y \
    cmake \
    gsl-bin \
    libgsl-dev \
    libboost-dev \
    cython3 \
    python3-all-dev \
    python3-numpy \
    python3-scipy \
    python3-matplotlib \
    python3-nose \
    python3-junitparser \
    ipython3 \
    python3-future \
    openmpi-bin \
    libopenmpi-dev \
    python3-mpi4py \
    python3-pip \
    python3-pytest \
    python3-pytest-cov \
    python3-pytest-timeout \
    python3-pytest-xdist \
    python3-pandas \
    pandoc

If your C++ standard library lacks ``std::format`` (for example, GCC 11 on Ubuntu 22.04),
install ``libfmt-dev`` before building NEST.

* Optional packages

.. code-block:: bash

     # for SONATA compatiblity
     libhdf5-dev
     # for MUSIC compatibility
     libmusic-dev \
     music-bin

* Create an install directory

.. code-block:: sh

   mkdir nest-install

We will refer to the full path of this directory by <nest_install_dir>.

* Create a build directory:

.. code-block:: sh

   mkdir nest-build

* Change to the build directory:

.. code-block:: sh

    cd nest-build

* Configure NEST. You may need additional ``cmake`` options (see :ref:`cmake_options`).
  Installing NEST with Python outside a virtual Python environment requires the
  ``cmake`` option ``-DCMAKE_INSTALL_PREFIX=<nest_install_dir>``.

.. code-block:: sh

   cmake -DCMAKE_INSTALL_PREFIX:PATH=<nest_install_dir>  </path/to/NEST/src/>

.. note::

   ``<nest_install_dir>`` should be an absolute path

* Compile and install NEST:

.. code-block:: sh

   make
   make install
   make installcheck

If a non-standard ``<nest_install_dir>`` is used, the libraries cannot be found
automatically. In this case add the corresponding
``<nest_install_dir>/lib/python..../site-packages`` to variables such as
``PYTHONPATH`` manually.
