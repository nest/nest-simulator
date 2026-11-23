.. _contribute:

Contribute to NEST
==================

Here is all documentation pertaining to contributing to NEST.


.. note::

   For documentation relating to C++ source code, see our
   `developer space <https://nest.github.io/nest-simulator/index.html>`_


NEST draws its strength from the many people that use and improve it. We
are happy to consider your contributions (e.g., new models, bug or
documentation fixes) for addition to the official version of NEST.

**Please familiarize yourself with our guides and workflows!**

Have a question, feature request or want to report an issue?
-------------------------------------------------------------

.. grid:: 1 1 2 2

    .. grid-item-card:: Mailing list

      Have a question or problem about NEST? Get help from the NEST community:
      use our :ref:`mailing list <mail_guidelines>`.

    .. grid-item-card:: Create a GitHub issue

      If you have a feature request, bug report or other issue, create
      an issue on GitHub using `the templates <https://github.com/nest/nest-simulator/issues/new/choose>`_

Contribute code or docs to the NEST project
-------------------------------------------

.. grid:: 1 1 2 2
    :gutter: 1

    .. grid-item-card:: Before you contribute

       * New to git or need a refresher? See our :ref:`NEST git workflow <git_workflow>`
       * :ref:`Install NEST from source <dev_install>`
       * :ref:`required_dev_tools`
       * Review the :ref:`naming conventions for NEST <naming_conventions>`
       * Follow the :ref:`include guidelines <include_guidelines>` for C++ code
       * Learn how the :ref:`kernel managers <kernel_managers>` work
       * :ref:`Developing NEST with IDEs <nest_ides>`

    .. grid-item-card:: Contribute code, modules, models

       * Adding **neuron or synapses models** to NEST? Consider :doc:`NESTML <nestml:index>`:
         a modeling language supporting neuron and synapse specification, based on the syntax of Python.
       * Modifying or adding **C++ code**? See `our developer space <https://nest.github.io/nest-simulator/index.html>`_
       * For making changes to the **PyNEST API**, see our :ref:`pyapi_template`
       * Writing an **extension module**? See :doc:`extmod:index`

    .. grid-item-card:: Contribute documentation

       * Review the :ref:`documentation style guide <doc_styleguide>`.
       * If you have a **Python example network** to contribute, please refer to our
         :ref:`pyexample_template`
       * For **model** contributions, ensure the documentation meets our criteria. For an example, see the model docs in the
         `header file section 'BeginUserDocs' <https://github.com/nest/nest-simulator/blob/main/models/iaf_psc_alpha.h>`_ for ``iaf_psc_alpha``.
       * Check that documentation renders properly: See the :ref:`build documentation steps <doc_workflow>`.


    .. grid-item-card:: Before we approve your contribution

       * In order that the NEST Initiative can manage the NEST code base in the long term,
         you need to transfer the copyright by sending us a completed and signed form to ``contact[at]nest-initiative.org``.

         :download:`NEST Contributor Agreement <static/NEST_Contributor_Agreement.pdf>`

       * Reviewers will be assigned to pull-requests. If you are requested to review a pull request, please
         see our :ref:`code_guidelines`.

       * Continuous integration is used to ensure that NEST runs as expected. All tests must pass before merging.
         Here you can find details on our :ref:`CI workflow <cont_integration>`.


.. toctree::
   :maxdepth: 1
   :hidden:
   :glob:

   workflows/*
   workflows/documentation_workflow/index
   guidelines/*
   guidelines/styleguide/styleguide
   templates/*
   axonal_delays
