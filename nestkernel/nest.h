/*
 *  nest.h
 *
 *  This file is part of NEST.
 *
 *  Copyright (C) 2004 The NEST Initiative
 *
 *  NEST is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  NEST is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with NEST.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef NEST_H
#define NEST_H

#include <cstdint>
#include <deque>
#include <iostream>
#include <map>
#include <string>
#include <vector>

// Includes from libnestutil:
#include "dictionary.h"
#include "logging.h"
// Includes from nestkernel:
#include "connection_id.h"
#include "generic_factory.h"
#include "generic_factory_impl.h"
#include "logging_manager.h"
#include "mask.h"
#include "node_collection.h"
#include "parameter.h"
#include "random_generators.h"

namespace boost
{
class any;
}  // namespace boost

namespace nest
{

/**
 * Register connection model (i.e. an instance of a class inheriting from `Connection`).
 */
template < template < typename > class ConnectorModelT >
void register_connection_model( const std::string& name );

void init_nest( int* argc, char** argv[] );
void shutdown_nest( int exitcode );

void install_module( const std::string& module_name );

void reset_kernel();

void enable_structural_plasticity();
void disable_structural_plasticity();

void register_logger_client( const deliver_logging_event_ptr client_callback );

std::string print_nodes_to_string();

std::string pprint_to_string( NodeCollectionPTR nc );

size_t nc_size( NodeCollectionPTR nc );

void set_kernel_status( const Dictionary& dict );
Dictionary get_kernel_status();

Dictionary get_nc_status( NodeCollectionPTR node_collection );
void set_nc_status( NodeCollectionPTR nc, std::vector< Dictionary >& params );

void set_node_status( const size_t node_id, const Dictionary& dict );
Dictionary get_node_status( const size_t node_id );

void set_connection_status( const std::deque< ConnectionID >& conns, const Dictionary& dict );
void set_connection_status( const std::deque< ConnectionID >& conns, const std::vector< Dictionary >& dicts );
std::vector< Dictionary > get_connection_status( const std::deque< ConnectionID >& conns );

NodeCollectionPTR slice_nc( const NodeCollectionPTR nc, long start, long stop, long step );

NodeCollectionPTR create( const std::string& model_name, const size_t n );
NodeCollectionPTR create_spatial( const Dictionary& layer_dict );

NodeCollectionPTR make_nodecollection( const std::vector< size_t >& node_ids );

NodeCollectionPTR get_nodes( const Dictionary& dict, const bool local_only );
long find( const NodeCollectionPTR nc, size_t node_id );
Dictionary get_metadata( const NodeCollectionPTR nc );

bool equal( const NodeCollectionPTR lhs, const NodeCollectionPTR rhs );
bool contains( const NodeCollectionPTR nc, const size_t node_id );

/**
 * Register node model (i.e. an instance of a class inheriting from `Node`).
 */
template < typename NodeModelT >
void register_node_model( const std::string& name, std::string deprecation_info = std::string() );

void print_nodes_to_stream( std::ostream& out = std::cout );

RngPtr get_rank_synced_rng();
RngPtr get_vp_synced_rng( size_t tid );
RngPtr get_vp_specific_rng( size_t tid );

void set_kernel_status( const Dictionary& dict );
Dictionary get_kernel_status();

/**
 * Create bipartite connections.
 */
void connect( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& connectivity,
  const std::vector< Dictionary >& synapse_params );

/**
 * Create tripartite connections
 *
 * @note `synapse_specs` is dictionary `{"primary": <syn_spec>, "third_in": <syn_spec>, "third_out": <syn_spec>}`; all
 * entries are optional.
 */
void connect_tripartite( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  NodeCollectionPTR third,
  const Dictionary& connectivity,
  const Dictionary& third_connectivity,
  const std::map< std::string, std::vector< Dictionary > >& synapse_specs );

/**
 * @brief Connect arrays of node IDs one-to-one
 *
 * Connects an array of sources to an array of targets, with weights and
 * delays from specified arrays, using the one-to-one
 * rule. Additional synapse parameters can be specified with p_keys and p_values.
 * Sources, targets, weights, delays, and receptor types are given
 * as pointers to the first element. All arrays must have the same length,
 * n. Weights, delays, and receptor types can be unspecified by passing a
 * nullptr.
 *
 * The p_keys vector contains keys of additional synapse parameters, with
 * associated values in the flat array p_values. If there are n sources and targets,
 * and M additional synapse parameters, p_keys has a size of M, and the p_values array
 * has length of M*n.
 */
void connect_arrays( const long* sources,
  const long* targets,
  const double* weights,
  const double* delays,
  const double* dendritic_delays,
  const double* axonal_delays,
  const std::vector< std::string >& p_keys,
  const double* p_values,
  size_t n,
  const std::string& syn_model );

void connect_sonata( const Dictionary& graph_specs, const long hyperslab_size );

/**
 * Disconnect nodes.
 *
 * @param connectivity Must be one-to-one or all-to-all.
 * @param synapse_params Can contain only a synapse model to limit disconnection to that model. Must be vector of length
 * 1, but is still passed as vector for compatibility with ConnBuilder constructor.
 */
void disconnect( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& connectivity,
  const std::vector< Dictionary >& synapse_params );

/**
 * Disconnect specific connections.
 *
 * Disconnect all connections speficied.
 *
 * @note It is the caller's responsibility to ensure that the connections are valid.
 */
void disconnect( const std::deque< ConnectionID >& conns );

std::vector< std::deque< ConnectionID > > get_connections( const Dictionary& dict );

void simulate( const double t );

/**
 * @fn run(const double& time)
 * @brief Run a partial simulation for `time` ms
 *
 * Runs a partial simulation for `time` ms
 * after a call to prepare() and before a cleanup().
 * Can be called multiple times between a prepare()/cleanup()
 * pair to divide a simulation into multiple pieces with access
 * to the API in between.
 *
 * Thus, simulate(t) = prepare(); run(t/2); run(t/2); cleanup()
 *
 * @see prepare()
 * @see cleanup()
 */
void run( const double t );

/**
 * @fn prepare()
 * @brief do calibrations for network, open files, ... before run()
 *
 * Prepares a simulation before calling any number of run(t_n)
 * calls to actually run the simulation
 *
 * @see run()
 * @see cleanup()
 */
void prepare();

/**
 * @fn cleanup()
 * @brief do cleanup after a simulation, such as closing files
 *
 * Do cleanup to end a simulation using run() commands.
 * After calling cleanup(), further run() calls must only happen
 * after another call to prepare()
 *
 * @see run()
 * @see prepare()
 */
void cleanup();

/**
 * Force synchronization of MPI processes.
 */
void synchronize();

//! Create a stream in the event_stream stimulation backend and return its id.
long create_event_stream( const Dictionary& params );

//! True if event streams exist; PyNEST then simulates without the GIL.
bool has_event_streams();

/**
 * Push events into a stream. Thread-safe, also while the simulation runs.
 *
 * Times and clock are in us; on is non-zero for ON events; a negative clock means unknown.
 */
void push_event_stream_events( long stream_id,
  const uint64_t* t,
  const uint16_t* x,
  const uint16_t* y,
  const uint8_t* on,
  size_t n,
  int64_t clock );

void set_event_stream_status( long stream_id, const Dictionary& params );
Dictionary get_event_stream_status( long stream_id );

/**
 * Create a new Mask object using the mask factory.
 * @param name Mask type to create.
 * @param d    Dictionary with parameters specific for this mask type.
 * @returns dynamically allocated new Mask object.
 */
MaskPTR create_mask( const std::string& name, const Dictionary& d );

void copy_model( const std::string& oldmodname, const std::string& newmodname, const Dictionary& dict );

void set_model_defaults( const std::string& model_name, const Dictionary& );
Dictionary get_model_defaults( const std::string& model_name );

ParameterPTR create_parameter( const any_type& );
ParameterPTR create_parameter( const double );
ParameterPTR create_parameter( const long );
ParameterPTR create_parameter( const Dictionary& param_dict );
ParameterPTR create_parameter( const std::string& name, const Dictionary& d );

using ParameterFactory = GenericFactory< Parameter >;
using MaskFactory = GenericFactory< AbstractMask >;
using MaskCreatorFunction = MaskFactory::CreatorFunction;

ParameterFactory& parameter_factory_();
MaskFactory& mask_factory_();

double get_value( const ParameterPTR param );
bool is_spatial( const ParameterPTR param );

std::vector< double > apply( const ParameterPTR param, const NodeCollectionPTR nc );
std::vector< double > apply( const ParameterPTR param, const Dictionary& positions );

NodeCollectionPTR node_collection_array_index( NodeCollectionPTR node_collection, const long* array, unsigned long n );
NodeCollectionPTR node_collection_array_index( NodeCollectionPTR node_collection, const bool* array, unsigned long n );

// for debugging and testing mostly
std::vector< size_t > node_collection_to_array( NodeCollectionPTR node_collection, const std::string& selection );

void message( const VerbosityLevel, const std::string&, const std::string&, const std::string&, const size_t );

}  // namespace nest

#endif /* NEST_H */
