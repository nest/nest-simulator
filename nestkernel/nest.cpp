/*
 *  nest.cpp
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


#include "nest_impl.h"

// C++ includes:
#include <cassert>
#include <deque>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Includes from nestkernel:
#include "compose.hpp"
#include "connection_id.h"
#include "connection_manager.h"
#include "dictionary.h"
#include "exceptions.h"
#include "generic_factory_impl.h"
#include "grid_mask.h"
#include "io_manager.h"
#include "kernel_manager.h"
#include "logging_manager.h"
#include "mask.h"
#include "model.h"
#include "model_manager.h"
#include "module_manager.h"
#include "mpi_manager.h"
#include "nest.h"
#include "nest_names.h"
#include "nest_time.h"
#include "node_collection.h"
#include "node_manager.h"
#include "parameter.h"
#include "position.h"
#include "position_impl.h"
#include "random_generators.h"
#include "simulation_manager.h"
#include "sp_manager.h"
#include "spatial.h"
#include "stimulation_backend_event_stream.h"

namespace nest
{


AbstractMask* create_doughnut( const Dictionary& d );

void
init_nest( int* argc, char** argv[] )
{
  kernel::create_managers();
  kernel::manager< MPIManager >.init_mpi( argc, argv );
  kernel::manager< KernelManager >.initialize();

  // TODO: register_parameter() and register_mask() should be moved, see #3149
  register_parameter< ConstantParameter >( "constant" );
  register_parameter< UniformParameter >( "uniform" );
  register_parameter< UniformIntParameter >( "uniform_int" );
  register_parameter< NormalParameter >( "normal" );
  register_parameter< LognormalParameter >( "lognormal" );
  register_parameter< ExponentialParameter >( "exponential" );
  register_parameter< NodePosParameter >( "position" );
  register_parameter< SpatialDistanceParameter >( "distance" );
  register_parameter< GaussianParameter >( "gaussian" );
  register_parameter< Gaussian2DParameter >( "gaussian2d" );
  register_parameter< GammaParameter >( "gamma" );
  register_parameter< ExpDistParameter >( "exp_distribution" );
  register_parameter< GaborParameter >( "gabor" );

  register_mask< BallMask< 2 > >();
  register_mask< BallMask< 3 > >();
  register_mask< EllipseMask< 2 > >();
  register_mask< EllipseMask< 3 > >();
  register_mask< BoxMask< 2 > >();
  register_mask< BoxMask< 3 > >();
  register_mask( "doughnut", create_doughnut );
  register_mask< GridMask< 2 > >();
}

void
shutdown_nest( int exitcode )
{
  // We must MPI_Finalize before the KernelManager() destructor runs, because
  // both MusicManager and MPIManager may be involved, with mpi_finalize()
  // delegating to MusicManager, which is deleted long before MPIManager.
  kernel::manager< MPIManager >.mpi_finalize( exitcode );
}

void
install_module( const std::string& module )
{
  kernel::manager< ModuleManager >.install( module );
}

void
reset_kernel()
{
  kernel::manager< KernelManager >.reset();
}

void
enable_structural_plasticity()
{
  kernel::manager< SPManager >.enable_structural_plasticity();
}

void
disable_structural_plasticity()
{
  kernel::manager< SPManager >.disable_structural_plasticity();
}

void
register_logger_client( const deliver_logging_event_ptr client_callback )
{
  kernel::manager< LoggingManager >.register_logging_client( client_callback );
}

std::string
print_nodes_to_string()
{
  std::stringstream string_stream;
  kernel::manager< NodeManager >.print( string_stream );
  return string_stream.str();
}

std::string
pprint_to_string( NodeCollectionPTR nc )
{
  assert( nc );
  std::stringstream stream;
  stream << nc;
  return stream.str();
}

size_t
nc_size( NodeCollectionPTR nc )
{
  assert( nc && "NodeCollectionPTR must be initialized." );
  return nc->size();
}

void
set_kernel_status( const Dictionary& dict )
{
  dict.init_access_flags();
  kernel::manager< KernelManager >.set_status( dict );
  dict.all_entries_accessed( "SetKernelStatus", "params" );
}

Dictionary
get_kernel_status()
{
  assert( kernel::manager< KernelManager >.is_initialized() );

  Dictionary d;
  kernel::manager< KernelManager >.get_status( d );

  return d;
}

// TODO: Add the possibility to filter for specific keys
Dictionary
get_nc_status( NodeCollectionPTR nc )
{
  Dictionary result;
  const size_t num_nodes = nc->size();

  size_t node_index = 0;
  for ( auto it = nc->begin(); it != nc->end(); ++it, ++node_index )
  {
    const auto node_status = get_node_status( ( *it ).node_id );
    for ( const auto& [ key, entry ] : node_status )
    {
      const auto p = result.find( key );
      if ( p != result.end() )
      {
        // key exists
        try
        {
          auto& v = std::get< AnyVector >( p->second.item );
          v[ node_index ] = entry.item;
        }
        catch ( const std::bad_variant_access& e )
        {
          throw std::runtime_error( String::compose(
            "result[%1] contained type %2, expected vector<any_type>.", key, get_typename( p->second.item ) ) );
        }
      }
      else
      {
        // key does not exist yet
        auto new_entry =
          AnyVector( num_nodes );  // all elements initialized with std::monostate, translates to None in Python
        new_entry[ node_index ] = entry.item;
        result[ key ] = new_entry;
      }
    }
  }

  return result;
}

void
set_nc_status( NodeCollectionPTR nc, std::vector< Dictionary >& params )
{
  /*
   PYNEST-NG-FUTURE:

   The following does NOT work because the rank_local does not "see" the siblings of devices

  const auto rank_local_begin = nc->rank_local_begin();
  if ( rank_local_begin == nc->end() )
  {
    return; // no local nodes, nothing to do --- more efficient and avoids params access check problems
  }
  */

  if ( params.size() == 1 )
  {
    // We must iterate over all nodes here because we otherwise miss "siblings" of devices
    // May consider ways to fix this.
    for ( auto const& node : *nc )
    {
      kernel::manager< NodeManager >.set_status( node.node_id, params[ 0 ] );
    }
  }
  else if ( nc->size() == params.size() )
  {
    size_t idx = 0;
    for ( auto const& node : *nc )
    {
      kernel::manager< NodeManager >.set_status( node.node_id, params[ idx ] );
      ++idx;
    }
  }
  else
  {
    std::string msg = String::compose(
      "List of dictionaries must be the same size as the NodeCollection (%1), %2 given.", nc->size(), params.size() );
    throw BadParameter( msg );
  }
}

void
set_connection_status( const std::deque< ConnectionID >& conns, const Dictionary& dict )
{
  dict.init_access_flags();
  for ( auto& conn : conns )
  {
    kernel::manager< ConnectionManager >.set_synapse_status( conn.get_source_node_id(),
      conn.get_target_node_id(),
      conn.get_target_thread(),
      conn.get_synapse_model_id(),
      conn.get_port(),
      dict );
  }
  dict.all_entries_accessed( "connection.set()", "params" );
}

void
set_connection_status( const std::deque< ConnectionID >& conns, const std::vector< Dictionary >& dicts )
{
  if ( conns.size() != dicts.size() )
  {
    throw BadParameter( "List of dictionaries must contain one dictionary per connection" );
  }

  for ( size_t i = 0; i < conns.size(); ++i )
  {
    const auto conn = conns[ i ];
    const auto dict = dicts[ i ];
    dict.init_access_flags();
    kernel::manager< ConnectionManager >.set_synapse_status( conn.get_source_node_id(),
      conn.get_target_node_id(),
      conn.get_target_thread(),
      conn.get_synapse_model_id(),
      conn.get_port(),
      dict );
    dict.all_entries_accessed( "connection.set()", "params" );
  }
}

std::vector< Dictionary >
get_connection_status( const std::deque< ConnectionID >& conns )
{
  std::vector< Dictionary > result;
  result.reserve( conns.size() );

  for ( auto& conn : conns )
  {
    const auto d = kernel::manager< ConnectionManager >.get_synapse_status( conn.get_source_node_id(),
      conn.get_target_node_id(),
      conn.get_target_thread(),
      conn.get_synapse_model_id(),
      conn.get_port() );
    result.push_back( d );
  }
  return result;
}

void
set_node_status( const size_t node_id, const Dictionary& dict )
{
  kernel::manager< NodeManager >.set_status( node_id, dict );
}

Dictionary
get_node_status( const size_t node_id )
{
  return kernel::manager< NodeManager >.get_status( node_id );
}

Dictionary
get_connection_status( const ConnectionID& conn )
{
  return kernel::manager< ConnectionManager >.get_synapse_status( conn.get_source_node_id(),
    conn.get_target_node_id(),
    conn.get_target_thread(),
    conn.get_synapse_model_id(),
    conn.get_port() );
}

NodeCollectionPTR
slice_nc( const NodeCollectionPTR nc, long start, long stop, long step )
{
  const size_t g_size = nc->size();

  if ( step < 1 )
  {
    throw BadParameterValue( "Slicing step must be strictly positive." );
  }

  if ( start >= 0 )
  {
    start -= 1;  // adjust from 1-based to 0-based indexing
  }
  else
  {
    start += g_size;  // automatically correct for 0-based indexing
  }

  if ( stop >= 0 )
  {
    // no adjustment necessary: adjustment from 1- to 0- based indexing
    // and adjustment from last- to stop-based logic cancel
  }
  else
  {
    stop += g_size + 1;  // adjust from 0- to 1- based indexin
  }

  return nc->slice( start, stop, step );
}

NodeCollectionPTR
create( const std::string& model_name, const size_t n_nodes )
{
  if ( n_nodes == 0 )
  {
    throw BadParameterValue( "n_nodes > 0 expected" );
  }

  const size_t model_id = kernel::manager< ModelManager >.get_node_model_id( model_name );
  return kernel::manager< NodeManager >.add_node( model_id, n_nodes );
}

NodeCollectionPTR
create_spatial( const Dictionary& layer_dict )
{
  return create_layer( layer_dict );
}

NodeCollectionPTR
make_nodecollection( const std::vector< size_t >& node_ids )
{
  return NodeCollection::create( node_ids );
}

NodeCollectionPTR
get_nodes( const Dictionary& params, const bool local_only )
{
  return kernel::manager< NodeManager >.get_nodes( params, local_only );
}

bool
equal( const NodeCollectionPTR lhs, const NodeCollectionPTR rhs )
{
  return lhs->operator==( rhs );
}

bool
contains( const NodeCollectionPTR nc, const size_t node_id )
{
  return nc->contains( node_id );
}

long
find( const NodeCollectionPTR nc, size_t node_id )
{
  return nc->get_nc_index( node_id );
}

Dictionary
get_metadata( const NodeCollectionPTR nc )
{
  Dictionary status_dict;
  const auto meta = nc->get_metadata();
  // Fill the status dictionary only if the NodeCollection has valid metadata.
  if ( meta.get() )
  {
    meta->get_status( status_dict, nc );
    status_dict[ names::network_size ] = static_cast< long >( nc->size() );
  }
  return status_dict;
}

void
connect( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& connectivity,
  const std::vector< Dictionary >& synapse_params )
{
  kernel::manager< ConnectionManager >.connect( sources, targets, connectivity, synapse_params );
}

void
connect_tripartite( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  NodeCollectionPTR third,
  const Dictionary& connectivity,
  const Dictionary& third_connectivity,
  const std::map< std::string, std::vector< Dictionary > >& synapse_specs )
{
  kernel::manager< ConnectionManager >.connect_tripartite(
    sources, targets, third, connectivity, third_connectivity, synapse_specs );
}

void
connect_arrays( const long* sources,
  const long* targets,
  const double* weights,
  const double* delays,
  const double* dendritic_delay,
  const double* axonal_delays,
  const std::vector< std::string >& p_keys,
  const double* p_values,
  size_t n,
  const std::string& syn_model )
{
  kernel::manager< ConnectionManager >.connect_arrays(
    sources, targets, weights, delays, dendritic_delay, axonal_delays, p_keys, p_values, n, syn_model );
}

void
connect_sonata( const Dictionary& graph_specs, const long hyperslab_size )
{
  kernel::manager< ConnectionManager >.connect_sonata( graph_specs, hyperslab_size );
}

void
disconnect( NodeCollectionPTR sources,
  NodeCollectionPTR targets,
  const Dictionary& connectivity,
  const std::vector< Dictionary >& synapse_params )
{
  kernel::manager< SPManager >.disconnect( sources, targets, connectivity, synapse_params );
}

void
disconnect( const std::deque< ConnectionID >& conns )
{
  // We must not update the connection infrastructure here, because that would invalidate the
  // ConnectionIDs that we are given.

  // Since we rely on valid ConnectionIDs, we cannot handle changes in the network
  if ( not kernel::manager< NodeManager >.thread_local_data_is_up_to_date() )
  {
    throw KernelException(
      "Nodes have been added to the network since the last GetConnections() call. "
      "Call GetConnections() again before disconnecting." );
  }

  // Set flag before calling disconnect() in case exception is thrown after some connections have been removed.
  // We set this even if conns is empty to ensure that all MPI ranks set this.
  kernel::manager< ConnectionManager >.set_connections_have_changed();

  for ( auto& conn : conns )
  {
    const auto target_node = kernel::manager< NodeManager >.get_node_or_proxy( conn.get_target_node_id() );
    kernel::manager< SPManager >.disconnect(
      conn.get_source_node_id(), target_node, conn.get_target_thread(), conn.get_synapse_model_id() );
  }
}

std::vector< std::deque< ConnectionID > >
get_connections( const Dictionary& dict )
{
  // Answer for the current network, so that disconnect() of the result finds the node data up to date.
  kernel::manager< NodeManager >.update_thread_local_node_data();

  dict.init_access_flags();

  const auto& connectome = kernel::manager< ConnectionManager >.get_connections( dict );

  dict.all_entries_accessed( "GetConnections", "params" );

  return connectome;
}

size_t
get_connection_table_version()
{
  return kernel::manager< ConnectionManager >.get_connection_table_version();
}

void
simulate( const double t )
{
  prepare();
  run( t );
  cleanup();
}

void
run( const double time )
{
  const Time t_sim = Time::ms( time );

  if ( time < 0 )
  {
    throw BadParameter( "The simulation time cannot be negative." );
  }
  if ( not t_sim.is_finite() )
  {
    throw BadParameter( "The simulation time must be finite." );
  }
  if ( not t_sim.is_grid_time() )
  {
    throw BadParameter( "The simulation time must be a multiple of the simulation resolution." );
  }

  kernel::manager< SimulationManager >.run( t_sim );
}

void
prepare()
{
  kernel::manager< KernelManager >.prepare();
}

void
cleanup()
{
  kernel::manager< KernelManager >.cleanup();
}

namespace
{
StimulationBackendEventStream&
get_event_stream_backend_()
{
  return dynamic_cast< StimulationBackendEventStream& >(
    kernel::manager< IOManager >.get_stimulation_backend( "event_stream" ) );
}

EventStream&
get_event_stream_( long stream_id )
{
  if ( stream_id < 0 )
  {
    throw BadProperty( "Event stream ids are non-negative." );
  }
  return get_event_stream_backend_().get_stream( stream_id );
}
}  // namespace

long
create_event_stream( const Dictionary& params )
{
  return get_event_stream_backend_().create_stream( params );
}

void
push_event_stream_events( long stream_id,
  const uint64_t* t,
  const uint16_t* x,
  const uint16_t* y,
  const uint8_t* on,
  size_t n,
  int64_t clock )
{
  get_event_stream_( stream_id ).push( t, x, y, on, n, clock );
}

void
set_event_stream_status( long stream_id, const Dictionary& params )
{
  get_event_stream_( stream_id ).set_status( params );
}

Dictionary
get_event_stream_status( long stream_id )
{
  Dictionary d;
  get_event_stream_( stream_id ).get_status( d );
  return d;
}

void
synchronize()
{
  kernel::manager< MPIManager >.synchronize();
}

void
copy_model( const std::string& oldmodname, const std::string& newmodname, const Dictionary& dict )
{
  kernel::manager< ModelManager >.copy_model( oldmodname, newmodname, dict );
}

void
set_model_defaults( const std::string& component, const Dictionary& dict )
{
  if ( kernel::manager< ModelManager >.set_model_defaults( component, dict ) )
  {
    return;
  }

  if ( kernel::manager< IOManager >.is_valid_recording_backend( component ) )
  {
    kernel::manager< IOManager >.set_recording_backend_status( component, dict );
    return;
  }

  throw UnknownComponent( component );
}

Dictionary
get_model_defaults( const std::string& component )
{
  try
  {
    const size_t model_id = kernel::manager< ModelManager >.get_node_model_id( component );
    return kernel::manager< ModelManager >.get_node_model( model_id )->get_status();
  }
  catch ( UnknownModelName& )
  {
    // ignore errors; throw at the end of the function if that's reached
  }

  try
  {
    const size_t synapse_model_id = kernel::manager< ModelManager >.get_synapse_model_id( component );
    return kernel::manager< ModelManager >.get_connector_defaults( synapse_model_id );
  }
  catch ( UnknownSynapseType& )
  {
    // ignore errors; throw at the end of the function if that's reached
  }

  if ( kernel::manager< IOManager >.is_valid_recording_backend( component ) )
  {
    return kernel::manager< IOManager >.get_recording_backend_status( component );
  }

  throw UnknownComponent( component );
  return Dictionary();  // supress missing return value warning; never reached
}

ParameterPTR
create_parameter( const any_type& value )
{
  return std::visit(
    [ &value ]( auto&& val ) -> ParameterPTR
    {
      using T = std::decay_t< decltype( val ) >;
      if constexpr ( std::is_same_v< T, ParameterPTR > )
      {
        return val;
      }
      else if constexpr ( std::is_same_v< T, double > or std::is_same_v< T, long > or std::is_same_v< T, Dictionary > )
      {
        return create_parameter( static_cast< const T& >( val ) );
      }
      else
      {
        throw BadProperty(
          std::string( "Parameter must be parametertype, constant or dictionary, got " ) + get_typename( value ) );
      }
    },
    value );
}

ParameterPTR
create_parameter( const double value )
{
  const auto param = new ConstantParameter( value );
  return ParameterPTR( param );
}

ParameterPTR
create_parameter( const long value )
{
  const auto param = new ConstantParameter( value );
  return ParameterPTR( param );
}

ParameterPTR
create_parameter( const Dictionary& param_dict )
{
  // The dictionary should only have a single key, which is the name of
  // the parameter type to create.
  if ( param_dict.size() != 1 )
  {
    throw BadProperty( "Parameter definition dictionary must contain one single key only." );
  }
  const std::string& n = param_dict.begin()->first;
  const Dictionary& pdict = param_dict.get< Dictionary >( n );
  pdict.init_access_flags();
  ParameterPTR parameter = create_parameter( n, pdict );
  pdict.all_entries_accessed( "create_parameter", "param" );
  return parameter;
}

ParameterPTR
create_parameter( const std::string& name, const Dictionary& d )
{
  // The parameter factory will create the parameter
  return ParameterPTR( parameter_factory_().create( name, d ) );
}

ParameterFactory&
parameter_factory_( void )
{
  static ParameterFactory factory;
  return factory;
}

MaskFactory&
mask_factory_( void )
{
  static MaskFactory factory;
  return factory;
}

double
get_value( const ParameterPTR param )
{
  RngPtr rng = get_rank_synced_rng();
  return param->value( rng, nullptr );
}

bool
is_spatial( const ParameterPTR param )
{
  return param->is_spatial();
}

std::vector< double >
apply( const ParameterPTR param, const NodeCollectionPTR nc )
{
  std::vector< double > result;
  result.reserve( nc->size() );
  RngPtr rng = get_rank_synced_rng();
  for ( auto it = nc->begin(); it < nc->end(); ++it )
  {
    auto node = kernel::manager< NodeManager >.get_node_or_proxy( ( *it ).node_id );
    result.push_back( param->value( rng, node ) );
  }
  return result;
}

std::vector< double >
apply( const ParameterPTR param, const Dictionary& positions )
{
  auto source_nc = positions.get< NodeCollectionPTR >( names::source );
  auto targets = positions.get< std::vector< std::vector< double > > >( names::targets );
  return param->apply( source_nc, targets );
}

NodeCollectionPTR
node_collection_array_index( NodeCollectionPTR nc, const long* array, unsigned long n )
{
  assert( nc->size() >= n );
  std::vector< size_t > node_ids;
  node_ids.reserve( n );

  for ( auto node_ptr = array; node_ptr != array + n; ++node_ptr )
  {
    node_ids.push_back( nc->operator[]( *node_ptr ) );
  }
  return NodeCollection::create( node_ids );
}

NodeCollectionPTR
node_collection_array_index( NodeCollectionPTR nc, const bool* array, unsigned long n )
{
  assert( nc->size() == n );
  std::vector< size_t > node_ids;
  node_ids.reserve( n );

  auto nc_it = nc->begin();
  for ( auto node_ptr = array; node_ptr != array + n; ++node_ptr, ++nc_it )
  {
    if ( *node_ptr )
    {
      node_ids.push_back( ( *nc_it ).node_id );
    }
  }
  return NodeCollection::create( node_ids );
}

std::vector< size_t >
node_collection_to_array( NodeCollectionPTR node_collection, const std::string& selection )
{
  return node_collection->to_array( selection );
}

AbstractMask*
create_doughnut( const Dictionary& d )
{
  // The doughnut (actually an annulus) is created using a DifferenceMask
  Position< 2 > center( 0, 0 );
  if ( d.known( names::anchor ) )
  {
    center = d.get< std::vector< double > >( names::anchor );
  }

  const double outer = d.get< double >( names::outer_radius );
  const double inner = d.get< double >( names::inner_radius );
  if ( inner >= outer )
  {
    throw BadProperty(
      "nest::create_doughnut: "
      "inner_radius < outer_radius required." );
  }

  BallMask< 2 > outer_circle( center, outer );
  BallMask< 2 > inner_circle( center, inner );

  return new DifferenceMask< 2 >( outer_circle, inner_circle );
}

void
message( const VerbosityLevel level,
  const std::string& function,
  const std::string& message,
  const std::string& file,
  const size_t line )
{
  kernel::manager< LoggingManager >.publish_log( level, function, message, file, line );
}

}  // namespace nest
