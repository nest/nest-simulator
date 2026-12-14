.. _whats_new:

What's new
==========

This page contains links to the release notes of all recently published
versions of NEST. On the linked pages, you will find both information about new
features, as well as quick guides on how to transition your simulation code to
the new versions.

Unreleased
----------

Simulations using ``stdp_pl_synapse_hom_ax_delay`` (and its variants) with predominantly axonal delays
may produce different synaptic weights than in NEST 3.11. When a connection had several spikes in flight,
each correction counted as a separate read of the post-synaptic spike history, so the target could prune
post-synaptic spikes before a less active connection had read them.

NEST now also accounts for simultaneous spikes from a source or target, keeps corrections for different
synapse types separate, and retires expired correction entries while a target is frozen to prevent
invalid corrections once it is unfrozen.

Previous releases
-----------------

* :ref:`NEST 3.11 <release_3.11>`
* :ref:`NEST 3.10 <release_3.10>`
* :ref:`NEST 3.9 <release_3.9>`
* :ref:`NEST 3.8 <release_3.8>`
* :ref:`NEST 3.7 <release_3.7>`
* :ref:`NEST 3.6 <release_3.6>`
* :ref:`NEST 3.5 <release_3.5>`
* :ref:`NEST 3.4 <release_3.4>`
* :ref:`NEST 3.3 <release_3.3>`
* :ref:`NEST 3.2 <release_3.2>`
* :ref:`NEST 3.1 <release_3.1>`
* :ref:`NEST 3.0 <release_3.0>`


.. toctree::
   :hidden:
   :glob:

   v3.11/*
   v3.10/*
   v3.9/*
   v3.8/*
   v3.7/*
   v3.6/*
   v3.5/*
   v3.4/*
   v3.3/*
   v3.2/*
   v3.1/*
   v3.0/index
