/*
 *  connection_manager.cpp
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

#include "connection_manager.h"

// C++ includes:
#include <algorithm>
#include <cassert>
#include <iomanip>
#include <limits>
#include <numeric>
#include <set>
#include <vector>

// Includes from libnestutil:
#include "compose.hpp"
#include "logging.h"

// Includes from nestkernel:
#include "clopath_archiving_node.h"
#include "conn_builder.h"
#include "conn_builder_factory.h"
#include "connection_id.h"
#include "connection_label.h"
#include "connection_manager_impl.h"
#include "connector_base.h"
#include "connector_model.h"
#include "delay_checker.h"
#include "eprop_archiving_node_readout.h"
#include "eprop_archiving_node_recurrent.h"
#include "exceptions.h"
#include "kernel_manager.h"
#include "nest_names.h"
#include "nest_types.h"
#include "node.h"
#include "stopwatch_impl.h"
#include "target_table_devices_impl.h"

#ifdef HAVE_HDF5
#include "sonata_connector.h"
#endif

namespace nest
{


ConnectionManager::ConnectionManager()
  : connruledict_()
  , connbuilder_factories_()
  , thirdconnruledict_()
  , thirdconnbuilder_factories_()
  , min_delay_( 1 )
  , max_delay_( 1 )
#ifdef HAVE_MORPH
  , threshold_delay_( delay_max )
  , long_delay_connections_have_changed_( false )
#endif
  , keep_source_table_( true )
  , connections_have_changed_( false )
  , have_predominant_axonal_delays_( false )
  , check_axonal_delays_()
  , get_connections_has_been_called_( false )
  , delay_extrema_communicated_( false )
  , use_compressed_spikes_( true )
  , connection_table_version_( 0 )
  , has_primary_connections_( false )
  , check_primary_connections_()
  , secondary_connections_exist_( false )
  , check_secondary_connections_()
  , stdp_eps_( 1.0e-6 )
  , num_corrections_()
{
}

ConnectionManager::~ConnectionManager()
{
  // Memory leak on purpose!
  // The ConnectionManager is deleted, when the network is deleted, and
  // this happens only, when main() is finished and we give the allocated memory
  // back to the system anyway. Hence, why bother cleaning up our highly
  // scattered connection infrastructure? They do not have any open files, which
  // need to be closed or similar.
}

void
ConnectionManager::initialize( const bool adjust_number_of_threads_or_rng_only )
{
  if ( not adjust_number_of_threads_or_rng_only )
  {
    // Add connection rules
    register_conn_builder< OneToOneBuilder >( "one_to_one" );
    register_conn_builder< AllToAllBuilder >( "all_to_all" );
    register_conn_builder< FixedInDegreeBuilder >( "fixed_indegree" );
    register_conn_builder< FixedOutDegreeBuilder >( "fixed_outdegree" );
    register_conn_builder< BernoulliBuilder >( "pairwise_bernoulli" );
    register_conn_builder< PoissonBuilder >( "pairwise_poisson" );
    register_conn_builder< SymmetricBernoulliBuilder >( "symmetric_pairwise_bernoulli" );
    register_conn_builder< FixedTotalNumberBuilder >( "fixed_total_number" );
    register_third_conn_builder< ThirdBernoulliWithPoolBuilder >( "third_factor_bernoulli_with_pool" );

    keep_source_table_ = true;
    connections_have_changed_ = false;
    get_connections_has_been_called_ = false;
    delay_extrema_communicated_ = false;
    use_compressed_spikes_ = true;
    ++connection_table_version_;  // invalidate tables also across ResetKernel() calls
    stdp_eps_ = 1.0e-6;
    min_delay_ = max_delay_ = 1;
#ifdef HAVE_MORPH
    threshold_delay_ = delay_max;
    long_delay_connections_have_changed_ = false;
#endif
    sw_construction_connect.reset();
  }

  const size_t num_threads = kernel().vp_manager.get_num_threads();
  connections_.resize( num_threads );
  secondary_recv_buffer_pos_.resize( num_threads );
  compressed_spike_data_.resize( 0 );
#ifdef HAVE_MORPH
  connections_long_delay_.resize( num_threads );
  compressed_spike_data_long_delay_.resize( 0 );
#endif
  have_predominant_axonal_delays_ = false;
  check_axonal_delays_.initialize( num_threads, false );
  num_corrections_.assign( num_threads, 0 );

  has_primary_connections_ = false;
  check_primary_connections_.initialize( num_threads, false );
  secondary_connections_exist_ = false;
  check_secondary_connections_.initialize( num_threads, false );

  // We need to obtain this while in serial context to avoid problems when
  // increasing the number of threads.
  const size_t num_conn_models = kernel().model_manager.get_num_connection_models();

#pragma omp parallel
  {
    const size_t tid = kernel().vp_manager.get_thread_id();
    connections_.at( tid ) = std::vector< ConnectorBase* >( num_conn_models );
#ifdef HAVE_MORPH
    connections_long_delay_.at( tid ) = std::vector< ConnectorBase* >( num_conn_models );
#endif
    secondary_recv_buffer_pos_.at( tid ) = std::vector< std::vector< size_t > >();
  }  // of omp parallel

  source_table_.initialize();
  target_table_.initialize();
  target_table_devices_.initialize();
#ifdef HAVE_MORPH
  source_table_long_delay_.initialize();
  target_table_long_delay_.initialize();
#endif

  std::vector< DelayChecker > tmp( kernel().vp_manager.get_num_threads() );
  delay_checkers_.swap( tmp );

  std::vector< std::vector< size_t > > tmp2( kernel().vp_manager.get_num_threads(), std::vector< size_t >() );
  num_connections_.swap( tmp2 );
}

void
ConnectionManager::finalize( const bool adjust_number_of_threads_or_rng_only )
{
  source_table_.finalize();
  target_table_.finalize();
  target_table_devices_.finalize();
  delete_connections_();
  std::vector< std::vector< ConnectorBase* > >().swap( connections_ );
  std::vector< std::vector< std::vector< size_t > > >().swap( secondary_recv_buffer_pos_ );
  compressed_spike_data_.clear();
#ifdef HAVE_MORPH
  source_table_long_delay_.finalize();
  target_table_long_delay_.finalize();
  std::vector< std::vector< ConnectorBase* > >().swap( connections_long_delay_ );
  compressed_spike_data_long_delay_.clear();
#endif
  num_corrections_.clear();

  if ( not adjust_number_of_threads_or_rng_only )
  {
    for ( auto cbf : connbuilder_factories_ )
    {
      delete cbf;
    }
    connbuilder_factories_.clear();
    connruledict_.clear();

    for ( auto tcbf : thirdconnbuilder_factories_ )
    {
      delete tcbf;
    }
    thirdconnbuilder_factories_.clear();
    thirdconnruledict_.clear();
  }
}

void
ConnectionManager::set_status( const Dictionary& d )
{
  for ( size_t i = 0; i < delay_checkers_.size(); ++i )
  {
    delay_checkers_[ i ].set_status( d );
  }

  d.update_value( names::keep_source_table, keep_source_table_ );
  if ( not keep_source_table_ and kernel().sp_manager.is_structural_plasticity_enabled() )
  {
    throw KernelException(
      "If structural plasticity is enabled, keep_source_table can not be set "
      "to false." );
  }

  d.update_value( names::use_compressed_spikes, use_compressed_spikes_ );

  // Need to update the saved values if we have changed the delay bounds.
  // Since all ranks will execute this code simultaneously, we do not need to force MPI exchange.
  if ( d.known( names::min_delay ) or d.known( names::max_delay ) )
  {
    update_delay_extrema_();
  }

#ifdef HAVE_MORPH
  double new_threshold_delay = 0.0;
  if ( d.update_value( names::threshold_delay, new_threshold_delay ) )
  {
    if ( not( new_threshold_delay > 0.0 ) )
    {
      throw BadProperty( "threshold_delay > 0 required." );
    }
    // Infinity switches morph off. Other values are converted to steps like connection delays.
    const long new_threshold_delay_steps =
      std::isinf( new_threshold_delay ) ? delay_max : Time::delay_ms_to_steps( new_threshold_delay );
    if ( new_threshold_delay_steps < 1 )
    {
      throw BadProperty( "threshold_delay must be at least one simulation step." );
    }
    if ( new_threshold_delay_steps != threshold_delay_ )
    {
      if ( kernel().simulation_manager.has_been_simulated() )
      {
        throw KernelException( "threshold_delay cannot be changed after the simulation has started." );
      }
      // The checks of new connections depend on threshold_delay (see check_short_range_connection_()); connections
      // on any process count.
      if ( kernel().mpi_manager.any_true( get_num_connections() > 0 ) )
      {
        throw KernelException( "threshold_delay must be set before connections are created." );
      }
      threshold_delay_ = new_threshold_delay_steps;
    }
  }
#else
  if ( d.known( names::threshold_delay ) )
  {
    throw KernelException(
      "Kernel parameter 'threshold_delay' requires morph: NEST was built without morph "
      "(-Dwith-morph=ON)." );
  }
#endif
}

#ifdef HAVE_MORPH
void
ConnectionManager::check_long_range_connection_( const ConnectorModel& conn_model,
  const bool is_primary,
  const Dictionary& params,
  const double delay,
  const double dendritic_delay,
  const double axonal_delay ) const
{
  assert( is_morph_active() );  // checked by the ConnBuilder on every process
  if ( not is_primary )
  {
    throw IllegalConnection( "Only connections that transmit spikes can be long_range." );
  }
  // The check below knows only the total delay; a split into dendritic and axonal delay is not supported yet.
  if ( not numerics::is_nan( dendritic_delay ) or not numerics::is_nan( axonal_delay )
    or params.known( names::dendritic_delay ) or params.known( names::axonal_delay ) )
  {
    throw IllegalConnection( "long_range connections do not support dendritic_delay and axonal_delay." );
  }
  const double used_delay = conn_model.get_delay_of_new_connection( params, delay );
  if ( numerics::is_nan( used_delay ) )
  {
    throw IllegalConnection( "long_range connections require a synapse model with delay." );
  }
  // A spike on the long path is delivered at the beginning of the interval of threshold_delay that follows the
  // interval in which it was emitted. With lag l in [0, threshold_delay) relative to the beginning of the previous
  // interval, the ring-buffer offset is l + delay - threshold_delay, which is non-negative for all l if and only if
  // delay >= threshold_delay. Delays equal to the threshold were verified to give the same spikes as the conventional
  // exchange. The published version of morph requires delay > threshold_delay (assertion).
  check_long_range_delay_( used_delay );
}

void
ConnectionManager::set_long_delay_connections_have_changed_()
{
  if ( kernel().simulation_manager.has_been_simulated() )
  {
#pragma omp atomic write
    long_delay_connections_have_changed_ = true;
  }
}

void
ConnectionManager::unset_long_delay_connections_have_changed()
{
  long_delay_connections_have_changed_ = false;
}

void
ConnectionManager::check_long_range_delay_( const double delay ) const
{
  if ( Time::delay_ms_to_steps( delay ) < threshold_delay_ )
  {
    throw BadDelay( delay,
      String::compose( "The delay of long_range connections must be at least threshold_delay (%1 ms).",
        Time::delay_steps_to_ms( threshold_delay_ ) ) );
  }
}

void
ConnectionManager::check_short_range_connection_( const size_t s_node_id ) const
{
  if ( not is_morph_active() )
  {
    return;
  }
  // Spikes of short-range connections are exchanged only within the local group of processes. Secondary events
  // are exchanged among all processes and need no check.
  const size_t source_rank = kernel().mpi_manager.get_process_id_of_node_id( s_node_id );
  if ( not kernel().mpi_manager.is_in_comm_local_group( source_rank ) )
  {
    throw IllegalConnection( String::compose(
      "The connection from node %1 on process %2 crosses the boundary of the local group of process %3 "
      "(comm_local_ranks); connections between local groups must be long_range.",
      s_node_id,
      source_rank,
      kernel().mpi_manager.get_rank() ) );
  }
}

void
ConnectionManager::check_morph_configuration() const
{
  if ( not is_morph_active() )
  {
    return;
  }
  // Long-path spikes are collected over threshold_delay / min_delay cycles and exchanged at the end of the last
  // cycle of each interval. This requires that the interval consists of whole cycles.
  if ( threshold_delay_ % min_delay_ != 0 )
  {
    throw KernelException( String::compose( "threshold_delay (%1 ms) must be a multiple of min_delay (%2 ms).",
      Time::delay_steps_to_ms( threshold_delay_ ),
      Time::delay_steps_to_ms( min_delay_ ) ) );
  }
  // Long-path spikes carry their lag relative to the beginning of the interval, which must fit into the lag field
  // of SpikeData (SpikeData::set() asserts lag < generate_max_value( NUM_BITS_LAG )).
  const long max_threshold_delay = generate_max_value( NUM_BITS_LAG );
  if ( threshold_delay_ > max_threshold_delay )
  {
    throw KernelException(
      String::compose( "threshold_delay must not exceed %1 simulation steps.", max_threshold_delay ) );
  }
  // Structural plasticity creates connections on the short path between any two processes. A connection across
  // the boundary of a local group would raise an error inside the update of the network; the local group must
  // therefore comprise all processes.
  if ( kernel().sp_manager.is_structural_plasticity_enabled()
    and kernel().mpi_manager.get_comm_local_group_size() < kernel().mpi_manager.get_num_processes() )
  {
    throw KernelException(
      "With morph, structural plasticity requires a local group of all processes (comm_local_ranks)." );
  }
  // Spikes of the long path are in flight between two Simulate calls if the previous call ended within an interval
  // (the senders still collect them) or if the exchange at its end carried spikes (they are delivered at the
  // beginning of the next interval). They refer to the long-path connections as they were; the rebuilt tables would
  // deliver them to other connections. Both conditions are the same on all processes.
  if ( kernel().simulation_manager.has_been_simulated()
    and kernel().mpi_manager.any_true( long_delay_connections_have_changed_ ) )
  {
    const bool within_interval = kernel().simulation_manager.get_time().get_steps() % threshold_delay_ != 0;
    if ( within_interval or kernel().event_delivery_manager.long_delay_exchange_carried_spikes() )
    {
      throw KernelException(
        "long_range connections cannot change between Simulate calls while spikes of the long path are in flight: "
        "the previous call ended within an interval of threshold_delay, or the exchange at its end carried spikes." );
    }
  }
}
#endif

DelayChecker&
ConnectionManager::get_delay_checker()
{
  return delay_checkers_[ kernel().vp_manager.get_thread_id() ];
}

void
ConnectionManager::get_status( Dictionary& dict )
{
  update_delay_extrema_();
  dict[ names::min_delay ] = Time( Time::step( min_delay_ ) ).get_ms();
  dict[ names::max_delay ] = Time( Time::step( max_delay_ ) ).get_ms();
#ifdef HAVE_MORPH
  dict[ names::threshold_delay ] =
    is_morph_active() ? Time::delay_steps_to_ms( threshold_delay_ ) : std::numeric_limits< double >::infinity();
#endif

  const size_t n = get_num_connections();
  dict[ names::num_connections ] = static_cast< long >( n );
  dict[ names::keep_source_table ] = keep_source_table_;
  dict[ names::use_compressed_spikes ] = use_compressed_spikes_;

  dict[ names::num_corrections ] =
    static_cast< long >( std::accumulate( num_corrections_.begin(), num_corrections_.end(), size_t( 0 ) ) );

  sw_construction_connect.get_status( dict, names::time_construction_connect, names::time_construction_connect_cpu );

  std::vector< std::string > connection_rules;
  for ( auto const& element : connruledict_ )
  {
    connection_rules.push_back( element.first );
  }
  dict[ names::connection_rules ] = connection_rules;
}

Dictionary
ConnectionManager::get_synapse_status( const size_t source_node_id,
  const size_t target_node_id,
  const size_t tid,
  const synindex syn_id,
  const size_t lcid,
  [[maybe_unused]] const bool is_long_delay ) const
{
  kernel().model_manager.assert_valid_syn_id( syn_id, kernel().vp_manager.get_thread_id() );

  Dictionary dict;
  dict[ names::source ] = static_cast< long >( source_node_id );
  dict[ names::synapse_model ] = kernel().model_manager.get_connection_model( syn_id, /* thread */ 0 ).get_name();
  dict[ names::target_thread ] = static_cast< long >( tid );
  dict[ names::synapse_id ] = static_cast< long >( syn_id );
  dict[ names::port ] = static_cast< long >( lcid );

  const Node* source = kernel().node_manager.get_node_or_proxy( source_node_id, tid );
  const Node* target = kernel().node_manager.get_node_or_proxy( target_node_id, tid );

#ifdef HAVE_MORPH
  // the path of the connection; reported only if morph is active, so that the status is unchanged otherwise
  if ( is_morph_active() )
  {
    dict[ names::long_range ] = is_long_delay;
  }
  if ( is_long_delay )
  {
    // connections on the long path of morph; always between neurons
    if ( not connections_long_delay_[ tid ][ syn_id ] )
    {
      throw InexistentConnection();
    }
    connections_long_delay_[ tid ][ syn_id ]->get_synapse_status( tid, lcid, dict );
    return dict;
  }
#endif

  // synapses from neurons to neurons and from neurons to globally receiving devices
  if ( ( source->has_proxies() and target->has_proxies() and connections_[ tid ][ syn_id ] )
    or ( ( source->has_proxies() and not target->has_proxies() and not target->local_receiver()
      and connections_[ tid ][ syn_id ] ) ) )
  {
    connections_[ tid ][ syn_id ]->get_synapse_status( tid, lcid, dict );
  }
  else if ( source->has_proxies() and not target->has_proxies() and target->local_receiver() )
  {
    target_table_devices_.get_synapse_status_to_device( tid, source_node_id, syn_id, dict, lcid );
  }
  else if ( not source->has_proxies() )
  {
    const size_t ldid = source->get_local_device_id();
    target_table_devices_.get_synapse_status_from_device( tid, ldid, syn_id, dict, lcid );
  }
  else
  {
    assert( false );
  }

  return dict;
}

void
ConnectionManager::set_synapse_status( const size_t source_node_id,
  const size_t target_node_id,
  const size_t tid,
  const synindex syn_id,
  const size_t lcid,
  const Dictionary& dict,
  [[maybe_unused]] const bool is_long_delay )
{
  kernel().model_manager.assert_valid_syn_id( syn_id, kernel().vp_manager.get_thread_id() );

  const Node* source = kernel().node_manager.get_node_or_proxy( source_node_id, tid );
  const Node* target = kernel().node_manager.get_node_or_proxy( target_node_id, tid );

  try
  {
    ConnectorModel& cm = kernel().model_manager.get_connection_model( syn_id, tid );
#ifdef HAVE_MORPH
    if ( is_long_delay )
    {
      // connections on the long path of morph; always between neurons
      if ( not connections_long_delay_[ tid ][ syn_id ] )
      {
        throw InexistentConnection();
      }
      double new_delay = 0.0;
      if ( dict.update_value( names::delay, new_delay ) )
      {
        check_long_range_delay_( new_delay );
      }
      connections_long_delay_[ tid ][ syn_id ]->set_synapse_status( lcid, dict, cm );
      return;
    }
#endif
    // synapses from neurons to neurons and from neurons to globally
    // receiving devices
    if ( ( source->has_proxies() and target->has_proxies() and connections_[ tid ][ syn_id ] )
      or ( ( source->has_proxies() and not target->has_proxies() and not target->local_receiver()
        and connections_[ tid ][ syn_id ] ) ) )
    {
      connections_[ tid ][ syn_id ]->set_synapse_status( lcid, dict, cm );
    }
    else if ( source->has_proxies() and not target->has_proxies() and target->local_receiver() )
    {
      target_table_devices_.set_synapse_status_to_device( tid, source_node_id, syn_id, cm, dict, lcid );
    }
    else if ( not source->has_proxies() )
    {
      const size_t ldid = source->get_local_device_id();
      target_table_devices_.set_synapse_status_from_device( tid, ldid, syn_id, cm, dict, lcid );
    }
    else
    {
      assert( false );
    }
  }
  catch ( BadProperty& e )
  {
    throw BadProperty(
      String::compose( "Setting status of '%1' connecting from node ID %2 to node ID %3 via port %4: %5",
        kernel().model_manager.get_connection_model( syn_id, tid ).get_name(),
        source_node_id,
        target_node_id,
        lcid,
        e.what() ) );
  }
}

void
ConnectionManager::delete_connections_()
{
  for ( size_t tid = 0; tid < connections_.size(); ++tid )
  {
    for ( auto conn = connections_[ tid ].begin(); conn != connections_[ tid ].end(); ++conn )
    {
      delete *conn;
    }
  }

#ifdef HAVE_MORPH
  for ( size_t tid = 0; tid < connections_long_delay_.size(); ++tid )
  {
    for ( auto conn = connections_long_delay_[ tid ].begin(); conn != connections_long_delay_[ tid ].end(); ++conn )
    {
      delete *conn;
    }
  }
#endif
}

const Time
ConnectionManager::get_min_delay_time_() const
{
  Time min_delay = Time::pos_inf();

  std::vector< DelayChecker >::const_iterator it;
  for ( it = delay_checkers_.begin(); it != delay_checkers_.end(); ++it )
  {
    min_delay = std::min( min_delay, it->get_min_delay() );
  }

  return min_delay;
}

const Time
ConnectionManager::get_max_delay_time_() const
{
  Time max_delay = Time::get_resolution();

  std::vector< DelayChecker >::const_iterator it;
  for ( it = delay_checkers_.begin(); it != delay_checkers_.end(); ++it )
  {
    max_delay = std::max( max_delay, it->get_max_delay() );
  }

  return max_delay;
}

bool
ConnectionManager::get_user_set_delay_extrema() const
{
  bool user_set_delay_extrema = false;

  std::vector< DelayChecker >::const_iterator it;
  for ( it = delay_checkers_.begin(); it != delay_checkers_.end(); ++it )
  {
    user_set_delay_extrema |= it->get_user_set_delay_extrema();
  }

  return user_set_delay_extrema;
}

BipartiteConnBuilder*
ConnectionManager::get_conn_builder( const std::string& name,
  NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdOutBuilder* third_out,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
{
  if ( not connruledict_.known( name ) )
  {
    throw IllegalConnection( String::compose( "Unknown connection rule '%1'.", name ) );
  }

  const size_t rule_id = connruledict_.get< long >( name );
  BipartiteConnBuilder* cb =
    connbuilder_factories_.at( rule_id )->create( sources, targets, third_out, conn_spec, syn_specs );
  assert( cb );
  return cb;
}

ThirdOutBuilder*
ConnectionManager::get_third_conn_builder( const std::string& name,
  NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  ThirdInBuilder* third_in,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
{
  if ( not thirdconnruledict_.known( name ) )
  {
    throw IllegalConnection( String::compose( "Unknown third-factor connection rule '%1'.", name ) );
  }

  const size_t rule_id = thirdconnruledict_.get< long >( name );
  ThirdOutBuilder* cb =
    thirdconnbuilder_factories_.at( rule_id )->create( sources, targets, third_in, conn_spec, syn_specs );
  assert( cb );
  return cb;
}

void
ConnectionManager::calibrate( const TimeConverter& tc )
{
  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    delay_checkers_[ tid ].calibrate( tc );
  }
#ifdef HAVE_MORPH
  // threshold_delay is kept in steps, as connection delays; delay_max (morph off) stays
  if ( threshold_delay_ != delay_max )
  {
    threshold_delay_ = tc.from_old_steps( threshold_delay_ ).get_steps();
  }
#endif
}

void
ConnectionManager::connect( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& conn_spec,
  const std::vector< Dictionary >& syn_specs )
{
  kernel().connection_manager.sw_construction_connect.start();

  kernel().node_manager.update_thread_local_node_data();

  if ( sources->empty() )
  {
    throw IllegalConnection( "Presynaptic nodes cannot be an empty NodeCollection" );
  }
  if ( targets->empty() )
  {
    throw IllegalConnection( "Postsynaptic nodes cannot be an empty NodeCollection" );
  }

  conn_spec.init_access_flags();
  for ( auto& syn_param : syn_specs )
  {
    syn_param.init_access_flags();
  }

  if ( not conn_spec.known( names::rule ) )
  {
    throw BadProperty( "The connection specification must contain a connection rule." );
  }

  const std::string rule_name = conn_spec.get< std::string >( names::rule );

  if ( not connruledict_.known( rule_name ) )
  {
    throw BadProperty( String::compose( "Unknown connectivity rule: %1", rule_name ) );
  }

  ConnBuilder cb( rule_name, sources, targets, conn_spec, syn_specs );

  // at this point, all entries in conn_spec and syn_spec have been checked
  conn_spec.all_entries_accessed( "Connect", "conn_spec" );
  for ( auto& syn_param : syn_specs )
  {
    syn_param.all_entries_accessed( "Connect", "syn_spec" );
  }

  // Set flag before calling cb->connect() in case exception is thrown after some connections have been created.
  set_connections_have_changed();

  cb.connect();

  kernel().connection_manager.sw_construction_connect.stop();
}

void
ConnectionManager::update_delay_extrema_( const bool communicate_anew )
{
  if ( kernel().simulation_manager.has_been_simulated() )
  {
    // Once simulation has started, min/max_delay can no longer change,
    // so there is nothing to update.
    return;
  }

  if ( get_user_set_delay_extrema() )
  {
    // If the user explicitly set min/max_delay, this happened on all MPI ranks,
    // so all ranks are up to date already. Also, once the user has set min/max_delay
    // explicitly, Connect() and SPBuilders cannot induce new extrema.
    min_delay_ = get_min_delay_time_().get_steps();
    max_delay_ = get_max_delay_time_().get_steps();
    return;
  }

  const bool multi_process = kernel().mpi_manager.get_num_processes() > 1;

  // Keep the communicated values; recomputing them from the local delay checkers would give rank-dependent extrema.
  if ( multi_process and delay_extrema_communicated_ and not communicate_anew )
  {
    return;
  }

  // If no min/max_delay is set explicitly, the default delay used by the SPBuilders must be respected.
  min_delay_ = std::min( get_min_delay_time_().get_steps(), kernel().sp_manager.builder_min_delay() );
  max_delay_ = std::max( get_max_delay_time_().get_steps(), kernel().sp_manager.builder_max_delay() );

  if ( multi_process and ( communicate_anew or connections_have_changed_ ) )
  {
    std::vector< long > min_delays( kernel().mpi_manager.get_num_processes() );
    min_delays[ kernel().mpi_manager.get_rank() ] = min_delay_;
    kernel().mpi_manager.communicate( min_delays );
    min_delay_ = *std::min_element( min_delays.begin(), min_delays.end() );

    std::vector< long > max_delays( kernel().mpi_manager.get_num_processes() );
    max_delays[ kernel().mpi_manager.get_rank() ] = max_delay_;
    kernel().mpi_manager.communicate( max_delays );
    max_delay_ = *std::max_element( max_delays.begin(), max_delays.end() );
    delay_extrema_communicated_ = true;
  }

  if ( min_delay_ == Time::pos_inf().get_steps() )
  {
    min_delay_ = Time::get_resolution().get_steps();
  }
}

// node ID node thread syn_id dict delay weight
void
ConnectionManager::connect( const size_t snode_id,
  Node* target,
  size_t target_thread,
  const synindex syn_id,
  const Dictionary& params,
  const double delay,
  const double dendritic_delay,
  const double axonal_delay,
  const double weight,
  const bool long_range )
{
  kernel().model_manager.assert_valid_syn_id( syn_id, kernel().vp_manager.get_thread_id() );

  Node* source = kernel().node_manager.get_node_or_proxy( snode_id, target_thread );

  ConnectionType connection_type = connection_required( source, target, target_thread );

#ifdef HAVE_MORPH
  if ( long_range and ( connection_type == CONNECT_FROM_DEVICE or connection_type == CONNECT_TO_DEVICE ) )
  {
    throw IllegalConnection( "Connections from or to devices cannot be long_range." );
  }
#endif

  switch ( connection_type )
  {
  case CONNECT:
    connect_( *source, *target, snode_id, target_thread, syn_id, params, delay, dendritic_delay, axonal_delay, weight, long_range );
    break;
  case CONNECT_FROM_DEVICE:
    connect_from_device_( *source, *target, target_thread, syn_id, params, delay, weight );
    break;
  case CONNECT_TO_DEVICE:
    connect_to_device_( *source, *target, snode_id, target_thread, syn_id, params, delay, weight );
    break;
  case NO_CONNECTION:
    return;
  }
}

// node_id node_id dict syn_id
bool
ConnectionManager::connect( const size_t snode_id,
  const size_t tnode_id,
  const Dictionary& params,
  const synindex syn_id )
{
  kernel().model_manager.assert_valid_syn_id( syn_id, kernel().vp_manager.get_thread_id() );

  const size_t tid = kernel().vp_manager.get_thread_id();

  if ( not kernel().node_manager.is_local_node_id( tnode_id ) )
  {
    return false;
  }

  Node* target = kernel().node_manager.get_node_or_proxy( tnode_id, tid );
  const size_t target_thread = target->get_thread();
  Node* source = kernel().node_manager.get_node_or_proxy( snode_id, target_thread );

  ConnectionType connection_type = connection_required( source, target, target_thread );
  bool connected = true;

  switch ( connection_type )
  {
  case CONNECT:
    connect_( *source, *target, snode_id, target_thread, syn_id, params );
    break;
  case CONNECT_FROM_DEVICE:
    connect_from_device_( *source, *target, target_thread, syn_id, params );
    break;
  case CONNECT_TO_DEVICE:
    connect_to_device_( *source, *target, snode_id, target_thread, syn_id, params );
    break;
  case NO_CONNECTION:
    connected = false;
    break;
  }

  return connected;
}

void
ConnectionManager::connect_arrays( const long* sources,
  const long* targets,
  const double* weights,
  const double* delays,
  const double* dendritic_delays,
  const double* axonal_delays,
  const std::vector< std::string >& p_keys,
  const double* p_values,
  size_t n,
  const std::string& syn_model )
{
  kernel().connection_manager.sw_construction_connect.start();

  kernel().node_manager.update_thread_local_node_data();

  // Mapping pointers to the first parameter value of each parameter to their respective names.
  // The bool indicates whether the value is an integer or not, and is determined at a later point.
  std::map< std::string, std::pair< const double*, bool > > param_pointers;
  if ( p_keys.size() != 0 )
  {
    size_t i = 0;
    for ( const auto& key : p_keys )
    {
      const bool is_int = ( key == names::receptor_type or key == names::music_channel or key == names::synapse_label );

      // Shifting the pointer to the first value of the parameter.
      param_pointers[ key ] = std::make_pair( p_values + i * n, is_int );
      ++i;
    }
  }

  const auto synapse_model_id = kernel().model_manager.get_synapse_model_id( syn_model );
  const auto syn_model_defaults = kernel().model_manager.get_connector_defaults( synapse_model_id );

  // Dictionary holding additional synapse parameters, passed to the connect call.
  std::vector< Dictionary > param_dicts;
  param_dicts.reserve( kernel().vp_manager.get_num_threads() );
  for ( size_t i = 0; i < kernel().vp_manager.get_num_threads(); ++i )
  {
    param_dicts.emplace_back();  // Adds empty dict for thread i, filled below
    for ( auto& param_key : p_keys )
    {
      // Check that the parameter exists for the synapse model.
      // This also takes care of dictionary access checking—any parameter given in params
      // that is not known will be flagged here.
      const auto syn_model_default_it = syn_model_defaults.find( param_key );
      if ( syn_model_default_it == syn_model_defaults.end() )
      {
        throw BadParameter( syn_model + " does not have parameter " + param_key );
      }

      // If the default value is an integer, the synapse parameter must also be an integer.
      if ( std::holds_alternative< long >( syn_model_default_it->second.item ) )
      {
        param_pointers[ param_key ].second = true;
        param_dicts[ i ][ param_key ] = 0;
      }
      else
      {
        param_dicts[ i ][ param_key ] = 0.0;
      }
    }
  }

  // Increments pointers to weight and delay, if they are specified.
  auto increment_wd = [ weights, delays, dendritic_delays, axonal_delays ]( decltype( weights ) & w,
                        decltype( delays ) & d,
                        decltype( dendritic_delays ) & dend,
                        decltype( axonal_delays ) & axonal )
  {
    if ( weights )
    {
      ++w;
    }
    if ( delays )
    {
      ++d;
    }
    if ( dendritic_delays )
    {
      ++dend;
    }
    if ( axonal_delays )
    {
      ++axonal;
    }
  };

  // Set flag before entering parallel section in case we have fewer connections than ranks.
  set_connections_have_changed();

  // Vector for storing exceptions raised by threads.
  std::vector< std::exception_ptr > exceptions_raised( kernel().vp_manager.get_num_threads() );

#pragma omp parallel
  {
    const auto tid = kernel().vp_manager.get_thread_id();
    try
    {
      auto s = sources;
      auto t = targets;
      auto w = weights;
      auto d = delays;
      auto dend = dendritic_delays;
      auto axonal = axonal_delays;
      double weight_buffer = numerics::nan;
      double delay_buffer = numerics::nan;
      double dendritic_delay_buffer = numerics::nan;
      double axonal_delay_buffer = numerics::nan;
      int index_counter = 0;  // Index of the current connection, for connection parameters

      for ( ; s != sources + n; ++s, ++t, ++index_counter )
      {
        if ( 0 >= *s or static_cast< size_t >( *s ) > kernel().node_manager.size() )
        {
          throw UnknownNode( *s );
        }
        if ( 0 >= *t or static_cast< size_t >( *t ) > kernel().node_manager.size() )
        {
          throw UnknownNode( *t );
        }
        auto target_node = kernel().node_manager.get_node_or_proxy( *t, tid );
        if ( target_node->is_proxy() )
        {
          increment_wd( w, d, dend, axonal );
          continue;
        }

        // If weights or delays are specified, the buffers are replaced with the values.
        // If not, the buffers will be NaN and replaced by a default value by the connect function.
        if ( weights )
        {
          weight_buffer = *w;
        }
        if ( delays )
        {
          delay_buffer = *d;
        }
        if ( dendritic_delays )
        {
          dendritic_delay_buffer = *dend;
        }
        if ( axonal_delays )
        {
          axonal_delay_buffer = *axonal;
        }

        // Store the key-value pair of each parameter in the Dictionary.
        for ( auto& param_pointer_pair : param_pointers )
        {
          // Increment the pointer to the parameter value.
          const auto param_pointer = param_pointer_pair.second.first;
          const auto is_int = param_pointer_pair.second.second;
          auto* param = param_pointer + index_counter;

          if ( is_int )
          {
            const auto rtype_as_long = static_cast< long >( *param );

            if ( *param > 1L << 31 or std::abs( *param - rtype_as_long ) > 0 )  // To avoid rounding errors
            {
              const std::string msg =
                String::compose( "Expected integer value for %1, but got double.", param_pointer_pair.first );
              throw BadParameter( msg );
            }

            param_dicts[ tid ][ param_pointer_pair.first ] = rtype_as_long;
          }
          else
          {
            param_dicts[ tid ][ param_pointer_pair.first ] = *param;
          }
        }

        connect( *s,
          target_node,
          tid,
          synapse_model_id,
          param_dicts[ tid ],
          delay_buffer,
          dendritic_delay_buffer,
          axonal_delay_buffer,
          weight_buffer );

        increment_wd( w, d, dend, axonal );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised.at( tid ) = std::current_exception();
    }
  }  // omp parallel

  // check if any exceptions have been raised
  for ( auto eptr : exceptions_raised )
  {
    if ( eptr )
    {
      std::rethrow_exception( eptr );
    }
  }

  kernel().connection_manager.sw_construction_connect.stop();
}

void
ConnectionManager::connect_sonata( [[maybe_unused]] const Dictionary& graph_specs,
  [[maybe_unused]] const long hyberslab_size )
{
#ifdef HAVE_HDF5
  kernel().connection_manager.sw_construction_connect.start();

  kernel().node_manager.update_thread_local_node_data();

  SonataConnector sonata_connector( graph_specs, hyberslab_size );

  // Set flag before calling sonata_connector.connect() in case exception is thrown after some connections have been
  // created.
  set_connections_have_changed();
  sonata_connector.connect();

  kernel().connection_manager.sw_construction_connect.stop();
#else
  throw KernelException( "Cannot use connect_sonata because NEST was compiled without HDF5 support" );
#endif
}

void
ConnectionManager::connect_tripartite( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  NodeCollectionPTR third,
  const Dictionary& conn_spec,
  const Dictionary& third_conn_spec,
  const std::map< std::string, std::vector< Dictionary > >& syn_specs )
{
  kernel().connection_manager.sw_construction_connect.start();

  if ( sources->empty() )
  {
    throw IllegalConnection( "Presynaptic nodes cannot be an empty NodeCollection" );
  }
  if ( targets->empty() )
  {
    throw IllegalConnection( "Postsynaptic nodes cannot be an empty NodeCollection" );
  }
  if ( third->empty() )
  {
    throw IllegalConnection( "Third-factor nodes cannot be an empty NodeCollection" );
  }

  conn_spec.init_access_flags();
  for ( auto& [ key, syn_spec_array ] : syn_specs )
  {
    for ( auto& syn_spec : syn_spec_array )
    {
      syn_spec.init_access_flags();
    }
  }

  if ( not conn_spec.known( names::rule ) )
  {
    throw BadProperty( "The connection specification must contain a connection rule." );
  }
  if ( not third_conn_spec.known( names::rule ) )
  {
    throw BadProperty( "The third-factor connection specification must contain a connection rule." );
  }

  const std::string primary_rule = conn_spec.get< std::string >( names::rule );
  const std::string third_rule = third_conn_spec.get< std::string >( names::rule );

  kernel().node_manager.update_thread_local_node_data();

  ConnBuilder cb( primary_rule, third_rule, sources, targets, third, conn_spec, third_conn_spec, syn_specs );

  // at this point, all entries in conn_spec and syn_spec have been checked
  conn_spec.all_entries_accessed( "Connect", "Unread dictionary entries in conn_spec: " );
  for ( auto& [ key, syn_spec_array ] : syn_specs )
  {
    for ( auto& syn_spec : syn_spec_array )
    {
      syn_spec.all_entries_accessed( "Connect", "Unread dictionary entries in syn_specs: " );
    }
  }

  // Set flag before calling cb->connect() in case exception is thrown after some connections have been created.
  set_connections_have_changed();

  cb.connect();

  kernel().connection_manager.sw_construction_connect.stop();
}


void
ConnectionManager::connect_( Node& source,
  Node& target,
  const size_t s_node_id,
  const size_t tid,
  const synindex syn_id,
  const Dictionary& params,
  const double delay,
  const double dendritic_delay,
  const double axonal_delay,
  const double weight,
  [[maybe_unused]] const bool long_range )
{
  ConnectorModel& conn_model = kernel().model_manager.get_connection_model( syn_id, tid );

  const bool clopath_archiving = conn_model.has_property( ConnectionModelProperties::REQUIRES_CLOPATH_ARCHIVING );
  if ( clopath_archiving and not dynamic_cast< ClopathArchivingNode* >( &target ) )
  {
    throw NotImplemented( "This synapse model is not supported by the neuron model of at least one connection." );
  }

  const bool urbanczik_archiving = conn_model.has_property( ConnectionModelProperties::REQUIRES_URBANCZIK_ARCHIVING );
  if ( urbanczik_archiving and not target.supports_urbanczik_archiving() )
  {
    throw NotImplemented( "This synapse model is not supported by the neuron model of at least one  connection." );
  }

  const bool eprop_archiving = conn_model.has_property( ConnectionModelProperties::REQUIRES_EPROP_ARCHIVING );
  if ( eprop_archiving
    and not( dynamic_cast< EpropArchivingNodeRecurrent< false >* >( &target )
      or dynamic_cast< EpropArchivingNodeRecurrent< true >* >( &target )
      or dynamic_cast< EpropArchivingNodeReadout< false >* >( &target )
      or dynamic_cast< EpropArchivingNodeReadout< true >* >( &target ) ) )
  {
    throw NotImplemented( "This synapse model is not supported by the neuron model of at least one connection." );
  }

  const bool is_primary = conn_model.has_property( ConnectionModelProperties::IS_PRIMARY );

#ifdef HAVE_MORPH
  if ( long_range )
  {
    check_long_range_connection_( conn_model, is_primary, params, delay, dendritic_delay, axonal_delay );
    conn_model.add_connection(
      source, target, connections_long_delay_[ tid ], syn_id, params, delay, dendritic_delay, axonal_delay, weight );
    source_table_long_delay_.add_source( tid, syn_id, s_node_id, is_primary );
    set_long_delay_connections_have_changed_();
  }
  else
  {
    if ( is_primary )
    {
      check_short_range_connection_( s_node_id );
    }
#endif
    conn_model.add_connection(
      source, target, connections_[ tid ], syn_id, params, delay, dendritic_delay, axonal_delay, weight );
    source_table_.add_source( tid, syn_id, s_node_id, is_primary );
#ifdef HAVE_MORPH
  }
#endif

  increase_connection_count( tid, syn_id );

  if ( check_primary_connections_[ tid ].is_false() and is_primary )
  {
    check_primary_connections_.set_true( tid );
  }
  else if ( check_secondary_connections_[ tid ].is_false() and not is_primary )
  {
    check_secondary_connections_.set_true( tid );
  }
}

void
ConnectionManager::connect_to_device_( Node& source,
  Node& target,
  const size_t s_node_id,
  const size_t tid,
  const synindex syn_id,
  const Dictionary& params,
  const double delay,
  const double weight )
{
  // create entries in connection structure for connections to devices
  target_table_devices_.add_connection_to_device( source, target, s_node_id, tid, syn_id, params, delay, weight );

  increase_connection_count( tid, syn_id );
}

void
ConnectionManager::connect_from_device_( Node& source,
  Node& target,
  const size_t tid,
  const synindex syn_id,
  const Dictionary& params,
  const double delay,
  const double weight )
{
  // create entries in connections vector of devices
  target_table_devices_.add_connection_from_device( source, target, tid, syn_id, params, delay, weight );

  increase_connection_count( tid, syn_id );
}

void
ConnectionManager::increase_connection_count( const size_t tid, const synindex syn_id )
{
  if ( num_connections_[ tid ].size() <= syn_id )
  {
    num_connections_[ tid ].resize( syn_id + 1 );
  }
  ++num_connections_[ tid ][ syn_id ];
  if ( num_connections_[ tid ][ syn_id ] > MAX_LCID - 1 )
  {
    // MAX_LCID is used as invalid marker an can therefore not be used as a proper value
    throw KernelException(
      String::compose( "Too many connections: at most %1 connections supported per virtual "
                       "process and synapse model.",
        MAX_LCID - 1 ) );
  }
}

size_t
ConnectionManager::find_connection( const size_t tid,
  const synindex syn_id,
  const size_t snode_id,
  const size_t tnode_id )
{
  // Binary search over the sources requires sorted sources, see SourceTable::is_sorted_
  if ( use_compressed_spikes_ and source_table_.is_sorted_[ tid ].is_true() )
  {
    const size_t source_index = source_table_.find_first_source( tid, syn_id, snode_id );
    if ( source_index == invalid_index )
    {
      return invalid_index;
    }

    // lcid will hold the position of the /first/ enabled connection from node
    // snode_id to node tnode_id, or be invalid
    const size_t lcid = connections_[ tid ][ syn_id ]->find_first_target( tid, source_index, tnode_id );

    return lcid;
  }
  else
  {
    return connections_[ tid ][ syn_id ]->find_enabled_connection( tid, syn_id, snode_id, tnode_id, source_table_ );
  }
  return invalid_index;
}

#ifdef HAVE_MORPH
size_t
ConnectionManager::find_connection_long_delay( const size_t tid,
  const synindex syn_id,
  const size_t snode_id,
  const size_t tnode_id )
{
  if ( not connections_long_delay_[ tid ][ syn_id ] )
  {
    return invalid_index;
  }

  if ( use_compressed_spikes_ )
  {
    const size_t source_index = source_table_long_delay_.find_first_source( tid, syn_id, snode_id );
    if ( source_index == invalid_index )
    {
      return invalid_index;
    }
    return connections_long_delay_[ tid ][ syn_id ]->find_first_target( tid, source_index, tnode_id );
  }
  else
  {
    return connections_long_delay_[ tid ][ syn_id ]->find_enabled_connection(
      tid, syn_id, snode_id, tnode_id, source_table_long_delay_ );
  }
}
#endif

void
ConnectionManager::disconnect( const size_t tid,
  const synindex syn_id,
  const size_t snode_id,
  const size_t tnode_id,
  [[maybe_unused]] const bool is_long_delay )
{
  assert( syn_id != invalid_synindex );

#ifdef HAVE_MORPH
  // Callers without knowledge of the path (structural plasticity, Disconnect without long_range) ask for the short
  // path; if the pair is connected only on the long path, that connection is removed.
  if ( is_long_delay or not connections_[ tid ][ syn_id ]
    or find_connection( tid, syn_id, snode_id, tnode_id ) == invalid_index )
  {
    const auto lcid = find_connection_long_delay( tid, syn_id, snode_id, tnode_id );
    if ( lcid == invalid_index )
    {
      throw InexistentConnection();
    }
    connections_long_delay_[ tid ][ syn_id ]->disable_connection( lcid );
    source_table_long_delay_.disable_connection( tid, syn_id, lcid );
    --num_connections_[ tid ][ syn_id ];
    set_long_delay_connections_have_changed_();
    return;
  }
#endif

  const auto lcid = find_connection( tid, syn_id, snode_id, tnode_id );

  if ( lcid == invalid_index )  // this function should only be called
                                // with a valid connection
  {
    throw InexistentConnection();
  }

  connections_[ tid ][ syn_id ]->disable_connection( lcid );
  source_table_.disable_connection( tid, syn_id, lcid );

  --num_connections_[ tid ][ syn_id ];
}

void
ConnectionManager::trigger_update_weight( const long vt_id,
  const std::vector< spikecounter >& dopa_spikes,
  const double t_trig )
{
  const size_t tid = kernel().vp_manager.get_thread_id();

  for ( std::vector< ConnectorBase* >::iterator it = connections_[ tid ].begin(); it != connections_[ tid ].end();
    ++it )
  {
    if ( *it )
    {
      ( *it )->trigger_update_weight(
        vt_id, tid, dopa_spikes, t_trig, kernel().model_manager.get_connection_models( tid ) );
    }
  }

#ifdef HAVE_MORPH
  for ( auto* connector : connections_long_delay_[ tid ] )
  {
    if ( connector )
    {
      connector->trigger_update_weight(
        vt_id, tid, dopa_spikes, t_trig, kernel().model_manager.get_connection_models( tid ) );
    }
  }
#endif
}

size_t
ConnectionManager::get_num_target_data( const size_t tid, [[maybe_unused]] const bool is_long_delay ) const
{
  size_t num_connections = 0;
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    for ( synindex syn_id = 0; syn_id < connections_long_delay_[ tid ].size(); ++syn_id )
    {
      if ( connections_long_delay_[ tid ][ syn_id ] )
      {
        num_connections += source_table_long_delay_.num_unique_sources( tid, syn_id );
      }
    }
  }
  else
#endif
  {
    for ( synindex syn_id = 0; syn_id < connections_[ tid ].size(); ++syn_id )
    {
      if ( connections_[ tid ][ syn_id ] )
      {
        num_connections += source_table_.num_unique_sources( tid, syn_id );
      }
    }
  }
  return num_connections;
}

size_t
ConnectionManager::get_num_connections() const
{
  size_t num_connections = 0;
  for ( size_t t = 0; t < num_connections_.size(); ++t )
  {
    for ( size_t s = 0; s < num_connections_[ t ].size(); ++s )
    {
      num_connections += num_connections_[ t ][ s ];
    }
  }

  return num_connections;
}

size_t
ConnectionManager::get_num_connections( const synindex syn_id ) const
{
  size_t num_connections = 0;
  for ( size_t t = 0; t < num_connections_.size(); ++t )
  {
    if ( num_connections_[ t ].size() > syn_id )
    {
      num_connections += num_connections_[ t ][ syn_id ];
    }
  }

  return num_connections;
}

std::vector< std::deque< nest::ConnectionID > >
ConnectionManager::get_connections( const Dictionary& params )
{
  std::vector< std::deque< ConnectionID > > connectome;
  NodeCollectionPTR source_a = NodeCollectionPTR( nullptr );
  NodeCollectionPTR target_a = NodeCollectionPTR( nullptr );

  long synapse_label = UNLABELED_CONNECTION;
  params.update_value( names::synapse_label, synapse_label );

  if ( params.known( names::source ) )
  {
    source_a = params.get< NodeCollectionPTR >( names::source );
    if ( not source_a->valid() )
    {
      throw KernelException( "GetConnection requires valid source NodeCollection." );
    }
    if ( source_a->all_connect_as_neurons() == source_a->all_connect_as_devices() )
    {
      throw KernelException( "source must either contain only neurons or only devices." );
    }
  }
  if ( params.known( names::target ) )
  {
    target_a = params.get< NodeCollectionPTR >( names::target );
    if ( not target_a->valid() )
    {
      throw KernelException( "GetConnection requires valid target NodeCollection." );
    }
    if ( target_a->all_connect_as_neurons() == target_a->all_connect_as_devices() )
    {
      throw KernelException( "target must either contain only neurons or only devices." );
    }
  }

  // We check, whether a synapse model is given. If not, we will iterate all.
  if ( params.known( names::synapse_model ) )
  {
    const std::string synmodel_name = params.get< std::string >( names::synapse_model );
    // The following throws UnknownSynapseType for invalid synmodel_name
    size_t syn_id = kernel().model_manager.get_synapse_model_id( synmodel_name );
    get_connections( connectome, source_a, target_a, syn_id, synapse_label );
  }
  else
  {
    for ( size_t syn_id = 0; syn_id < kernel().model_manager.get_num_connection_models(); ++syn_id )
    {
      get_connections( connectome, source_a, target_a, syn_id, synapse_label );
    }
  }

  get_connections_has_been_called_ = true;

  return connectome;
}

void
ConnectionManager::get_connections( std::vector< std::deque< ConnectionID > >& connectome,
  NodeCollectionPTR source,
  NodeCollectionPTR target,
  synindex syn_id,
  long synapse_label ) const
{
  if ( get_num_connections( syn_id ) == 0 )
  {
    return;
  }

  std::vector< std::deque< ConnectionID > > conns_per_thread( kernel().vp_manager.get_num_threads() );

#pragma omp parallel
  {
    if ( is_source_table_cleared( false )
#ifdef HAVE_MORPH
      or is_source_table_cleared( true )
#endif
    )
    {
      throw KernelException( "Invalid attempt to access connection information: source table was cleared." );
    }

    const size_t tid = kernel().vp_manager.get_thread_id();

    std::deque< ConnectionID > conns_in_thread;

    if ( not source.get() and not target.get() )
    {
      get_connections_( tid, conns_in_thread, source, target, syn_id, synapse_label );
    }
    else if ( not source.get() and target.get() )
    {
      get_connections_to_targets_( tid, conns_in_thread, source, target, syn_id, synapse_label );
    }
    else if ( source.get() )
    {
      get_connections_from_sources_( tid, conns_in_thread, source, target, syn_id, synapse_label );
    }

    conns_per_thread[ tid ] = std::move( conns_in_thread );
  }

  // Append in the order of the threads, so that the result does not depend on which thread finishes first.
  for ( auto& conns : conns_per_thread )
  {
    if ( not conns.empty() )
    {
      connectome.push_back( std::move( conns ) );
    }
  }
}

void
ConnectionManager::get_connections_( const size_t tid,
  std::deque< ConnectionID >& conns_in_thread,
  NodeCollectionPTR,
  NodeCollectionPTR,
  synindex syn_id,
  long synapse_label ) const
{
  ConnectorBase* connections = connections_[ tid ][ syn_id ];
  if ( connections )
  {
    const size_t num_connections_in_thread = connections->size();
    for ( size_t lcid = 0; lcid < num_connections_in_thread; ++lcid )
    {
      const size_t source_node_id = source_table_.get_node_id( tid, syn_id, lcid );
      // Passing target_node_id = 0 ignores target_node_id while getting connections.
      connections->get_connection( source_node_id, 0, tid, lcid, synapse_label, conns_in_thread );
    }
  }
#ifdef HAVE_MORPH
  get_connections_long_delay_( tid, conns_in_thread, nullptr, nullptr, syn_id, synapse_label );
#endif

  target_table_devices_.get_connections( 0, 0, tid, syn_id, synapse_label, conns_in_thread );
}

void
ConnectionManager::get_connections_to_targets_( const size_t tid,
  std::deque< ConnectionID >& conns_in_thread,
  NodeCollectionPTR,
  NodeCollectionPTR target,
  synindex syn_id,
  long synapse_label ) const
{
  /*
   * - Here, we accept connection from all sources and filter by targets only
   * - Targets must be either only neuron-like or device-like.
   * - Connections between neuron-like nodes are in connections_ and we filter them
   *   only on the target collection.
   * - Connections to/from/between device-like nodes are stored in target_table_devices_
   *   and we need to collect from that table.
   */
  assert( target );

  if ( target->all_connect_as_neurons() )
  {
    // Getting regular connections, if they exist.
    ConnectorBase const* const connections = connections_[ tid ][ syn_id ];
    if ( connections )
    {
      const size_t num_connections_in_thread = connections->size();
      for ( size_t lcid = 0; lcid < num_connections_in_thread; ++lcid )
      {
        const size_t source_node_id = source_table_.get_node_id( tid, syn_id, lcid );
        connections->get_connection_with_specified_targets(
          source_node_id, target, tid, lcid, synapse_label, conns_in_thread );
      }
    }
#ifdef HAVE_MORPH
    get_connections_long_delay_( tid, conns_in_thread, nullptr, target, syn_id, synapse_label );
#endif

    // Getting connections from devices. Since target only contains neuron-like nodes,
    //  we do not need to consider connections to devices.
    for ( const auto& t : *target )
    {
      target_table_devices_.get_connections_from_devices_( 0, t.node_id, tid, syn_id, synapse_label, conns_in_thread );
    }
  }
  else if ( target->all_connect_as_devices() )
  {
    // Getting connections to devices. When we get here, logically we want only connections to devices.
    // But to pick up device-to-device connections, we need to look also from the "from_device" perspective
    // and therefore need to call the general get_connections() here.
    for ( const auto& t : *target )
    {
      target_table_devices_.get_connections( 0, t.node_id, tid, syn_id, synapse_label, conns_in_thread );
    }
  }
  else
  {
    assert( false );  // should have been checked higher up
  }
}

void
ConnectionManager::get_connections_from_sources_( const size_t tid,
  std::deque< ConnectionID >& conns_in_thread,
  NodeCollectionPTR source,
  NodeCollectionPTR target,
  synindex syn_id,
  long synapse_label ) const
{
  /**
   * Overall logic here:
   * - source cannot be nullptr; if it were, we'd be in another method.
   * - target maybe nullptr, then we do not select by target.
   * - Both source and target either contain only neuron-like or only device-like nodes.
   * - For normal connections (neuron-neuron), we iterate over existing connections
   *   and check whether they are included in the source and target collections.
   * - For connections from devices, loop over source (if devices) and look up all
   *   connections from each source. Filter by target if necessary.
   */
  assert( source );
  const bool target_filtering { target };

  // Get connections from normal neurons, no target filtering
  ConnectorBase const* const connections = connections_[ tid ][ syn_id ];
  if ( connections )
  {
    const size_t num_connections_in_thread = connections->size();
    for ( size_t lcid = 0; lcid < num_connections_in_thread; ++lcid )
    {
      const size_t source_node_id = source_table_.get_node_id( tid, syn_id, lcid );
      if ( source->contains( source_node_id ) )
      {
        if ( not target_filtering )
        {
          // Passing target_node_id = 0 ignores target_node_id while getting connections.
          connections->get_connection( source_node_id, 0, tid, lcid, synapse_label, conns_in_thread );
        }
        else
        {
          connections->get_connection_with_specified_targets(
            source_node_id, target, tid, lcid, synapse_label, conns_in_thread );
        }
      }
    }
  }
#ifdef HAVE_MORPH
  get_connections_long_delay_( tid, conns_in_thread, source, target, syn_id, synapse_label );
#endif

  // Look for connections from devices; only relevant if source contains devices.
  if ( source->all_connect_as_devices() )
  {
    for ( const auto& s : *source )
    {
      if ( not target_filtering )
      {
        target_table_devices_.get_connections_from_devices_(
          s.node_id, 0, tid, syn_id, synapse_label, conns_in_thread );
      }
      else
      {
        for ( const auto& t : *target )
        {
          // target_table_devices_ contains connections both to and from
          // devices. First we get connections from devices.
          target_table_devices_.get_connections_from_devices_(
            s.node_id, t.node_id, tid, syn_id, synapse_label, conns_in_thread );
        }
      }
    }
  }
  else if ( source->all_connect_as_neurons() )
  {
    if ( not target_filtering )
    {
      // Add all connections to devices
      for ( const auto& s : *source )
      {
        target_table_devices_.get_connections_to_devices_( s.node_id, 0, tid, syn_id, synapse_label, conns_in_thread );
      }
    }
    else if ( target->all_connect_as_devices() )
    {
      // We are only interested in neuron-like sources, so we only need to look for connections
      // to device nodes here. If target also contains only neuron-like nodes, we got all relevant
      // connections above, so here we only need to look for connections to devices.
      for ( const auto& s : *source )
      {
        for ( const auto& t : *target )
        {
          target_table_devices_.get_connections_to_devices_(
            s.node_id, t.node_id, tid, syn_id, synapse_label, conns_in_thread );
        }
      }
    }
  }
  else
  {
    assert( false );  // should have been checked higher up
  }
}

#ifdef HAVE_MORPH
void
ConnectionManager::get_connections_long_delay_( const size_t tid,
  std::deque< ConnectionID >& conns_in_thread,
  NodeCollectionPTR source,
  NodeCollectionPTR target,
  synindex syn_id,
  long synapse_label ) const
{
  ConnectorBase const* const connections = connections_long_delay_[ tid ][ syn_id ];
  if ( not connections )
  {
    return;
  }

  const size_t first_new = conns_in_thread.size();
  const size_t num_connections_in_thread = connections->size();
  for ( size_t lcid = 0; lcid < num_connections_in_thread; ++lcid )
  {
    const size_t source_node_id = source_table_long_delay_.get_node_id( tid, syn_id, lcid );
    if ( source and not source->contains( source_node_id ) )
    {
      continue;
    }
    if ( target )
    {
      connections->get_connection_with_specified_targets(
        source_node_id, target, tid, lcid, synapse_label, conns_in_thread );
    }
    else
    {
      // Passing target_node_id = 0 ignores target_node_id while getting connections.
      connections->get_connection( source_node_id, 0, tid, lcid, synapse_label, conns_in_thread );
    }
  }

  // The port of these connections is an index into the tables of the long path; record the path so that
  // status queries and disconnection address the right connection.
  for ( size_t i = first_new; i < conns_in_thread.size(); ++i )
  {
    conns_in_thread[ i ].set_long_delay();
  }
}
#endif

void
ConnectionManager::get_source_node_ids_( const size_t tid,
  const synindex syn_id,
  const size_t tnode_id,
  std::vector< size_t >& sources )
{
  std::vector< size_t > source_lcids;
  if ( connections_[ tid ][ syn_id ] )
  {
    connections_[ tid ][ syn_id ]->get_source_lcids( tid, tnode_id, source_lcids );
    source_table_.get_source_node_ids( tid, syn_id, source_lcids, sources );
  }
#ifdef HAVE_MORPH
  source_lcids.clear();
  if ( connections_long_delay_[ tid ][ syn_id ] )
  {
    connections_long_delay_[ tid ][ syn_id ]->get_source_lcids( tid, tnode_id, source_lcids );
    source_table_long_delay_.get_source_node_ids( tid, syn_id, source_lcids, sources );
  }
#endif
}

void
ConnectionManager::get_sources( const std::vector< size_t >& targets,
  const size_t syn_id,
  std::vector< std::vector< size_t > >& sources )
{
  sources.resize( targets.size() );
  for ( std::vector< std::vector< size_t > >::iterator i = sources.begin(); i != sources.end(); ++i )
  {
    ( *i ).clear();
  }

  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    for ( size_t i = 0; i < targets.size(); ++i )
    {
      get_source_node_ids_( tid, syn_id, targets[ i ], sources[ i ] );
    }
  }
}

void
ConnectionManager::get_targets( const std::vector< size_t >& sources,
  const size_t syn_id,
  const std::string& post_synaptic_element,
  std::vector< std::vector< size_t > >& targets )
{
  targets.resize( sources.size() );
  for ( std::vector< std::vector< size_t > >::iterator i = targets.begin(); i != targets.end(); ++i )
  {
    ( *i ).clear();
  }

  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    for ( size_t i = 0; i < sources.size(); ++i )
    {
      const size_t start_lcid = source_table_.find_first_source( tid, syn_id, sources[ i ] );
      if ( start_lcid != invalid_index )
      {
        connections_[ tid ][ syn_id ]->get_target_node_ids( tid, start_lcid, post_synaptic_element, targets[ i ] );
      }

#ifdef HAVE_MORPH
      const size_t start_lcid_long_delay = source_table_long_delay_.find_first_source( tid, syn_id, sources[ i ] );
      if ( start_lcid_long_delay != invalid_index )
      {
        connections_long_delay_[ tid ][ syn_id ]->get_target_node_ids(
          tid, start_lcid_long_delay, post_synaptic_element, targets[ i ] );
      }
#endif
    }
  }
}

void
ConnectionManager::sort_connections( const size_t tid )
{
  assert( not source_table_.is_cleared() );
  if ( use_compressed_spikes_ )
  {
    for ( synindex syn_id = 0; syn_id < connections_[ tid ].size(); ++syn_id )
    {
      if ( connections_[ tid ][ syn_id ] )
      {
        connections_[ tid ][ syn_id ]->sort_connections( source_table_.get_thread_local_sources( tid )[ syn_id ] );
      }
    }

#ifdef HAVE_MORPH
    assert( not source_table_long_delay_.is_cleared() );
    for ( synindex syn_id = 0; syn_id < connections_long_delay_[ tid ].size(); ++syn_id )
    {
      if ( connections_long_delay_[ tid ][ syn_id ] )
      {
        connections_long_delay_[ tid ][ syn_id ]->sort_connections(
          source_table_long_delay_.get_thread_local_sources( tid )[ syn_id ] );
      }
    }
#endif
    remove_disabled_connections_( tid );
    source_table_.is_sorted_.set_true( tid );
  }
}

void
ConnectionManager::compute_target_data_buffer_size()
{
  // Determine number of target data on this rank. Since each thread
  // has its own data structures, we need to count connections on every
  // thread separately to compute the total number of sources.
  size_t num_target_data = 0;
  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    num_target_data += get_num_target_data( tid, false );
  }

  // Determine maximum number of target data across all ranks, because
  // all ranks need identically sized buffers.
  std::vector< long > global_num_target_data( kernel().mpi_manager.get_num_processes() );
  global_num_target_data[ kernel().mpi_manager.get_rank() ] = num_target_data;
  kernel().mpi_manager.communicate( global_num_target_data );
  const size_t max_num_target_data = *std::max_element( global_num_target_data.begin(), global_num_target_data.end() );

  // MPI buffers should have at least two entries per process
  const size_t min_num_target_data = 2 * kernel().mpi_manager.get_num_processes();

  // Adjust target data buffers accordingly
  kernel().mpi_manager.set_buffer_size_target_data( std::max( min_num_target_data, max_num_target_data ) );
}

#ifdef HAVE_MORPH
void
ConnectionManager::compute_target_data_buffer_size_long_delay()
{
  // Determine number of target data on this rank. Since each thread
  // has its own data structures, we need to count connections on every
  // thread separately to compute the total number of sources.
  size_t num_target_data = 0;
  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    num_target_data += get_num_target_data( tid, true );
  }

  // Determine maximum number of target data across all ranks, because
  // all ranks need identically sized buffers.
  std::vector< long > global_num_target_data( kernel().mpi_manager.get_num_processes() );
  global_num_target_data[ kernel().mpi_manager.get_rank() ] = num_target_data;
  kernel().mpi_manager.communicate( global_num_target_data );
  const size_t max_num_target_data = *std::max_element( global_num_target_data.begin(), global_num_target_data.end() );

  // MPI buffers should have at least two entries per process
  const size_t min_num_target_data = 2 * kernel().mpi_manager.get_num_processes();

  // Adjust target data buffers accordingly
  kernel().mpi_manager.set_buffer_size_target_data_long_delay( std::max( min_num_target_data, max_num_target_data ) );
}
#endif

void
ConnectionManager::compute_compressed_secondary_recv_buffer_positions( const size_t tid )
{
#pragma omp single
  {
    buffer_pos_of_source_node_id_syn_id_.clear();
  }

  source_table_.compute_buffer_pos_for_unique_secondary_sources( tid, buffer_pos_of_source_node_id_syn_id_ );
  secondary_recv_buffer_pos_[ tid ].resize( connections_[ tid ].size() );

  const synindex syn_id_end = connections_[ tid ].size();
  for ( synindex syn_id = 0; syn_id < syn_id_end; ++syn_id )
  {
    std::vector< size_t >& positions = secondary_recv_buffer_pos_[ tid ][ syn_id ];

    if ( connections_[ tid ][ syn_id ] )
    {
      ConnectorModel& conn_model = kernel().model_manager.get_connection_model( syn_id, tid );
      const bool is_primary = conn_model.has_property( ConnectionModelProperties::IS_PRIMARY );

      if ( not is_primary )
      {
        positions.clear();
        const size_t lcid_end = get_num_connections_( tid, syn_id );
        positions.resize( lcid_end, 0 );

        // Compute and store the buffer position from which this connection
        // should read secondary events.
        for ( size_t lcid = 0; lcid < lcid_end; ++lcid )
        {
          const size_t source_node_id = source_table_.get_node_id( tid, syn_id, lcid );
          const size_t sg_s_id = source_table_.pack_source_node_id_and_syn_id( source_node_id, syn_id );
          const size_t source_rank = kernel().mpi_manager.get_process_id_of_node_id( source_node_id );

          positions[ lcid ] = buffer_pos_of_source_node_id_syn_id_[ sg_s_id ]
            + kernel().mpi_manager.get_recv_displacement_secondary_events_in_int( source_rank );
        }
      }
    }
  }
}

ConnectionManager::ConnectionType
ConnectionManager::connection_required( Node*& source, Node*& target, size_t tid )
{
  // The caller has to check and guarantee that the target is not a
  // proxy and that it is on thread tid.
  assert( not target->is_proxy() );
  size_t target_vp = target->get_vp();
  assert( kernel().vp_manager.is_local_vp( target_vp ) );
  assert( kernel().vp_manager.vp_to_thread( target_vp ) == tid );

  // Connections to nodes with proxies (neurons or devices with
  // proxies) which are local to tid have always to be
  // established, independently of where and what type the source node
  // is.
  if ( target->has_proxies() )
  {
    if ( source->has_proxies() )
    {
      return CONNECT;
    }
    else
    {
      return CONNECT_FROM_DEVICE;
    }
  }

  // Local receivers are all devices that collect data only from
  // thread-local nodes.
  if ( target->local_receiver() )
  {
    // Connections to nodes with one node per process (MUSIC proxies
    // or similar devices) have to be established by the thread of the
    // target if the source is on the local process even though the
    // source may be a proxy on tid.
    if ( target->one_node_per_process() )
    {
      if ( kernel().node_manager.is_local_node( source ) )
      {
        return CONNECT_TO_DEVICE;
      }
      else
      {
        return NO_CONNECTION;
      }
    }

    // Connections from nodes with proxies (neurons or devices with
    // proxies) to devices are only created if source is not a proxy
    // and source and target are both on thread tid
    const size_t source_thread = source->get_thread();
    const bool source_is_proxy = source->is_proxy();
    if ( source->has_proxies() and source_thread == tid and not source_is_proxy )
    {
      return CONNECT_TO_DEVICE;
    }

    // Connections from devices to devices are established only on the
    // vp that is suggested for the target node. In this case, we also
    // set the pointer to the source node on the target's thread.
    if ( not source->has_proxies() )
    {
      const size_t target_node_id = target->get_node_id();
      target_vp = kernel().vp_manager.node_id_to_vp( target_node_id );
      const bool target_vp_local = kernel().vp_manager.is_local_vp( target_vp );
      const size_t target_thread = kernel().vp_manager.vp_to_thread( target_vp );

      if ( target_vp_local and target_thread == tid )
      {
        const size_t source_node_id = source->get_node_id();
        source = kernel().node_manager.get_node_or_proxy( source_node_id, target_thread );
        return CONNECT_FROM_DEVICE;
      }
    }
  }

  // Globally receiving nodes (e.g. the volume transmitter) have to be
  // connected regardless of where the source is. However, we
  // currently prohibit connections from devices to global receivers.
  else
  {
    if ( source->has_proxies() )
    {
      target = kernel().node_manager.get_node_or_proxy( target->get_node_id(), tid );
      return CONNECT;
    }

    throw IllegalConnection( "We do not allow connection of a device to a global receiver at the moment." );
  }

  return NO_CONNECTION;
}

void
ConnectionManager::set_stdp_eps( const double stdp_eps )
{
  if ( stdp_eps >= Time::get_resolution().get_ms() )
  {
    throw KernelException(
      "The epsilon used for spike-time comparison in STDP must be less "
      "than the simulation resolution." );
  }
  else if ( stdp_eps < 0 )
  {
    throw KernelException(
      "The epsilon used for spike-time comparison in STDP must not be "
      "negative." );
  }
  else
  {
    stdp_eps_ = stdp_eps;

    std::ostringstream os;
    os << "Epsilon for spike-time comparison in STDP was set to "
       << std::setprecision( std::numeric_limits< long double >::digits10 ) << stdp_eps_ << ".";

    LOG( VerbosityLevel::INFO, "ConnectionManager::set_stdp_eps", os.str() );
  }
}

// recv_buffer can not be a const reference as iterators used in
// secondary events must not be const
bool
ConnectionManager::deliver_secondary_events( const size_t tid,
  const bool called_from_wfr_update,
  std::vector< unsigned int >& recv_buffer )
{
  const std::vector< ConnectorModel* >& cm = kernel().model_manager.get_connection_models( tid );
  const Time stamp =
    kernel().simulation_manager.get_slice_origin() + Time::step( 1 - kernel().connection_manager.get_min_delay() );
  const std::vector< std::vector< size_t > >& positions_tid = secondary_recv_buffer_pos_[ tid ];

  const synindex syn_id_end = positions_tid.size();
  for ( synindex syn_id = 0; syn_id < syn_id_end; ++syn_id )
  {
    const ConnectorModel& conn_model = kernel().model_manager.get_connection_model( syn_id, tid );
    const bool supports_wfr = conn_model.has_property( ConnectionModelProperties::SUPPORTS_WFR );
    if ( not called_from_wfr_update or supports_wfr )
    {
      if ( positions_tid[ syn_id ].size() > 0 )
      {
        std::unique_ptr< SecondaryEvent > prototype =
          kernel().model_manager.get_secondary_event_prototype( syn_id, tid );

        size_t lcid = 0;
        const size_t lcid_end = positions_tid[ syn_id ].size();
        while ( lcid < lcid_end )
        {
          std::vector< unsigned int >::iterator readpos = recv_buffer.begin() + positions_tid[ syn_id ][ lcid ];
          *prototype << readpos;
          prototype->set_stamp( stamp );

          // send delivers event to all targets with the same source
          // and returns how many targets this event was delivered to
          lcid += connections_[ tid ][ syn_id ]->send( tid, lcid, cm, *prototype );
        }
      }
    }
  }

  // Read waveform relaxation done marker from last position in every
  // chunk
  bool done = true;
  for ( size_t rank = 0; rank < kernel().mpi_manager.get_num_processes(); ++rank )
  {
    done =
      done and recv_buffer[ kernel().mpi_manager.get_done_marker_position_in_secondary_events_recv_buffer( rank ) ];
  }
  return done;
}

void
ConnectionManager::compress_secondary_send_buffer_pos( const size_t tid )
{
  target_table_.compress_secondary_send_buffer_pos( tid );
}

void
ConnectionManager::remove_disabled_connections_( const size_t tid )
{
  assert( use_compressed_spikes_ );

  std::vector< ConnectorBase* >& connectors = connections_[ tid ];

  for ( synindex syn_id = 0; syn_id < connectors.size(); ++syn_id )
  {
    if ( not connectors[ syn_id ] )
    {
      continue;
    }

    // Source table and connectors are sorted synchronously. All invalid connections have
    // been sorted to end of source_table_. We find them there, then remove corresponding
    // elements from connectors.
    const size_t first_disabled_index = source_table_.remove_disabled_sources( tid, syn_id );

    if ( first_disabled_index != invalid_index )
    {
      connectors[ syn_id ]->remove_disabled_connections( first_disabled_index );
    }
  }

#ifdef HAVE_MORPH
  std::vector< ConnectorBase* >& connectors_long_delay = connections_long_delay_[ tid ];
  for ( synindex syn_id = 0; syn_id < connectors_long_delay.size(); ++syn_id )
  {
    if ( not connectors_long_delay[ syn_id ] )
    {
      continue;
    }
    const size_t first_disabled_index = source_table_long_delay_.remove_disabled_sources( tid, syn_id );
    if ( first_disabled_index != invalid_index )
    {
      connectors_long_delay[ syn_id ]->remove_disabled_connections( first_disabled_index );
    }
  }
#endif
}

void
ConnectionManager::resize_connections()
{
  kernel().vp_manager.assert_thread_parallel();

  connections_.at( kernel().vp_manager.get_thread_id() ).resize( kernel().model_manager.get_num_connection_models() );

  source_table_.resize_sources();
  target_table_devices_.resize_to_number_of_synapse_types();
#ifdef HAVE_MORPH
  connections_long_delay_.at( kernel().vp_manager.get_thread_id() )
    .resize( kernel().model_manager.get_num_connection_models() );
  source_table_long_delay_.resize_sources();
#endif
}

void
ConnectionManager::sync_has_primary_connections()
{
  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    has_primary_connections_ = has_primary_connections_ or check_primary_connections_[ tid ].is_true();
  }
  has_primary_connections_ = kernel().mpi_manager.any_true( has_primary_connections_ );
}

void
ConnectionManager::check_secondary_connections_exist()
{
  for ( size_t tid = 0; tid < kernel().vp_manager.get_num_threads(); ++tid )
  {
    secondary_connections_exist_ = secondary_connections_exist_ or check_secondary_connections_[ tid ].is_true();
  }
  secondary_connections_exist_ = kernel().mpi_manager.any_true( secondary_connections_exist_ );
}

void
ConnectionManager::set_connections_have_changed()
{
  assert( kernel().vp_manager.get_thread_id() == 0 );

  if ( get_connections_has_been_called_ )
  {
    std::string msg =
      "New connections created, connection descriptors previously obtained using 'GetConnections' are now invalid.";
    LOG( VerbosityLevel::WARNING, "ConnectionManager", msg );
    // Reset the get_connections_has_been_called_ flag because we have updated connections.
    get_connections_has_been_called_ = false;
  }

  connections_have_changed_ = true;
  delay_extrema_communicated_ = false;
}

void
ConnectionManager::unset_connections_have_changed()
{
  connections_have_changed_ = false;
}


void
ConnectionManager::collect_compressed_spike_data( const size_t tid )
{
  if ( use_compressed_spikes_ )
  {

#pragma omp single
    {
      source_table_.resize_compressible_sources();
#ifdef HAVE_MORPH
      source_table_long_delay_.resize_compressible_sources();
#endif
    }  // of omp single; implicit barrier

    source_table_.collect_compressible_sources( tid, false );
#ifdef HAVE_MORPH
    source_table_long_delay_.collect_compressible_sources( tid, true );
#endif
    kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier
    kernel().get_omp_synchronization_construction_stopwatch().stop();
#pragma omp single
    {
      source_table_.fill_compressed_spike_data( compressed_spike_data_ );
#ifdef HAVE_MORPH
      source_table_long_delay_.fill_compressed_spike_data( compressed_spike_data_long_delay_ );
#endif
    }  // of omp single; implicit barrier
  }
}

bool
ConnectionManager::fill_target_buffer( const size_t tid,
  const size_t rank_start,
  const size_t rank_end,
  std::vector< TargetData >& send_buffer_target_data,
  TargetSendBufferPosition& send_buffer_position,
  const bool is_long_delay )
{
  // At this point, NEST has at least one synapse type (because we can only get here if at least
  // one connection has been created) and we know that iteration_state_ for each thread
  // contains a valid entry.
  auto* iter_state = &iteration_state_;
  auto* csd_maps = &source_table_.compressed_spike_data_map_;
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    csd_maps = &source_table_long_delay_.compressed_spike_data_map_;
    iter_state = &iteration_state_long_delay_;
  }
#endif
  auto syn_id = iter_state->at( tid ).first;
  auto source_2_idx = iter_state->at( tid ).second;

  if ( syn_id >= csd_maps->size() )
  {
    return true;  // this thread has previously written all its targets
  }

  // assume we will be able to send all data in this round
  bool source_table_read = true;

  do
  {
    const auto& conn_model = kernel().model_manager.get_connection_model( syn_id, tid );
    const bool is_primary = conn_model.has_property( ConnectionModelProperties::IS_PRIMARY );

    while ( source_2_idx != csd_maps->at( syn_id ).end() )
    {
      const auto source_gid = source_2_idx->first;
      const auto source_rank = kernel().mpi_manager.get_process_id_of_node_id( source_gid );
      if ( not( rank_start <= source_rank and source_rank < rank_end ) )
      {
        // We are not responsible for this source.
        ++source_2_idx;
        continue;
      }

      if ( send_buffer_position.is_chunk_filled( source_rank ) )
      {
        // When the we have filled the buffer space for one rank, we stop. If we continued for other ranks,
        // we would need to introduce "processed" markers to avoid multiple insertion (similar to base case).
        // Since sources should be evenly distributed, this should not matter very much.
        source_table_read = false;
        break;
      }

      TargetData next_target_data;
      next_target_data.set_is_primary( is_primary );
      next_target_data.reset_marker();
      next_target_data.set_source_tid(
        kernel().vp_manager.vp_to_thread( kernel().vp_manager.node_id_to_vp( source_gid ) ) );

      next_target_data.set_source_lid( kernel().vp_manager.node_id_to_lid( source_gid ) );

      if ( is_primary )
      {
        TargetDataFields& target_fields = next_target_data.target_data;
        target_fields.set_syn_id( syn_id );
        target_fields.set_tid( 0 );  // meaningless, use 0 as fill
        target_fields.set_lcid( source_2_idx->second.get_source_index() );
      }
      else
      {
        // Connections on the long path of morph transmit spikes only (see check_long_range_connection_()).
        assert( not is_long_delay );
        const auto target_thread = source_2_idx->second.get_target_thread();
        const SpikeData& conn_info =
          compressed_spike_data_[ syn_id ][ source_2_idx->second.get_source_index() ][ target_thread ];
        assert( target_thread == static_cast< unsigned long >( conn_info.get_tid() ) );
        const size_t relative_recv_buffer_pos =
          get_secondary_recv_buffer_position( target_thread, syn_id, conn_info.get_lcid() )
          - kernel().mpi_manager.get_recv_displacement_secondary_events_in_int( source_rank );

        SecondaryTargetDataFields& secondary_fields = next_target_data.secondary_data;
        secondary_fields.set_recv_buffer_pos( relative_recv_buffer_pos );
        secondary_fields.set_syn_id( syn_id );
      }

      send_buffer_target_data.at( send_buffer_position.idx( source_rank ) ) = next_target_data;
      send_buffer_position.increase( source_rank );

      ++source_2_idx;
    }  // end while

    // If we broke out of the while() loop, we also need to break out here as there is no more space
    // for data in this thread's chunk.
    if ( not source_table_read )
    {
      break;
    }

    ++syn_id;
    if ( syn_id < csd_maps->size() )
    {
      source_2_idx = csd_maps->at( syn_id ).begin();
    }
  } while ( syn_id < csd_maps->size() );

  // Store iteration state for this thread. If there is data left to communicate, this will mark
  // where to pick up. If all data was delivered, syn_id will be larger than any existing syn_id
  // and the iterator will be irrelevant. This indicates that this thread has nothing to do in
  // future rounds.
  iter_state->at( tid ) =
    std::pair< size_t, std::map< size_t, CSDMapEntry >::const_iterator >( syn_id, source_2_idx );

  // Mark end of data for this round
  for ( size_t rank = rank_start; rank < rank_end; ++rank )
  {
    if ( send_buffer_position.idx( rank ) > send_buffer_position.begin( rank ) )
    {
      // We have written data for the rank, mark last written entry with END marker
      send_buffer_target_data.at( send_buffer_position.idx( rank ) - 1 ).set_end_marker();
    }
    else
    {
      // We have not written anything, mark beginning of chunk with INVALID marker
      send_buffer_target_data.at( send_buffer_position.begin( rank ) ).set_invalid_marker();
    }
  }

  return source_table_read;
}

void
ConnectionManager::initialize_iteration_state()
{
  const size_t num_threads = kernel().vp_manager.get_num_threads();
  iteration_state_.clear();
  iteration_state_.reserve( num_threads );

  // This method only runs if at least one connection has been created,
  // so we must have at least one synapse model and we can start iteration
  // at the beginning of its compressed spike data map.
  auto begin = source_table_.compressed_spike_data_map_.at( 0 ).cbegin();
  for ( size_t t = 0; t < num_threads; ++t )
  {
    iteration_state_.push_back( std::pair< size_t, std::map< size_t, CSDMapEntry >::const_iterator >( 0, begin ) );
  }

#ifdef HAVE_MORPH
  if ( is_morph_active() )
  {
    iteration_state_long_delay_.clear();
    iteration_state_long_delay_.reserve( num_threads );

    begin = source_table_long_delay_.compressed_spike_data_map_.at( 0 ).cbegin();
    for ( size_t t = 0; t < num_threads; ++t )
    {
      iteration_state_long_delay_.push_back(
        std::pair< size_t, std::map< size_t, CSDMapEntry >::const_iterator >( 0, begin ) );
    }
  }
#endif
}

}  // namespace nest
