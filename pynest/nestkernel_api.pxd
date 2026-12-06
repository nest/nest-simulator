# -*- coding: utf-8 -*-
#
# nestkernel_api.pxd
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

from libc.stdint cimport int64_t, uint8_t, uint16_t, uint64_t
from libcpp cimport bool as cbool
from libcpp.deque cimport deque
from libcpp.map cimport map as std_map
from libcpp.memory cimport shared_ptr
from libcpp.string cimport string
from libcpp.utility cimport pair
from libcpp.vector cimport vector


cdef extern from "Python.h" nogil:
    ctypedef struct PyObject


cdef extern from "nestkernel_exceptions.h":
    cdef PyObject* nest_error_module
    cdef void create_exceptions()
    cdef void custom_exception_handler()

cdef extern from "dictionary.h":
    cppclass any_type:
        any_type()
        any_type& operator=[T](T&)

    cppclass EmptyList:
        EmptyList()

    cppclass DictEntry_:
        DictEntry_()
        DictEntry_(const any_type&)
        any_type item
        cbool accessed

    cppclass dictionary_:
        cppclass const_iterator:
            pair[string, DictEntry_]& operator*()
            const_iterator operator++()
            bint operator==(const_iterator&)
            bint operator!=(const_iterator&)

cdef extern from "dictionary.h" namespace "std":
    T get[T](any_type& operand)
    cbool holds_alternative[T](const any_type&)
    struct monostate


cdef extern from "dictionary.h":
    cppclass Dictionary:
        Dictionary()
        any_type& operator[](const string&)
        dictionary_.const_iterator begin()
        dictionary_.const_iterator end()
        cbool known(const string&)
    string get_typename(const any_type&)
    string get_dict_typenames(const Dictionary&)
    cppclass AnyVector:
        vector[any_type].const_iterator begin()
        vector[any_type].const_iterator end()


cdef extern from "logging.h" namespace "nest":
    cpdef enum class VerbosityLevel:
        ALL,
        DEBUG,
        STATUS,
        INFO,
        PROGRESS,
        DEPRECATED,
        WARNING,
        ERROR,
        FATAL,
        QUIET


cdef extern from "connection_id.h" namespace "nest":
    cppclass ConnectionID:
        ConnectionID()


cdef extern from "node_collection.h" namespace "nest":
    cppclass NodeCollectionPTR:
        NodeCollectionPTR()

    NodeCollectionPTR operator+(NodeCollectionPTR, NodeCollectionPTR) except +custom_exception_handler


cdef extern from "node_collection.h":
    cppclass NodeCollectionDatum:
        NodeCollectionDatum(const NodeCollectionDatum&)

    cppclass NodeCollectionIteratorDatum:
        NodeCollectionIteratorDatum(const NodeCollectionIteratorDatum&)


cdef extern from "parameter.h" namespace "nest":
    cppclass ParameterPTR:
        ParameterPTR()
    cppclass Parameter:
        Parameter()
    ParameterPTR multiply_parameter(const ParameterPTR first, const ParameterPTR second) except +custom_exception_handler
    ParameterPTR divide_parameter(const ParameterPTR first, const ParameterPTR second) except +custom_exception_handler
    ParameterPTR add_parameter(const ParameterPTR first, const ParameterPTR second) except +custom_exception_handler
    ParameterPTR subtract_parameter(const ParameterPTR first, const ParameterPTR second) except +custom_exception_handler
    ParameterPTR compare_parameter(const ParameterPTR first, const ParameterPTR second, const Dictionary& d) except +custom_exception_handler
    ParameterPTR conditional_parameter(const ParameterPTR condition, const ParameterPTR if_true, const ParameterPTR if_false) except +custom_exception_handler
    ParameterPTR min_parameter(const ParameterPTR parameter, const double other) except +custom_exception_handler
    ParameterPTR max_parameter(const ParameterPTR parameter, const double other) except +custom_exception_handler
    ParameterPTR redraw_parameter(const ParameterPTR parameter, const double min, const double max) except +custom_exception_handler
    ParameterPTR exp_parameter(const ParameterPTR parameter) except +custom_exception_handler
    ParameterPTR sin_parameter(const ParameterPTR parameter) except +custom_exception_handler
    ParameterPTR cos_parameter(const ParameterPTR parameter) except +custom_exception_handler
    ParameterPTR pow_parameter(const ParameterPTR parameter, const double exponent) except +custom_exception_handler

    ParameterPTR dimension_parameter(const ParameterPTR x, const ParameterPTR y) except +custom_exception_handler
    ParameterPTR dimension_parameter(const ParameterPTR x, const ParameterPTR y, const ParameterPTR z) except +custom_exception_handler


cdef extern from "mask.h" namespace "nest":
    cppclass MaskPTR:
        MaskPTR()


cdef extern from "nest.h" namespace "nest":
    void init_nest( int* argc, char** argv[] )
    void shutdown_nest( int exitcode )
    void reset_kernel()
    void install_module( const string& module_name ) except +custom_exception_handler

    void enable_structural_plasticity() except +custom_exception_handler
    void disable_structural_plasticity() except +custom_exception_handler

    NodeCollectionPTR create( const string& model_name, const long n ) except +custom_exception_handler
    NodeCollectionPTR create_spatial( const Dictionary& ) except +custom_exception_handler

    NodeCollectionPTR make_nodecollection( const vector[size_t]& node_ids ) except +custom_exception_handler

    cbool equal( const NodeCollectionPTR lhs, const NodeCollectionPTR rhs ) except +custom_exception_handler
    cbool contains( const NodeCollectionPTR nc, const size_t node_id ) except +custom_exception_handler
    long find( const NodeCollectionPTR nc, size_t node_id ) except +custom_exception_handler
    Dictionary get_metadata( const NodeCollectionPTR nc ) except +custom_exception_handler

    NodeCollectionPTR slice_nc( const NodeCollectionPTR nc, long start, long stop, long step ) except +custom_exception_handler
    void connect(NodeCollectionPTR sources,
                 NodeCollectionPTR targets,
                 const Dictionary& connectivity,
                 const vector[Dictionary]& synapse_params ) except +custom_exception_handler
    void connect_tripartite(NodeCollectionPTR sources,
                            NodeCollectionPTR targets,
			    NodeCollectionPTR third,
                            const Dictionary& connectivity,
                            const Dictionary& third_connectivity,
                            const std_map[string, vector[Dictionary]]& synapse_params ) except +custom_exception_handler
    void connect_sonata( const Dictionary& graph_specs, const long hyperslab_size ) except +custom_exception_handler
    void disconnect(NodeCollectionPTR sources,
                 NodeCollectionPTR targets,
                 const Dictionary& connectivity,
                 const vector[Dictionary]& synapse_params) except +custom_exception_handler
    void disconnect( const deque[ConnectionID]& conns ) except +custom_exception_handler
    string print_nodes_to_string()
    string pprint_to_string( NodeCollectionPTR nc ) except +custom_exception_handler
    size_t nc_size( NodeCollectionPTR nc ) except +custom_exception_handler
    Dictionary get_kernel_status() except +custom_exception_handler
    Dictionary get_model_defaults( const string& ) except +custom_exception_handler
    void set_model_defaults( const string&, const Dictionary& ) except +custom_exception_handler
    NodeCollectionPTR get_nodes( const Dictionary& params, const cbool local_only ) except +custom_exception_handler
    vector[deque[ConnectionID]] get_connections( const Dictionary& dict ) except +custom_exception_handler
    void set_kernel_status( const Dictionary& ) except +custom_exception_handler
    Dictionary get_nc_status( NodeCollectionPTR nc ) except +custom_exception_handler
    void set_nc_status( NodeCollectionPTR nc, vector[Dictionary]& params ) except +custom_exception_handler
    vector[Dictionary] get_connection_status(const deque[ConnectionID]&) except +custom_exception_handler
    void set_connection_status(const deque[ConnectionID]&, const Dictionary&) except +custom_exception_handler
    void set_connection_status(const deque[ConnectionID]&, const vector[Dictionary]&) except +custom_exception_handler
    # nogil: called without the GIL while event streams exist, see llapi_simulate()
    void simulate( const double& t ) except +custom_exception_handler nogil
    void prepare() except +custom_exception_handler
    void run( const double& t ) except +custom_exception_handler nogil
    void cleanup() except +custom_exception_handler
    void synchronize() except +custom_exception_handler
    long create_event_stream( const Dictionary& params ) except +custom_exception_handler
    cbool has_event_streams() except +custom_exception_handler
    void push_event_stream_events( long stream_id, const uint64_t* t, const uint16_t* x, const uint16_t* y, const uint8_t* on, size_t n, int64_t clock ) except +custom_exception_handler nogil
    void set_event_stream_status( long stream_id, const Dictionary& params ) except +custom_exception_handler
    Dictionary get_event_stream_status( long stream_id ) except +custom_exception_handler
    void copy_model( const string&, const string&, const Dictionary& ) except +custom_exception_handler
    ParameterPTR create_parameter( const Dictionary& param_dict ) except +custom_exception_handler
    double get_value( const ParameterPTR param ) except +custom_exception_handler
    cbool is_spatial( const ParameterPTR param ) except +custom_exception_handler
    NodeCollectionPTR node_collection_array_index(NodeCollectionPTR node_collection, const long* array, unsigned long n) except +custom_exception_handler
    NodeCollectionPTR node_collection_array_index(NodeCollectionPTR node_collection, const cbool* array, unsigned long n) except +custom_exception_handler

    vector[size_t] node_collection_to_array( NodeCollectionPTR node_collection, const string& selection ) except +custom_exception_handler

    void connect_arrays( long* sources, long* targets, double* weights, double* delays, double* dendritic_delays, double* axonal_delays, const vector[string]& p_keys, double* p_values, size_t n, const string& syn_model ) except +custom_exception_handler
    vector[double] apply( const ParameterPTR param, const NodeCollectionPTR nc ) except +custom_exception_handler
    vector[double] apply( const ParameterPTR param, const Dictionary& positions ) except +custom_exception_handler

    void message( const VerbosityLevel, const string&, const string&, const string&, const size_t );


# PYNEST-NG-FUTURE: Move these global functions to nest.h?
cdef extern from "spatial.h" namespace "nest":
    vector[vector[double]] get_position( NodeCollectionPTR layer_nc ) except +custom_exception_handler
    vector[double] distance( NodeCollectionPTR layer_to_nc, NodeCollectionPTR layer_from_nc ) except +custom_exception_handler
    vector[double] distance( NodeCollectionPTR layer_nc, const vector[vector[double]]& point ) except +custom_exception_handler
    vector[double] distance( const vector[ConnectionID]& conns ) except +custom_exception_handler
    vector[vector[double]] displacement( NodeCollectionPTR layer_to_nc, NodeCollectionPTR layer_from_nc ) except +custom_exception_handler
    vector[vector[double]] displacement( NodeCollectionPTR layer_nc, const vector[vector[double]]& point ) except +custom_exception_handler

    void connect_layers( NodeCollectionPTR source_nc, NodeCollectionPTR target_nc, const Dictionary& dict ) except +custom_exception_handler
    MaskPTR create_mask( const Dictionary& mask_dict ) except +custom_exception_handler
    NodeCollectionPTR select_nodes_by_mask( const NodeCollectionPTR layer_nc, const vector[double]& anchor, const MaskPTR mask ) except +custom_exception_handler
    cbool inside(const vector[double]& point, const MaskPTR mask ) except +custom_exception_handler
    MaskPTR intersect_mask( const MaskPTR mask1, const MaskPTR mask2 ) except +custom_exception_handler
    MaskPTR union_mask( const MaskPTR mask1, const MaskPTR mask2 ) except +custom_exception_handler
    MaskPTR minus_mask( const MaskPTR mask1, const MaskPTR mask2 ) except +custom_exception_handler

    void dump_layer_nodes(const NodeCollectionPTR layer_nc, const string& filename)
    void dump_layer_connections(const NodeCollectionPTR source_layer,
                                const NodeCollectionPTR target_layer,
                                const string& synapse_model,
                                const string& filename) except +custom_exception_handler
