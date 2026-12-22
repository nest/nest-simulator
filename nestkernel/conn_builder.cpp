/*
 *  conn_builder.cpp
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

#include "conn_builder.h"

// Includes from C++:
#include <algorithm>
#include <assert.h>
#include <cmath>
#include <iterator>
#include <memory>
#include <utility>

// Includes from libnestutil:
#include "logging.h"
// Includes from nestkernel:
#include "block_vector.h"
#include "config.h"
#include "conn_parameter.h"
#include "connection.h"
#include "connection_manager.h"
#include "connector_model.h"
#include "delay_types.h"
#include "dictionary.h"
#include "exceptions.h"
#include "kernel_manager.h"
#include "logging_manager.h"
#include "model_manager.h"
#include "mpi_manager.h"
#include "mpi_manager_impl.h"
#include "nest_names.h"
#include "nest_time.h"
#include "nest_types.h"
#include "node.h"
#include "node_manager.h"
#include "numerics.h"
#include "random_manager.h"
#include "sp_manager.h"
#include "sparse_node_array.h"
#include "vp_manager.h"


namespace nest
{
ConnBuilder::ConnBuilder( const std::string& primary_rule,
  NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : third_in_builder_( nullptr )
  , third_out_builder_( nullptr )
  , primary_builder_( kernel::manager< ConnectionManager >.get_conn_builder( primary_rule,
      sources,
      targets,
      third_out_builder_,
      conn_spec,
      syn_specs ) )
{
}

ConnBuilder::ConnBuilder( const std::string& primary_rule,
  const std::string& third_rule,
  NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  NodeCollectionPTR third,
  const Dictionary& conn_spec,
  const Dictionary& third_conn_spec,
  const std::map< std::string, std::vector< Dictionary > >& syn_specs )
  : third_in_builder_( new ThirdInBuilder( sources,
      third,
      third_conn_spec,
      const_cast< std::map< std::string, std::vector< Dictionary > >& >( syn_specs )[ names::third_in ] ) )
  , third_out_builder_( kernel::manager< ConnectionManager >.get_third_conn_builder( third_rule,
      third,
      targets,
      third_in_builder_,
      third_conn_spec,
      // const_cast here seems required, clang complains otherwise; try to clean up when Datums disappear
      const_cast< std::map< std::string, std::vector< Dictionary > >& >( syn_specs )[ names::third_out ] ) )
  , primary_builder_( kernel::manager< ConnectionManager >.get_conn_builder( primary_rule,
      sources,
      targets,
      third_out_builder_,
      conn_spec,
      const_cast< std::map< std::string, std::vector< Dictionary > >& >( syn_specs )[ names::primary ] ) )
{
}

ConnBuilder::~ConnBuilder()
{
  delete primary_builder_;
  delete third_in_builder_;
  delete third_out_builder_;
}

void
ConnBuilder::connect()
{
  primary_builder_->connect();  // triggers third_out_builder_
  if ( third_in_builder_ )
  {
    third_in_builder_->connect();
  }
}

void
ConnBuilder::disconnect()
{
  if ( third_out_builder_ )
  {
    throw KernelException( "Disconnect is not supported for connections with third factor." );
  }
  primary_builder_->disconnect();
}


BipartiteConnBuilder::BipartiteConnBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : sources_( sources )
  , targets_( targets )
  , third_out_( third_out )
  , allow_autapses_( true )
  , allow_multapses_( true )
  , make_symmetric_( false )
  , creates_symmetric_connections_( false )
  , exceptions_raised_( kernel::manager< VPManager >.get_num_threads() )
  , use_structural_plasticity_( false )
  , parameters_requiring_skipping_()
  , param_dicts_()
{
  // We only read a subset of rule-related parameters here. The property 'rule'
  // has already been taken care of in ConnectionManager::get_conn_builder() and
  // rule-specific parameters are handled by the subclass constructors.
  conn_spec.update_value< bool >( names::allow_autapses, allow_autapses_ );
  conn_spec.update_value< bool >( names::allow_multapses, allow_multapses_ );
  conn_spec.update_value< bool >( names::make_symmetric, make_symmetric_ );

  if ( make_symmetric_ and third_out_ )
  {
    throw BadProperty( "Third-factor connectivity cannot be used with 'make_symmetric == True'." );
  }

  // Synapse-specific parameters that should be skipped when we set default synapse parameters
  skip_syn_params_ = { names::weight,
    names::delay,
    names::dendritic_delay,
    names::axonal_delay,
    names::min_delay,
    names::max_delay,
    names::num_connections,
    names::synapse_model };

  default_weight_.resize( syn_specs.size() );
  default_delay_.resize( syn_specs.size() );
  default_dendritic_delay_.resize( syn_specs.size() );
  default_axonal_delay_.resize( syn_specs.size() );
  weights_.resize( syn_specs.size() );
  delays_.resize( syn_specs.size() );
  dendritic_delays_.resize( syn_specs.size() );
  axonal_delays_.resize( syn_specs.size() );
  synapse_params_.resize( syn_specs.size() );
  synapse_model_id_.resize( syn_specs.size() );
  param_dicts_.resize( syn_specs.size() );

  // loop through vector of synapse dictionaries, and set synapse parameters
  for ( size_t synapse_indx = 0; synapse_indx < syn_specs.size(); ++synapse_indx )
  {
    auto& syn_params = syn_specs[ synapse_indx ];

    set_synapse_model_( syn_params, synapse_indx );
    set_default_weight_or_delays_( syn_params, synapse_indx );

    Dictionary syn_defaults =
      kernel::manager< ModelManager >.get_connector_defaults( synapse_model_id_[ synapse_indx ] );

#ifdef HAVE_MUSIC
    // We allow music_channel as alias for receptor_type during connection setup
    syn_defaults[ names::music_channel ] = 0;
#endif

    set_synapse_params( syn_defaults, syn_params, synapse_indx );
  }

  set_structural_plasticity_parameters( syn_specs );

  // If make_symmetric_ is requested, call reset on all parameters in order
  // to check if all parameters support symmetric connections
  if ( make_symmetric_ )
  {
    reset_weights_();
    reset_delays_();
    reset_dendritic_delays_();
    reset_axonal_delays_();

    for ( auto params : synapse_params_ )
    {
      for ( auto synapse_parameter : params )
      {
        synapse_parameter.second->reset();
      }
    }
  }

  if ( not( sources_->valid() and targets_->valid() ) )
  {
    throw KernelException( "InvalidNodeCollection: sources and targets must be valid NodeCollections." );
  }
}

BipartiteConnBuilder::~BipartiteConnBuilder()
{
  for ( auto weight : weights_ )
  {
    delete weight;
  }

  for ( auto delay : delays_ )
  {
    delete delay;
  }

  for ( auto delay : dendritic_delays_ )
  {
    delete delay;
  }

  for ( auto delay : axonal_delays_ )
  {
    delete delay;
  }

  for ( auto params : synapse_params_ )
  {
    for ( auto synapse_parameter : params )
    {
      delete synapse_parameter.second;
    }
  }
}

bool
BipartiteConnBuilder::change_connected_synaptic_elements( size_t snode_id,
  size_t tnode_id,
  const size_t tid,
  int update )
{
  int local = true;

  // check whether the source is on this mpi machine
  if ( kernel::manager< NodeManager >.is_local_node_id( snode_id ) )
  {
    Node* const source = kernel::manager< NodeManager >.get_node_or_proxy( snode_id, tid );
    const size_t source_thread = source->get_thread();

    // check whether the source is on our thread
    if ( tid == source_thread )
    {
      // update the number of connected synaptic elements
      source->connect_synaptic_element( pre_synaptic_element_name_, update );
    }
  }

  // check whether the target is on this mpi machine
  if ( not kernel::manager< NodeManager >.is_local_node_id( tnode_id ) )
  {
    local = false;
  }
  else
  {
    Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
    const size_t target_thread = target->get_thread();
    // check whether the target is on our thread
    if ( tid != target_thread )
    {
      local = false;
    }
    else
    {
      // update the number of connected synaptic elements
      target->connect_synaptic_element( post_synaptic_element_name_, update );
    }
  }

  return local;
}

//! Return true if rule allows creation of symmetric connectivity
bool
nest::BipartiteConnBuilder::supports_symmetric() const
{
  return false;
}

void
BipartiteConnBuilder::connect()
{
  // We test here, and not in the ConnBuilder constructor, so the derived
  // classes are fully constructed when the test is executed
  for ( auto synapse_model_id : synapse_model_id_ )
  {
    const ConnectorModel& synapse_model =
      kernel::manager< ModelManager >.get_connection_model( synapse_model_id, /* thread */ 0 );
    const bool requires_symmetric = synapse_model.has_property( ConnectionModelProperties::REQUIRES_SYMMETRIC );

    if ( requires_symmetric and not( is_symmetric() or make_symmetric_ ) )
    {
      throw BadProperty(
        "Connections with this synapse model can only be created as "
        "one-to-one connections with \"make_symmetric\" set to true "
        "or as all-to-all connections with equal source and target "
        "populations and default or scalar parameters." );
    }
  }

  if ( make_symmetric_ and not supports_symmetric() )
  {
    throw NotImplemented( "This connection rule does not support symmetric connections." );
  }

  if ( use_structural_plasticity_ )
  {
    if ( make_symmetric_ )
    {
      throw NotImplemented( "Symmetric connections are not supported in combination with structural plasticity." );
    }
    sp_connect_();
  }
  else
  {
    connect_();
    if ( make_symmetric_ and not creates_symmetric_connections_ )
    {
      // call reset on all parameters
      reset_weights_();
      reset_delays_();
      reset_dendritic_delays_();
      reset_axonal_delays_();

      for ( auto params : synapse_params_ )
      {
        for ( auto synapse_parameter : params )
        {
          synapse_parameter.second->reset();
        }
      }

      std::swap( sources_, targets_ );
      connect_();
      std::swap( sources_, targets_ );  // re-establish original state
    }
  }
  // check if any exceptions have been raised
  for ( auto eptr : exceptions_raised_ )
  {
    if ( eptr )
    {
      std::rethrow_exception( eptr );
    }
  }
}

void
BipartiteConnBuilder::disconnect()
{
  if ( use_structural_plasticity_ )
  {
    sp_disconnect_();
  }
  else
  {
    disconnect_();
  }

  // check if any exceptions have been raised
  for ( auto eptr : exceptions_raised_ )
  {
    if ( eptr )
    {
      std::rethrow_exception( eptr );
    }
  }
}

void
BipartiteConnBuilder::update_param_dict_( size_t snode_id,
  Node& target,
  size_t target_thread,
  RngPtr rng,
  size_t synapse_indx )
{
  assert(
    kernel::manager< VPManager >.get_num_threads() == static_cast< size_t >( param_dicts_[ synapse_indx ].size() ) );

  for ( auto synapse_parameter : synapse_params_[ synapse_indx ] )
  {
    if ( synapse_parameter.second->provides_long() )
    {
      param_dicts_[ synapse_indx ][ target_thread ][ synapse_parameter.first ] =
        synapse_parameter.second->value_int( target_thread, rng, snode_id, &target );
    }
    else
    {
      param_dicts_[ synapse_indx ][ target_thread ][ synapse_parameter.first ] =
        synapse_parameter.second->value_double( target_thread, rng, snode_id, &target );
    }
  }
}

void
BipartiteConnBuilder::single_connect_( size_t snode_id, Node& target, size_t target_thread, RngPtr rng )
{
  if ( this->requires_proxies() and not target.has_proxies() )
  {
    throw IllegalConnection( "Cannot use this rule to connect to nodes without proxies (usually devices)." );
  }

  for ( size_t synapse_indx = 0; synapse_indx < synapse_params_.size(); ++synapse_indx )
  {
    update_param_dict_( snode_id, target, target_thread, rng, synapse_indx );

    double delay = numerics::nan;
    double dendritic_delay = numerics::nan;
    double axonal_delay = numerics::nan;
    double weight = numerics::nan;

    if ( not default_delay_[ synapse_indx ] )
    {
      delay = delays_[ synapse_indx ]->value_double( target_thread, rng, snode_id, &target );
    }
    if ( not default_dendritic_delay_[ synapse_indx ] )
    {
      dendritic_delay = dendritic_delays_[ synapse_indx ]->value_double( target_thread, rng, snode_id, &target );
    }
    if ( not default_axonal_delay_[ synapse_indx ] )
    {
      axonal_delay = axonal_delays_[ synapse_indx ]->value_double( target_thread, rng, snode_id, &target );
    }
    if ( not default_weight_[ synapse_indx ] )
    {
      weight = weights_[ synapse_indx ]->value_double( target_thread, rng, snode_id, &target );
    }

    kernel::manager< ConnectionManager >.connect( snode_id,
      &target,
      target_thread,
      synapse_model_id_[ synapse_indx ],
      param_dicts_[ synapse_indx ][ target_thread ],
      delay,
      dendritic_delay,
      axonal_delay,
      weight );
  }

  // We connect third-party only once per source-target pair, not per collocated synapse type
  if ( third_out_ )
  {
    third_out_->third_connect( snode_id, target );
  }
}

void
BipartiteConnBuilder::set_synaptic_element_names( const std::string& pre_name, const std::string& post_name )
{
  if ( pre_name.empty() or post_name.empty() )
  {
    throw BadProperty( "synaptic element names cannot be empty." );
  }

  pre_synaptic_element_name_ = pre_name;
  post_synaptic_element_name_ = post_name;

  use_structural_plasticity_ = true;
}

bool
BipartiteConnBuilder::all_parameters_scalar_() const
{
  bool all_scalar = true;

  for ( auto weight : weights_ )
  {
    if ( weight )
    {
      all_scalar = all_scalar and weight->is_scalar();
    }
  }

  for ( auto delay : delays_ )
  {
    if ( delay )
    {
      all_scalar = all_scalar and delay->is_scalar();
    }
  }

  for ( auto delay : dendritic_delays_ )
  {
    if ( delay )
    {
      all_scalar = all_scalar and delay->is_scalar();
    }
  }

  for ( auto delay : axonal_delays_ )
  {
    if ( delay )
    {
      all_scalar = all_scalar and delay->is_scalar();
    }
  }

  for ( auto params : synapse_params_ )
  {
    for ( auto synapse_parameter : params )
    {
      all_scalar = all_scalar and synapse_parameter.second->is_scalar();
    }
  }

  return all_scalar;
}

void
nest::BipartiteConnBuilder::sp_connect_()
{
  throw NotImplemented( "This connection rule is not implemented for structural plasticity." );
}

void
nest::BipartiteConnBuilder::disconnect_()
{
  throw NotImplemented( "This disconnection rule is not implemented." );
}

void
nest::BipartiteConnBuilder::sp_disconnect_()
{
  throw NotImplemented( "This connection rule is not implemented for structural plasticity." );
}

bool
BipartiteConnBuilder::loop_over_targets_() const
{
  return targets_->size() < kernel::manager< NodeManager >.size() or not targets_->is_range()
    or parameters_requiring_skipping_.size() > 0;
}

void
BipartiteConnBuilder::set_synapse_model_( const Dictionary& syn_params, size_t synapse_indx )
{
  const std::string syn_name = syn_params.known( names::synapse_model )
    ? syn_params.get< std::string >( names::synapse_model )
    : std::string( "static_synapse" );

  // The following call will throw "UnknownSynapseType" if syn_name is not naming a known model
  const size_t synapse_model_id = kernel::manager< ModelManager >.get_synapse_model_id( syn_name );
  synapse_model_id_[ synapse_indx ] = synapse_model_id;

  // We need to make sure that Connect can process all synapse parameters specified.
  const ConnectorModel& synapse_model =
    kernel::manager< ModelManager >.get_connection_model( synapse_model_id, /* thread */ 0 );
  synapse_model.check_synapse_params( syn_params );
}

void
BipartiteConnBuilder::set_default_weight_or_delays_( const Dictionary& syn_params, size_t synapse_indx )
{
  Dictionary syn_defaults = kernel::manager< ModelManager >.get_connector_defaults( synapse_model_id_[ synapse_indx ] );

  // All synapse models have the possibility to set the delay, but some have
  // homogeneous weights, hence it should be possible to set the delay without the weight.
  default_weight_[ synapse_indx ] = not syn_params.known( names::weight );

  // Based on the synapse type, it must not be allowed to specify either the total delay or axonal or dendritic delay.
  kernel::manager< ModelManager >.check_valid_default_delay_parameters( synapse_model_id_[ synapse_indx ], syn_params );

  default_delay_[ synapse_indx ] = not syn_params.known( names::delay );
  default_dendritic_delay_[ synapse_indx ] = not syn_params.known( names::dendritic_delay );
  default_axonal_delay_[ synapse_indx ] = not syn_params.known( names::axonal_delay );

  if ( not default_weight_[ synapse_indx ] )
  {
    weights_[ synapse_indx ] = syn_params.known( names::weight )
      ? ConnParameter::create( syn_params.at( names::weight ), kernel::manager< VPManager >.get_num_threads() )
      : ConnParameter::create( syn_defaults[ names::weight ], kernel::manager< VPManager >.get_num_threads() );
    register_parameters_requiring_skipping_( *weights_[ synapse_indx ] );
  }

  if ( not default_delay_[ synapse_indx ] )
  {
    delays_[ synapse_indx ] = syn_params.known( names::delay )
      ? ConnParameter::create( syn_params.at( names::delay ), kernel::manager< VPManager >.get_num_threads() )
      : ConnParameter::create( syn_defaults[ names::delay ], kernel::manager< VPManager >.get_num_threads() );
    register_parameters_requiring_skipping_( *delays_[ synapse_indx ] );
  }

  if ( not default_dendritic_delay_[ synapse_indx ] )
  {
    dendritic_delays_[ synapse_indx ] = syn_params.known( names::dendritic_delay )
      ? ConnParameter::create( syn_params.at( names::dendritic_delay ), kernel::manager< VPManager >.get_num_threads() )
      : ConnParameter::create( syn_defaults[ names::dendritic_delay ], kernel::manager< VPManager >.get_num_threads() );
    register_parameters_requiring_skipping_( *dendritic_delays_[ synapse_indx ] );
  }

  if ( not default_axonal_delay_[ synapse_indx ] )
  {
    axonal_delays_[ synapse_indx ] = syn_params.known( names::axonal_delay )
      ? ConnParameter::create( syn_params.at( names::axonal_delay ), kernel::manager< VPManager >.get_num_threads() )
      : ConnParameter::create( syn_defaults[ names::axonal_delay ], kernel::manager< VPManager >.get_num_threads() );
    register_parameters_requiring_skipping_( *axonal_delays_[ synapse_indx ] );
  }
}

void
BipartiteConnBuilder::set_synapse_params( const Dictionary& syn_defaults,
  const Dictionary& syn_params,
  size_t synapse_indx )
{
  for ( [[maybe_unused]] const auto& [ param_name, unused ] : syn_defaults )
  {
    if ( skip_syn_params_.find( param_name ) != skip_syn_params_.end() )
    {
      continue;  // weight, delay or other not-settable parameter
    }

    if ( syn_params.known( param_name ) )
    {
      synapse_params_[ synapse_indx ][ param_name ] =
        ConnParameter::create( syn_params.at( param_name ), kernel::manager< VPManager >.get_num_threads() );
      register_parameters_requiring_skipping_( *synapse_params_[ synapse_indx ][ param_name ] );
    }
  }

  // Now create dictionary with dummy values that we will use to pass settings to the synapses created. We
  // create it here once to avoid re-creating the object over and over again.
  for ( size_t tid = 0; tid < kernel::manager< VPManager >.get_num_threads(); ++tid )
  {
    param_dicts_[ synapse_indx ].emplace_back();

    for ( auto param : synapse_params_[ synapse_indx ] )
    {
      if ( param.second->provides_long() )
      {
        param_dicts_[ synapse_indx ][ tid ][ param.first ] = 0;
      }
      else
      {
        param_dicts_[ synapse_indx ][ tid ][ param.first ] = 0.0;
      }
    }
  }
}

void
BipartiteConnBuilder::set_structural_plasticity_parameters( const std::vector< Dictionary >& syn_specs )
{
  // We must check here if any syn_spec provided contains sp-related parameters
  bool have_structural_plasticity_parameters = false;
  for ( auto& syn_spec : syn_specs )
  {
    if ( syn_spec.known( names::pre_synaptic_element ) or syn_spec.known( names::post_synaptic_element ) )
    {
      have_structural_plasticity_parameters = true;
    }
  }
  if ( not have_structural_plasticity_parameters )
  {
    return;
  }

  // We now know that we have SP-parameters and can perform SP-specific checks and operations
  if ( syn_specs.size() > 1 )
  {
    throw KernelException( "Structural plasticity can only be used with a single syn_spec." );
  }

  // We know now that we only have a single syn spec and work with that in what follows.
  // We take a reference to avoid copying. This also ensures that access to the dictionary
  // elements is properly registered in the actual dictionary passed in from the Python level.
  const Dictionary& syn_spec = syn_specs[ 0 ];

  // != is the correct way to express exclusive or in C ++."xor" is bitwise.
  if ( syn_spec.known( names::pre_synaptic_element ) != syn_spec.known( names::post_synaptic_element ) )
  {
    throw BadProperty( "Structural plasticity requires both a pre- and postsynaptic element." );
  }

  pre_synaptic_element_name_ = syn_spec.get< std::string >( names::pre_synaptic_element );
  post_synaptic_element_name_ = syn_spec.get< std::string >( names::post_synaptic_element );

  use_structural_plasticity_ = true;
}

void
BipartiteConnBuilder::reset_weights_()
{
  for ( auto weight : weights_ )
  {
    if ( weight )
    {
      weight->reset();
    }
  }
}

void
BipartiteConnBuilder::reset_delays_()
{
  for ( auto delay : delays_ )
  {
    if ( delay )
    {
      delay->reset();
    }
  }
}

void
BipartiteConnBuilder::reset_dendritic_delays_()
{
  for ( auto delay : dendritic_delays_ )
  {
    if ( delay )
    {
      delay->reset();
    }
  }
}

void
BipartiteConnBuilder::reset_axonal_delays_()
{
  for ( auto delay : axonal_delays_ )
  {
    if ( delay )
    {
      delay->reset();
    }
  }
}

size_t
nest::BipartiteConnBuilder::get_synapse_model() const
{
  if ( synapse_model_id_.size() > 1 )
  {
    throw KernelException( "Can only retrieve synapse model when one synapse per connection is used." );
  }
  assert( not synapse_model_id_.empty() );
  return synapse_model_id_[ 0 ];
}

bool
nest::BipartiteConnBuilder::get_default_delay() const
{
  if ( synapse_model_id_.size() > 1 )
  {
    throw KernelException( "Can only retrieve default delay when one synapse per connection is used." );
  }
  assert( not default_delay_.empty() );
  return default_delay_[ 0 ];
}

void
nest::BipartiteConnBuilder::register_parameters_requiring_skipping_( ConnParameter& param )
{
  if ( param.is_array() )
  {
    parameters_requiring_skipping_.push_back( &param );
  }
}

void
nest::BipartiteConnBuilder::skip_conn_parameter_( size_t target_thread, size_t n_skip )
{
  for ( std::vector< ConnParameter* >::iterator it = parameters_requiring_skipping_.begin();
    it != parameters_requiring_skipping_.end();
    ++it )
  {
    ( *it )->skip( target_thread, n_skip );
  }
}

void
nest::BipartiteConnBuilder::single_disconnect_( size_t snode_id, Node& target, size_t target_thread )
{
  if ( synapse_model_id_.size() > 1 )
  {
    throw KernelException( "Can only disconnect when single element syn_spec has been used." );
  }
  kernel::manager< SPManager >.disconnect( snode_id, &target, target_thread, synapse_model_id_[ 0 ] );
}
ThirdInBuilder::ThirdInBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR third,
  const Dictionary& third_conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, third, nullptr, third_conn_spec, syn_specs )
  , source_third_gids_( kernel::manager< VPManager >.get_num_threads(), nullptr )
  , source_third_counts_( kernel::manager< VPManager >.get_num_threads(), nullptr )
{
#pragma omp parallel
  {
    const size_t thrd = kernel::manager< VPManager >.get_thread_id();
    source_third_gids_[ thrd ] = new BlockVector< SourceThirdInfo_ >();
    source_third_counts_[ thrd ] = new std::vector< size_t >( kernel::manager< MPIManager >.get_num_processes(), 0 );
  }
}

ThirdInBuilder::~ThirdInBuilder()
{
#pragma omp parallel
  {
    const size_t thrd = kernel::manager< VPManager >.get_thread_id();
    delete source_third_gids_[ thrd ];
    delete source_third_counts_[ thrd ];
  }
}

void
ThirdInBuilder::register_connection( size_t primary_source_id, size_t third_node_id )
{
  const size_t tid = kernel::manager< VPManager >.get_thread_id();
  const auto third_node_rank =
    kernel::manager< MPIManager >.get_process_id_of_vp( kernel::manager< VPManager >.node_id_to_vp( third_node_id ) );
  source_third_gids_[ tid ]->push_back( { primary_source_id, third_node_id, third_node_rank } );
  ++( ( *source_third_counts_[ tid ] )[ third_node_rank ] );
}

void
ThirdInBuilder::connect_()
{
  kernel::manager< VPManager >.assert_single_threaded();

  // count up how many source-third pairs we need to send to each rank
  const size_t num_ranks = kernel::manager< MPIManager >.get_num_processes();
  std::vector< size_t > source_third_per_rank( num_ranks, 0 );
  for ( auto stcp : source_third_counts_ )
  {
    const auto& stc = *stcp;
    for ( size_t rank = 0; rank < stc.size(); ++rank )
    {
      source_third_per_rank[ rank ] += stc[ rank ];
    }
  }

  // now find global maximum; for simplicity, we will use this to configure buffers
  std::vector< long > max_stc( num_ranks );  // MPIManager does not support size_t
  max_stc[ kernel::manager< MPIManager >.get_rank() ] =
    *std::max_element( source_third_per_rank.begin(), source_third_per_rank.end() );
  kernel::manager< MPIManager >.communicate( max_stc );
  const size_t global_max_stc = *std::max_element( max_stc.begin(), max_stc.end() );

  if ( global_max_stc == 0 )
  {
    // no rank has any any connections requiring ThirdIn connections
    return;
  }

  const size_t slots_per_rank = 2 * global_max_stc;

  // send buffer for third rank-third gid pairs
  std::vector< size_t > send_stg( num_ranks * slots_per_rank, 0 );  // send buffer

  // vector mapping destination rank to next entry in send_stg to write to
  // initialization based on example in https://en.cppreference.com/w/cpp/iterator/back_insert_iterator
  std::vector< size_t > rank_idx;
  rank_idx.reserve( num_ranks );
  std::generate_n( std::back_insert_iterator< std::vector< size_t > >( rank_idx ),
    num_ranks,
    [ rk = 0, slots_per_rank ]() mutable { return ( rk++ ) * slots_per_rank; } );

  for ( auto stgp : source_third_gids_ )
  {
    for ( auto& stg : *stgp )
    {
      const auto ix = rank_idx[ stg.third_rank ];
      send_stg[ ix ] = stg.third_gid;  // write third gid first because we need to look at it first below
      send_stg[ ix + 1 ] = stg.source_gid;
      rank_idx[ stg.third_rank ] += 2;
    }
  }

  std::vector< size_t > recv_stg( num_ranks * slots_per_rank, 0 );
  const size_t send_recv_count = sizeof( size_t ) / sizeof( unsigned int ) * slots_per_rank;

  // force to master thread for compatibility with MPI standard
#pragma omp master
  {
    kernel::manager< MPIManager >.communicate_Alltoall( send_stg, recv_stg, send_recv_count );
  }

  // Now recv_stg contains all source-third pairs where third is on current rank
  // Create connections in parallel

#pragma omp parallel
  {
    const size_t tid = kernel::manager< VPManager >.get_thread_id();
    RngPtr rng = kernel::manager< RandomManager >.get_vp_specific_rng( tid );

    for ( size_t idx = 0; idx < recv_stg.size(); idx += 2 )
    {
      const auto third_gid = recv_stg[ idx ];
      if ( third_gid == 0 )
      {
        // No more entries from this rank, jump to beginning of next rank
        // Subtract 2 because 2 is added again by the loop increment expression
        // Since slots_per_rank >= 1 by definition, idx >= 0 is ensured
        idx = ( idx / slots_per_rank + 1 ) * slots_per_rank - 2;
        continue;
      }

      if ( kernel::manager< VPManager >.is_node_id_vp_local( third_gid ) )
      {
        const auto source_gid = recv_stg[ idx + 1 ];
        assert( source_gid > 0 );
        single_connect_( source_gid, *kernel::manager< NodeManager >.get_node_or_proxy( third_gid, tid ), tid, rng );
      }
    }
  }
}

ThirdOutBuilder::ThirdOutBuilder( const NodeCollectionPTR third,
  const NodeCollectionPTR targets,
  ThirdInBuilder* third_in,
  const Dictionary& third_conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( third, targets, nullptr, third_conn_spec, syn_specs )
  , third_in_( third_in )
{
}

//! Only call third_connect() on ThirdOutBuilder
void
nest::ThirdOutBuilder::connect()
{
  assert( false );
}

ThirdBernoulliWithPoolBuilder::ThirdBernoulliWithPoolBuilder( const NodeCollectionPTR third,
  const NodeCollectionPTR targets,
  ThirdInBuilder* third_in,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : ThirdOutBuilder( third, targets, third_in, conn_spec, syn_specs )
  , p_( 1.0 )
  , random_pool_( true )
  , pool_size_( third->size() )
  , targets_per_third_( targets->size() / third->size() )
  , pools_( kernel::manager< VPManager >.get_num_threads(), nullptr )
{
  conn_spec.update_value( names::p, p_ );

  // PYTEST-NG: Consider cleaner scheme for handling size_t vs long
  long pool_size_tmp = static_cast< long >( pool_size_ );
  conn_spec.update_value( names::pool_size, pool_size_tmp );
  pool_size_ = static_cast< size_t >( pool_size_tmp );
  if ( pool_size_tmp < 1 or third->size() < pool_size_ )
  {
    throw BadProperty( "Pool size 1 ≤ pool_size ≤ size of third-factor population required" );
  }

  std::string pool_type;
  if ( conn_spec.update_value( names::pool_type, pool_type ) )
  {
    if ( pool_type == "random" )
    {
      random_pool_ = true;
    }
    else if ( pool_type == "block" )
    {
      random_pool_ = false;
    }
    else
    {
      throw BadProperty( "pool_type must be 'random' or 'block'" );
    }
  }

  if ( p_ < 0 or 1 < p_ )
  {
    throw BadProperty( "Conditional probability of third-factor connection 0 ≤ p_third_if_primary ≤ 1 required" );
  }

  if ( not( random_pool_ or ( targets->size() * pool_size_ == third->size() )
         or ( pool_size_ == 1 and targets->size() % third->size() == 0 ) ) )
  {
    throw BadProperty(
      "The sizes of target and third-factor populations and the chosen pool size do not fit."
      " If pool_size == 1, the target population size must be a multiple of the third-factor"
      " population size. For pool_size > 1, size(targets) * pool_size == size(third factor)"
      " is required. For all other cases, use random pools." );
  }

#pragma omp parallel
  {
    const size_t thrd = kernel::manager< VPManager >.get_thread_id();
    pools_[ thrd ] = new TgtPoolMap_();
  }

  if ( not random_pool_ )
  {
    // Tell every target neuron its position in the target node collection.
    // This is necessary to assign the right block pool to it.
    //
    // We cannot do this parallel with targets->local_begin() since we need to
    // count over all elements of the node collection which might be a complex
    // composition of slices with non-trivial mapping between elements and vps.
    size_t idx = 0;
    for ( auto tgt_it = targets_->begin(); tgt_it != targets_->end(); ++tgt_it )
    {
      Node* const tgt = kernel::manager< NodeManager >.get_node_or_proxy( ( *tgt_it ).node_id );
      if ( not tgt->is_proxy() )
      {
        tgt->set_tmp_nc_index( idx++ );  // must be postfix
      }
    }
  }
}

ThirdBernoulliWithPoolBuilder::~ThirdBernoulliWithPoolBuilder()
{
#pragma omp parallel
  {
    const size_t thrd = kernel::manager< VPManager >.get_thread_id();
    delete pools_[ thrd ];

    if ( not random_pool_ )
    {
      // Reset tmp_nc_index in target nodes in case a node has never been a target.
      // We do not want non-invalid values to persist beyond the lifetime of this builder.
      //
      // Here we can work in parallel since we just reset to invalid_index
      for ( auto tgt_it = targets_->thread_local_begin(); tgt_it != targets_->end(); ++tgt_it )
      {
        Node* const tgt = kernel::manager< NodeManager >.get_node_or_proxy( ( *tgt_it ).node_id, thrd );
        assert( not tgt->is_proxy() );
        tgt->set_tmp_nc_index( invalid_index );
      }
    }
  }
}

void
ThirdBernoulliWithPoolBuilder::connect_()
{
  assert( false );
}  //!< only call third_connect()

void
ThirdBernoulliWithPoolBuilder::third_connect( size_t primary_source_id, Node& primary_target )
{
  // We assume target is on this thread
  const size_t tid = kernel::manager< VPManager >.get_thread_id();
  RngPtr rng = get_vp_specific_rng( tid );

  // conditionally connect third factor
  if ( not( rng->drand() < p_ ) )
  {
    return;
  }

  // step 2, build pool if new target
  const size_t tgt_gid = primary_target.get_node_id();
  auto pool_it = pools_[ tid ]->find( tgt_gid );
  if ( pool_it == pools_[ tid ]->end() )
  {
    const auto [ new_pool_it, emplace_ok ] = pools_[ tid ]->emplace( tgt_gid, PoolType_() );
    assert( emplace_ok );

    if ( random_pool_ )
    {
      rng->stable_sample( sources_->begin(), sources_->end(), std::back_inserter( new_pool_it->second ), pool_size_ );
    }
    else
    {
      std::copy_n( sources_->begin() + get_first_pool_index_( primary_target.get_tmp_nc_index() ),
        pool_size_,
        std::back_inserter( new_pool_it->second ) );
    }
    pool_it = new_pool_it;
  }

  // select third-factor node randomly from pool for this target
  const auto third_index = pool_size_ == 1 ? 0 : rng->ulrand( pool_size_ );
  const auto third_node_id = ( pool_it->second )[ third_index ].node_id;

  single_connect_( third_node_id, primary_target, tid, rng );

  third_in_->register_connection( primary_source_id, third_node_id );
}


size_t
ThirdBernoulliWithPoolBuilder::get_first_pool_index_( const size_t target_index ) const
{
  if ( pool_size_ > 1 )
  {
    return target_index * pool_size_;
  }

  return target_index / targets_per_third_;  // intentional integer division
}


OneToOneBuilder::OneToOneBuilder( const NodeCollectionPTR sources,
  const NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{
  // make sure that target and source population have the same size
  if ( sources_->size() != targets_->size() )
  {
    throw DimensionMismatch( "Source and Target population must be of the same size." );
  }
}

bool
nest::OneToOneBuilder::supports_symmetric() const
{
  return true;
}

bool
nest::OneToOneBuilder::requires_proxies() const
{
  return false;
}


void
OneToOneBuilder::connect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      if ( loop_over_targets_() )
      {
        // A more efficient way of doing this might be to use NodeCollection's local_begin(). For this to work we
        // would need to change some of the logic, sources and targets might not be on the same process etc., so
        // therefore we are not doing it at the moment. This also applies to other ConnBuilders below.
        NodeCollection::const_iterator target_it = targets_->begin();
        NodeCollection::const_iterator source_it = sources_->begin();
        for ( ; target_it < targets_->end(); ++target_it, ++source_it )
        {
          assert( source_it < sources_->end() );

          const size_t snode_id = ( *source_it ).node_id;
          const size_t tnode_id = ( *target_it ).node_id;

          if ( snode_id == tnode_id and not allow_autapses_ )
          {
            continue;
          }

          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          if ( target->is_proxy() )
          {
            // skip array parameters handled in other virtual processes
            skip_conn_parameter_( tid );
            continue;
          }

          single_connect_( snode_id, *target, tid, rng );
        }
      }
      else
      {
        const SparseNodeArray& local_nodes = kernel::manager< NodeManager >.get_local_nodes( tid );
        SparseNodeArray::const_iterator n;
        for ( n = local_nodes.begin(); n != local_nodes.end(); ++n )
        {
          Node* target = n->get_node();

          const size_t tnode_id = n->get_node_id();
          const long lid = targets_->get_nc_index( tnode_id );
          if ( lid < 0 )  // Is local node in target list?
          {
            continue;
          }

          // one-to-one, thus we can use target idx for source as well
          const size_t snode_id = ( *sources_ )[ lid ];
          if ( not allow_autapses_ and snode_id == tnode_id )
          {
            // no skipping required / possible,
            // as we iterate only over local nodes
            continue;
          }
          single_connect_( snode_id, *target, tid, rng );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
OneToOneBuilder::disconnect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      NodeCollection::const_iterator target_it = targets_->begin();
      NodeCollection::const_iterator source_it = sources_->begin();
      for ( ; target_it < targets_->end(); ++target_it, ++source_it )
      {
        assert( source_it < sources_->end() );

        const size_t tnode_id = ( *target_it ).node_id;
        const size_t snode_id = ( *source_it ).node_id;

        // check whether the target is on this mpi machine
        if ( not kernel::manager< NodeManager >.is_local_node_id( tnode_id ) )
        {
          // Disconnecting: no parameter skipping required
          continue;
        }

        Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
        const size_t target_thread = target->get_thread();

        // check whether the target is a proxy
        if ( target->is_proxy() )
        {
          // Disconnecting: no parameter skipping required
          continue;
        }
        single_disconnect_( snode_id, *target, target_thread );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
OneToOneBuilder::sp_connect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      NodeCollection::const_iterator target_it = targets_->begin();
      NodeCollection::const_iterator source_it = sources_->begin();
      for ( ; target_it < targets_->end(); ++target_it, ++source_it )
      {
        assert( source_it < sources_->end() );

        const size_t snode_id = ( *source_it ).node_id;
        const size_t tnode_id = ( *target_it ).node_id;

        if ( snode_id == tnode_id and not allow_autapses_ )
        {
          continue;
        }

        if ( not change_connected_synaptic_elements( snode_id, tnode_id, tid, 1 ) )
        {
          skip_conn_parameter_( tid );
          continue;
        }
        Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
        const size_t target_thread = target->get_thread();

        single_connect_( snode_id, *target, target_thread, rng );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
OneToOneBuilder::sp_disconnect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      NodeCollection::const_iterator target_it = targets_->begin();
      NodeCollection::const_iterator source_it = sources_->begin();
      for ( ; target_it < targets_->end(); ++target_it, ++source_it )
      {
        assert( source_it < sources_->end() );

        const size_t snode_id = ( *source_it ).node_id;
        const size_t tnode_id = ( *target_it ).node_id;

        if ( not change_connected_synaptic_elements( snode_id, tnode_id, tid, -1 ) )
        {
          continue;
        }

        Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
        const size_t target_thread = target->get_thread();

        single_disconnect_( snode_id, *target, target_thread );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

bool
nest::AllToAllBuilder::is_symmetric() const
{
  return nest::AllToAllBuilder::sources_ == nest::AllToAllBuilder::targets_
    and nest::AllToAllBuilder::all_parameters_scalar_();
}

bool
nest::AllToAllBuilder::requires_proxies() const
{
  return false;
}

void
AllToAllBuilder::connect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      if ( loop_over_targets_() )
      {
        NodeCollection::const_iterator target_it = targets_->begin();
        for ( ; target_it < targets_->end(); ++target_it )
        {
          const size_t tnode_id = ( *target_it ).node_id;
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          if ( target->is_proxy() )
          {
            skip_conn_parameter_( tid, sources_->size() );
            continue;
          }

          inner_connect_( tid, rng, target, tnode_id, true );
        }
      }
      else
      {
        const SparseNodeArray& local_nodes = kernel::manager< NodeManager >.get_local_nodes( tid );
        SparseNodeArray::const_iterator n;
        for ( n = local_nodes.begin(); n != local_nodes.end(); ++n )
        {
          const size_t tnode_id = n->get_node_id();

          // Is the local node in the targets list?
          if ( targets_->get_nc_index( tnode_id ) < 0 )
          {
            continue;
          }

          inner_connect_( tid, rng, n->get_node(), tnode_id, false );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
AllToAllBuilder::inner_connect_( const int tid, RngPtr rng, Node* target, size_t tnode_id, bool skip )
{
  const size_t target_thread = target->get_thread();

  // check whether the target is on our thread
  if ( static_cast< size_t >( tid ) != target_thread )
  {
    if ( skip )
    {
      skip_conn_parameter_( tid, sources_->size() );
    }
    return;
  }

  NodeCollection::const_iterator source_it = sources_->begin();
  for ( ; source_it < sources_->end(); ++source_it )
  {
    const size_t snode_id = ( *source_it ).node_id;

    if ( not allow_autapses_ and snode_id == tnode_id )
    {
      if ( skip )
      {
        skip_conn_parameter_( target_thread );
      }
      continue;
    }

    single_connect_( snode_id, *target, target_thread, rng );
  }
}

void
AllToAllBuilder::sp_connect_()
{
#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();
    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      NodeCollection::const_iterator target_it = targets_->begin();
      for ( ; target_it < targets_->end(); ++target_it )
      {
        const size_t tnode_id = ( *target_it ).node_id;

        NodeCollection::const_iterator source_it = sources_->begin();
        for ( ; source_it < sources_->end(); ++source_it )
        {
          const size_t snode_id = ( *source_it ).node_id;

          if ( not allow_autapses_ and snode_id == tnode_id )
          {
            skip_conn_parameter_( tid );
            continue;
          }
          if ( not change_connected_synaptic_elements( snode_id, tnode_id, tid, 1 ) )
          {
            skip_conn_parameter_( tid, sources_->size() );
            continue;
          }
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          const size_t target_thread = target->get_thread();
          single_connect_( snode_id, *target, target_thread, rng );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
AllToAllBuilder::disconnect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      NodeCollection::const_iterator target_it = targets_->begin();
      for ( ; target_it < targets_->end(); ++target_it )
      {
        const size_t tnode_id = ( *target_it ).node_id;

        // check whether the target is on this mpi machine
        if ( not kernel::manager< NodeManager >.is_local_node_id( tnode_id ) )
        {
          // Disconnecting: no parameter skipping required
          continue;
        }

        Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
        const size_t target_thread = target->get_thread();

        // check whether the target is a proxy
        if ( target->is_proxy() )
        {
          // Disconnecting: no parameter skipping required
          continue;
        }

        NodeCollection::const_iterator source_it = sources_->begin();
        for ( ; source_it < sources_->end(); ++source_it )
        {
          const size_t snode_id = ( *source_it ).node_id;
          single_disconnect_( snode_id, *target, target_thread );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
AllToAllBuilder::sp_disconnect_()
{
#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      NodeCollection::const_iterator target_it = targets_->begin();
      for ( ; target_it < targets_->end(); ++target_it )
      {
        const size_t tnode_id = ( *target_it ).node_id;

        NodeCollection::const_iterator source_it = sources_->begin();
        for ( ; source_it < sources_->end(); ++source_it )
        {
          const size_t snode_id = ( *source_it ).node_id;

          if ( not change_connected_synaptic_elements( snode_id, tnode_id, tid, -1 ) )
          {
            // Disconnecting: no parameter skipping required
            continue;
          }
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          const size_t target_thread = target->get_thread();
          single_disconnect_( snode_id, *target, target_thread );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

FixedInDegreeBuilder::FixedInDegreeBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{
  // check for potential errors
  const size_t n_sources = sources_->size();
  if ( n_sources == 0 )
  {
    throw BadProperty( "Source array must not be empty." );
  }
  auto indegree = conn_spec.at( names::indegree );
  if ( std::holds_alternative< std::shared_ptr< Parameter > >( indegree ) )
  {
    indegree_ = std::get< ParameterPTR >( indegree );
    // TODO: Checks of parameter range
  }
  else
  {
    // Assume indegree is a scalar
    const long indegree_long = conn_spec.get< long >( names::indegree );
    if ( indegree_long < 0 )
    {
      throw BadProperty( "Indegree cannot be less than zero." );
    }

    indegree_ = ParameterPTR( new ConstantParameter( indegree_long ) );

    // verify that indegree is not larger than source population if multapses are disabled
    if ( not allow_multapses_ )
    {
      const size_t indegree_size = static_cast< size_t >( indegree_long );
      if ( indegree_size > n_sources )
      {
        throw BadProperty( "Indegree cannot be larger than population size." );
      }
      else if ( indegree_size == n_sources )
      {
        LOG( VerbosityLevel::WARNING,
          "FixedInDegreeBuilder::connect",
          "Multapses and autapses prohibited. When the sources and the targets "
          "have a non-empty intersection, the connect algorithm will enter an infinite loop." );
        return;
      }

      if ( indegree_size > 0.9 * n_sources )
      {
        LOG( VerbosityLevel::WARNING,
          "FixedInDegreeBuilder::connect",
          "Multapses are prohibited and you request more than 90% connectivity. Expect long connecting times!" );
      }
    }  // if (not allow_multapses_ )
  }
}

void
FixedInDegreeBuilder::connect_()
{

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      if ( loop_over_targets_() )
      {
        NodeCollection::const_iterator target_it = targets_->begin();
        for ( ; target_it < targets_->end(); ++target_it )
        {
          const size_t tnode_id = ( *target_it ).node_id;
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );

          const long indegree_value = std::round( indegree_->value( rng, target ) );
          if ( target->is_proxy() )
          {
            // skip array parameters handled in other virtual processes
            skip_conn_parameter_( tid, indegree_value );
            continue;
          }

          inner_connect_( tid, rng, target, tnode_id, true, indegree_value );
        }
      }
      else
      {
        const SparseNodeArray& local_nodes = kernel::manager< NodeManager >.get_local_nodes( tid );
        SparseNodeArray::const_iterator n;
        for ( n = local_nodes.begin(); n != local_nodes.end(); ++n )
        {
          const size_t tnode_id = n->get_node_id();

          // Is the local node in the targets list?
          if ( targets_->get_nc_index( tnode_id ) < 0 )
          {
            continue;
          }
          auto source = n->get_node();
          const long indegree_value = std::round( indegree_->value( rng, source ) );

          inner_connect_( tid, rng, source, tnode_id, false, indegree_value );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

void
FixedInDegreeBuilder::inner_connect_( const int tid,
  RngPtr rng,
  Node* target,
  size_t tnode_id,
  bool skip,
  long indegree_value )
{
  const size_t target_thread = target->get_thread();

  // check whether the target is on our thread
  if ( static_cast< size_t >( tid ) != target_thread )
  {
    // skip array parameters handled in other virtual processes
    if ( skip )
    {
      skip_conn_parameter_( tid, indegree_value );
    }
    return;
  }

  std::set< long > ch_ids;
  long n_rnd = sources_->size();

  for ( long j = 0; j < indegree_value; ++j )
  {
    unsigned long s_id;
    size_t snode_id;
    bool skip_autapse = false;
    bool skip_multapse = false;

    do
    {
      s_id = rng->ulrand( n_rnd );
      snode_id = ( *sources_ )[ s_id ];
      skip_autapse = not allow_autapses_ and snode_id == tnode_id;
      skip_multapse = not allow_multapses_ and ch_ids.find( s_id ) != ch_ids.end();
    } while ( skip_autapse or skip_multapse );

    if ( not allow_multapses_ )
    {
      ch_ids.insert( s_id );
    }

    single_connect_( snode_id, *target, target_thread, rng );
  }
}

FixedOutDegreeBuilder::FixedOutDegreeBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{
  // check for potential errors
  long n_targets = static_cast< long >( targets_->size() );
  if ( n_targets == 0 )
  {
    throw BadProperty( "Target array must not be empty." );
  }
  auto outdegree = conn_spec.at( names::outdegree );
  if ( std::holds_alternative< std::shared_ptr< Parameter > >( outdegree ) )
  {
    outdegree_ = std::get< ParameterPTR >( outdegree );
    // TODO: Checks of parameter range
  }
  else
  {
    // Assume outdegree is a scalar
    const long value = conn_spec.get< long >( names::outdegree );
    outdegree_ = ParameterPTR( new ConstantParameter( value ) );

    // verify that outdegree is not larger than target population if multapses
    // are disabled
    if ( not allow_multapses_ )
    {
      if ( value > n_targets )
      {
        throw BadProperty( "Outdegree cannot be larger than population size." );
      }
      else if ( value == n_targets and not allow_autapses_ )
      {
        LOG( VerbosityLevel::WARNING,
          "FixedOutDegreeBuilder::connect",
          "Multapses and autapses prohibited. When the sources and the targets "
          "have a non-empty intersection, the connect algorithm will enter an infinite loop." );
        return;
      }

      if ( value > 0.9 * n_targets )
      {
        LOG( VerbosityLevel::WARNING,
          "FixedOutDegreeBuilder::connect",
          "Multapses are prohibited and you request more than 90% connectivity. Expect long connecting times!" );
      }
    }

    if ( value < 0 )
    {
      throw BadProperty( "Outdegree cannot be less than zero." );
    }
  }
}

void
FixedOutDegreeBuilder::connect_()
{
  // get global rng that is tested for synchronization for all threads
  RngPtr grng = get_rank_synced_rng();

  NodeCollection::const_iterator source_it = sources_->begin();
  for ( ; source_it < sources_->end(); ++source_it )
  {
    const size_t snode_id = ( *source_it ).node_id;

    std::set< long > ch_ids;
    std::vector< size_t > tgt_ids_;
    const long n_rnd = targets_->size();

    Node* source_node = kernel::manager< NodeManager >.get_node_or_proxy( snode_id );
    const long outdegree_value = std::round( outdegree_->value( grng, source_node ) );
    for ( long j = 0; j < outdegree_value; ++j )
    {
      unsigned long t_id;
      size_t tnode_id;
      bool skip_autapse = false;
      bool skip_multapse = false;

      do
      {
        t_id = grng->ulrand( n_rnd );
        tnode_id = ( *targets_ )[ t_id ];
        skip_autapse = not allow_autapses_ and tnode_id == snode_id;
        skip_multapse = not allow_multapses_ and ch_ids.find( t_id ) != ch_ids.end();
      } while ( skip_autapse or skip_multapse );

      if ( not allow_multapses_ )
      {
        ch_ids.insert( t_id );
      }

      tgt_ids_.push_back( tnode_id );
    }

#pragma omp parallel
    {
      // get thread id
      const size_t tid = kernel::manager< VPManager >.get_thread_id();

      try
      {
        RngPtr rng = get_vp_specific_rng( tid );

        std::vector< size_t >::const_iterator tnode_id_it = tgt_ids_.begin();
        for ( ; tnode_id_it != tgt_ids_.end(); ++tnode_id_it )
        {
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( *tnode_id_it, tid );
          if ( target->is_proxy() )
          {
            // skip array parameters handled in other virtual processes
            skip_conn_parameter_( tid );
            continue;
          }

          single_connect_( snode_id, *target, tid, rng );
        }
      }
      catch ( ... )
      {
        // Capture the current exception object and create an std::exception_ptr
        exceptions_raised_.at( tid ) = std::current_exception();
      }
    }
  }
}

FixedTotalNumberBuilder::FixedTotalNumberBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
  , N_( conn_spec.get< long >( names::N ) )
{
  // check for potential errors

  // verify that total number of connections is not larger than
  // N_sources*N_targets
  if ( not allow_multapses_ )
  {
    if ( ( N_ > static_cast< long >( sources_->size() * targets_->size() ) ) )
    {
      throw BadProperty( "Total number of connections cannot exceed product of source and target population sizes." );
    }
  }

  if ( N_ < 0 )
  {
    throw BadProperty( "Total number of connections cannot be negative." );
  }

  // for now multapses cannot be forbidden
  // TODO: Implement option for multapses_ = False, where already existing connections are stored in a bitmap
  if ( not allow_multapses_ )
  {
    throw NotImplemented( "Connect doesn't support the suppression of multapses in the FixedTotalNumber connector." );
  }
}

void
FixedTotalNumberBuilder::connect_()
{
  const int M = kernel::manager< VPManager >.get_num_virtual_processes();
  const long size_sources = sources_->size();
  const long size_targets = targets_->size();

  // drawing connection ids

  // Compute the distribution of targets over processes using the modulo function
  std::vector< size_t > number_of_targets_on_vp( M, 0 );
  std::vector< size_t > local_targets;
  local_targets.reserve( size_targets / kernel::manager< MPIManager >.get_num_processes() );
  for ( size_t t = 0; t < targets_->size(); t++ )
  {
    int vp = kernel::manager< VPManager >.node_id_to_vp( ( *targets_ )[ t ] );
    ++number_of_targets_on_vp[ vp ];
    if ( kernel::manager< VPManager >.is_local_vp( vp ) )
    {
      local_targets.push_back( ( *targets_ )[ t ] );
    }
  }

  // We use the multinomial distribution to determine the number of connections that will be made on one virtual
  // process, i.e. we partition the set of edges into n_vps subsets. The number of edges on one virtual process is
  // binomially distributed with the boundary condition that the sum of all edges over virtual processes is the total
  // number of edges. To obtain the num_conns_on_vp we adapt the gsl implementation of the multinomial distribution.

  // K from gsl is equivalent to M = n_vps
  // N is already taken from stack
  // p[] is targets_on_vp
  std::vector< long > num_conns_on_vp( M, 0 );  // corresponds to n[]

  // calculate exact multinomial distribution
  // get global rng that is tested for synchronization for all ranks
  RngPtr grng = get_rank_synced_rng();

  // begin code adapted from gsl 1.8 //
  double sum_dist = 0.0;  // corresponds to sum_p
  // norm is equivalent to size_targets
  unsigned int sum_partitions = 0;  // corresponds to sum_n

  binomial_distribution bino_dist;
  for ( int k = 0; k < M; k++ )
  {
    // If we have distributed all connections on the previous processes we exit the loop. It is important to
    // have this check here, as N - sum_partition is set as n value for GSL, and this must be larger than 0.
    if ( N_ == sum_partitions )
    {
      break;
    }
    if ( number_of_targets_on_vp[ k ] > 0 )
    {
      double num_local_targets = static_cast< double >( number_of_targets_on_vp[ k ] );
      double p_local = num_local_targets / ( size_targets - sum_dist );

      binomial_distribution::param_type param( N_ - sum_partitions, p_local );
      num_conns_on_vp[ k ] = bino_dist( grng, param );
    }

    sum_dist += static_cast< double >( number_of_targets_on_vp[ k ] );
    sum_partitions += static_cast< unsigned int >( num_conns_on_vp[ k ] );
  }

  // end code adapted from gsl 1.8

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      const size_t vp_id = kernel::manager< VPManager >.thread_to_vp( tid );

      if ( kernel::manager< VPManager >.is_local_vp( vp_id ) )
      {
        RngPtr rng = get_vp_specific_rng( tid );

        // gather local target node IDs
        std::vector< size_t > thread_local_targets;
        thread_local_targets.reserve( number_of_targets_on_vp[ vp_id ] );

        std::vector< size_t >::const_iterator tnode_id_it = local_targets.begin();
        for ( ; tnode_id_it != local_targets.end(); ++tnode_id_it )
        {
          if ( kernel::manager< VPManager >.node_id_to_vp( *tnode_id_it ) == vp_id )
          {
            thread_local_targets.push_back( *tnode_id_it );
          }
        }

        assert( thread_local_targets.size() == number_of_targets_on_vp[ vp_id ] );

        while ( num_conns_on_vp[ vp_id ] > 0 )
        {

          // draw random numbers for source node from all source neurons
          const long s_index = rng->ulrand( size_sources );
          // draw random numbers for target node from
          // targets_on_vp on this virtual process
          const long t_index = rng->ulrand( thread_local_targets.size() );
          // map random number of source node to node ID corresponding to
          // the source_adr vector
          const long snode_id = ( *sources_ )[ s_index ];
          // map random number of target node to node ID using the
          // targets_on_vp vector
          const long tnode_id = thread_local_targets[ t_index ];

          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          const size_t target_thread = target->get_thread();

          if ( allow_autapses_ or snode_id != tnode_id )
          {
            single_connect_( snode_id, *target, target_thread, rng );
            num_conns_on_vp[ vp_id ]--;
          }
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}


BernoulliBuilder::BernoulliBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{
  auto p = conn_spec.at( names::p );
  if ( std::holds_alternative< std::shared_ptr< Parameter > >( p ) )
  {
    p_ = std::get< ParameterPTR >( p );
    // TODO: Checks of parameter range
  }
  else
  {
    // Assume p is a scalar
    const double value = conn_spec.get< double >( names::p );
    if ( value < 0 or 1 < value )
    {
      throw BadProperty( "Connection probability 0 <= p <= 1 required." );
    }
    p_ = ParameterPTR( new ConstantParameter( value ) );
  }
}


void
BernoulliBuilder::connect_()
{
#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      if ( loop_over_targets_() )
      {
        NodeCollection::const_iterator target_it = targets_->begin();
        for ( ; target_it < targets_->end(); ++target_it )
        {
          const size_t tnode_id = ( *target_it ).node_id;
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          if ( target->is_proxy() )
          {
            // skip array parameters handled in other virtual processes
            skip_conn_parameter_( tid );
            continue;
          }

          inner_connect_( tid, rng, target, tnode_id );
        }
      }

      else
      {
        const SparseNodeArray& local_nodes = kernel::manager< NodeManager >.get_local_nodes( tid );
        SparseNodeArray::const_iterator n;
        for ( n = local_nodes.begin(); n != local_nodes.end(); ++n )
        {
          const size_t tnode_id = n->get_node_id();

          // Is the local node in the targets list?
          if ( targets_->get_nc_index( tnode_id ) < 0 )
          {
            continue;
          }

          inner_connect_( tid, rng, n->get_node(), tnode_id );
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }  // of omp parallel
}

void
BernoulliBuilder::inner_connect_( const int tid, RngPtr rng, Node* target, size_t tnode_id )
{
  const size_t target_thread = target->get_thread();

  // check whether the target is on our thread
  if ( static_cast< size_t >( tid ) != target_thread )
  {
    return;
  }

  // It is not possible to create multapses with this type of BernoulliBuilder,
  // hence leave out corresponding checks.

  NodeCollection::const_iterator source_it = sources_->begin();
  for ( ; source_it < sources_->end(); ++source_it )
  {
    const size_t snode_id = ( *source_it ).node_id;

    if ( not allow_autapses_ and snode_id == tnode_id )
    {
      continue;
    }
    if ( rng->drand() >= p_->value( rng, target ) )
    {
      continue;
    }

    single_connect_( snode_id, *target, target_thread, rng );
  }
}


PoissonBuilder::PoissonBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{

  auto p = conn_spec.at( names::pairwise_avg_num_conns );
  if ( std::holds_alternative< std::shared_ptr< Parameter > >( p ) )
  {
    pairwise_avg_num_conns_ = std::get< ParameterPTR >( p );
  }
  else
  {
    // Assume pairwise_avg_num_conns is a scalar
    const double value = conn_spec.get< double >( names::pairwise_avg_num_conns );
    if ( value < 0 )
    {
      throw BadProperty( "Connection parameter 0 ≤ pairwise_avg_num_conns required." );
    }
    pairwise_avg_num_conns_ = ParameterPTR( new ConstantParameter( value ) );
  }

  if ( not allow_multapses_ )
  {
    throw BadProperty( "Multapses must be allowed for this connection rule." );
  }
}

void
PoissonBuilder::connect_()
{
#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      if ( loop_over_targets_() )
      {
        NodeCollection::const_iterator target_it = targets_->begin();
        for ( ; target_it < targets_->end(); ++target_it )
        {
          const size_t tnode_id = ( *target_it ).node_id;
          Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( tnode_id, tid );
          if ( target->is_proxy() )
          {
            // skip parameters handled in other virtual processes
            skip_conn_parameter_( tid );
            continue;
          }

          inner_connect_( tid, rng, target, tnode_id );
        }
      }
      else
      {
        const SparseNodeArray& local_nodes = kernel::manager< NodeManager >.get_local_nodes( tid );
        SparseNodeArray::const_iterator n;
        for ( n = local_nodes.begin(); n != local_nodes.end(); ++n )
        {
          const size_t tnode_id = n->get_node_id();

          // Is the local node in the targets list?
          if ( targets_->get_nc_index( tnode_id ) < 0 )
          {
            continue;
          }
          inner_connect_( tid, rng, n->get_node(), tnode_id );
        }
      }
    }
    catch ( ... )
    {
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }  // of omp parallel
}

void
PoissonBuilder::inner_connect_( const int tid, RngPtr rng, Node* target, size_t tnode_id )
{
  const size_t target_thread = target->get_thread();

  // check whether the target is on our thread
  if ( static_cast< size_t >( tid ) != target_thread )
  {
    return;
  }

  poisson_distribution poi_dist;

  // It is not possible to disable multapses with the PoissonBuilder, already checked
  NodeCollection::const_iterator source_it = sources_->begin();
  for ( ; source_it < sources_->end(); ++source_it )
  {
    const size_t snode_id = ( *source_it ).node_id;

    if ( not allow_autapses_ and snode_id == tnode_id )
    {
      continue;
    }

    // Sample to number of connections that are to be established
    poisson_distribution::param_type param( pairwise_avg_num_conns_->value( rng, target ) );
    const size_t num_conns = poi_dist( rng, param );

    for ( size_t n = 0; n < num_conns; ++n )
    {
      single_connect_( snode_id, *target, target_thread, rng );
    }
  }
}

SymmetricBernoulliBuilder::SymmetricBernoulliBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
  , p_( conn_spec.get< double >( names::p ) )
{
  // This connector takes care of symmetric connections on its own
  creates_symmetric_connections_ = true;

  if ( p_ < 0 or 1 <= p_ )
  {
    throw BadProperty( "Connection probability 0 <= p < 1 required." );
  }

  if ( not allow_multapses_ )
  {
    throw BadProperty( "Multapses must be enabled." );
  }

  if ( allow_autapses_ )
  {
    throw BadProperty( "Autapses must be disabled." );
  }

  if ( not make_symmetric_ )
  {
    throw BadProperty( "Symmetric connections must be enabled." );
  }
}


void
SymmetricBernoulliBuilder::connect_()
{
#pragma omp parallel
  {
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    // Use RNG generating same number sequence on all threads
    RngPtr synced_rng = get_vp_synced_rng( tid );

    try
    {
      binomial_distribution bino_dist;
      binomial_distribution::param_type param( sources_->size(), p_ );

      unsigned long indegree;
      size_t snode_id;
      std::set< size_t > previous_snode_ids;
      Node* target;
      size_t target_thread;
      Node* source;
      size_t source_thread;

      for ( NodeCollection::const_iterator tnode_id = targets_->begin(); tnode_id != targets_->end(); ++tnode_id )
      {
        // sample indegree according to truncated Binomial distribution
        indegree = sources_->size();
        while ( indegree >= sources_->size() )
        {
          indegree = bino_dist( synced_rng, param );
        }
        assert( indegree < sources_->size() );

        target = kernel::manager< NodeManager >.get_node_or_proxy( ( *tnode_id ).node_id, tid );
        target_thread = tid;

        // check whether the target is on this thread
        if ( target->is_proxy() )
        {
          target_thread = invalid_thread;
        }

        previous_snode_ids.clear();

        // choose indegree number of sources randomly from all sources
        size_t i = 0;
        while ( i < indegree )
        {
          snode_id = ( *sources_ )[ synced_rng->ulrand( sources_->size() ) ];

          // Avoid autapses and multapses. Due to symmetric connectivity,
          // multapses might exist if the target neuron with node ID snode_id draws the
          // source with node ID tnode_id while choosing sources itself.
          if ( snode_id == ( *tnode_id ).node_id or previous_snode_ids.find( snode_id ) != previous_snode_ids.end() )
          {
            continue;
          }
          previous_snode_ids.insert( snode_id );

          source = kernel::manager< NodeManager >.get_node_or_proxy( snode_id, tid );
          source_thread = tid;

          if ( source->is_proxy() )
          {
            source_thread = invalid_thread;
          }

          // if target is local: connect
          if ( target_thread == tid )
          {
            assert( target );
            single_connect_( snode_id, *target, target_thread, synced_rng );
          }

          // if source is local: connect
          if ( source_thread == tid )
          {
            assert( source );
            single_connect_( ( *tnode_id ).node_id, *source, source_thread, synced_rng );
          }

          ++i;
        }
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}


SPBuilder::SPBuilder( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
  : BipartiteConnBuilder( sources, targets, third_out, conn_spec, syn_specs )
{
  // Check that both pre and postsynaptic element are provided
  if ( not use_structural_plasticity_ )
  {
    throw BadProperty( "pre_synaptic_element and/or post_synaptic_elements is missing." );
  }
}

const std::string&
nest::SPBuilder::get_pre_synaptic_element_name() const
{
  return nest::SPBuilder::pre_synaptic_element_name_;
}

const std::string&
nest::SPBuilder::get_post_synaptic_element_name() const
{
  return nest::SPBuilder::post_synaptic_element_name_;
}

void
nest::SPBuilder::set_name( const std::string& name )
{
  nest::SPBuilder::name_ = name;
}

std::string
nest::SPBuilder::get_name() const
{
  return nest::SPBuilder::name_;
}


void
SPBuilder::update_delay( long& d ) const
{
  if ( get_default_delay() )
  {
    Dictionary syn_defaults = kernel::manager< ModelManager >.get_connector_defaults( get_synapse_model() );
    const double delay = syn_defaults.get< double >( "delay" );
    d = Time( Time::ms( delay ) ).get_steps();
  }
}

void
SPBuilder::sp_connect( const std::vector< size_t >& sources, const std::vector< size_t >& targets )
{
  connect_( sources, targets );

  // check if any exceptions have been raised
  for ( auto eptr : exceptions_raised_ )
  {
    if ( eptr )
    {
      std::rethrow_exception( eptr );
    }
  }
}

void
SPBuilder::connect_()
{
  throw NotImplemented( "Connection without structural plasticity is not possible for this connection builder." );
}

/**
 * In charge of dynamically creating the new synapses
 */
void
SPBuilder::connect_( NodeCollectionPTR, NodeCollectionPTR )
{
  throw NotImplemented( "Connection without structural plasticity is not possible for this connection builder." );
}

void
SPBuilder::connect_( const std::vector< size_t >& sources, const std::vector< size_t >& targets )
{
  // Code copied and adapted from OneToOneBuilder::connect_()
  // make sure that target and source population have the same size
  if ( sources.size() != targets.size() )
  {
    throw DimensionMismatch( "Source and target population must be of the same size." );
  }

#pragma omp parallel
  {
    // get thread id
    const size_t tid = kernel::manager< VPManager >.get_thread_id();

    try
    {
      RngPtr rng = get_vp_specific_rng( tid );

      std::vector< size_t >::const_iterator tnode_id_it = targets.begin();
      std::vector< size_t >::const_iterator snode_id_it = sources.begin();
      for ( ; tnode_id_it != targets.end(); ++tnode_id_it, ++snode_id_it )
      {
        assert( snode_id_it != sources.end() );

        if ( *snode_id_it == *tnode_id_it and not allow_autapses_ )
        {
          continue;
        }

        if ( not change_connected_synaptic_elements( *snode_id_it, *tnode_id_it, tid, 1 ) )
        {
          skip_conn_parameter_( tid );
          continue;
        }
        Node* const target = kernel::manager< NodeManager >.get_node_or_proxy( *tnode_id_it, tid );

        single_connect_( *snode_id_it, *target, tid, rng );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised_.at( tid ) = std::current_exception();
    }
  }
}

}  // namespace nest
