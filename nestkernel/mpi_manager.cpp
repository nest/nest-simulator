/*
 *  mpi_manager.cpp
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

#include "mpi_manager.h"

// C++ includes:
#include <algorithm>
#include <cstdlib>

// Includes from libnestutil:
#include "stopwatch_impl.h"

// Includes from nestkernel:
#include "kernel_manager.h"
#include "mpi_manager_impl.h"
#include "nest_types.h"


namespace nest
{
#ifdef HAVE_MPI

template <>
MPI_Datatype MPI_Type< int >::type = MPI_INT;
template <>
MPI_Datatype MPI_Type< double >::type = MPI_DOUBLE;
template <>
MPI_Datatype MPI_Type< long >::type = MPI_LONG;
template <>
MPI_Datatype MPI_Type< unsigned int >::type = MPI_INT;
template <>
MPI_Datatype MPI_Type< unsigned long >::type = MPI_UNSIGNED_LONG;

#endif /* #ifdef HAVE_MPI */

MPIManager::MPIManager()
  : num_processes_( 1 )
  , rank_( 0 )
  , send_buffer_size_( 0 )
  , recv_buffer_size_( 0 )
  , use_mpi_( false )
  , buffer_size_target_data_( 2 * num_processes_ )
  , buffer_size_spike_data_( 2 * num_processes_ )
  , max_buffer_size_target_data_( 16777216 )
  , adaptive_target_buffers_( true )
  , growth_factor_buffer_spike_data_( 1.5 )
  , growth_factor_buffer_target_data_( 1.5 )
  , shrink_factor_buffer_spike_data_( 1.1 )
  , send_recv_count_spike_data_per_rank_( 0 )
  , send_recv_count_target_data_per_rank_( 0 )
#ifdef HAVE_MORPH
  , buffer_size_target_data_long_delay_( 1 )
  , buffer_size_spike_data_long_delay_( 1 )
  , send_recv_count_spike_data_per_rank_long_delay_( 0 )
  , send_recv_count_target_data_per_rank_long_delay_( 0 )
  , comm_local_ranks_()
  , idx_in_comm_local_group_()
#endif
#ifdef HAVE_MPI
  , comm_step_( std::vector< int >() )
  , COMM_OVERFLOW_ERROR( std::numeric_limits< unsigned int >::max() )
  , comm( 0 )
#ifdef HAVE_MORPH
  , comm_local_( MPI_COMM_NULL )
#endif
  , MPI_OFFGRID_SPIKE( 0 )
#endif
{
}

#ifndef HAVE_MPI

void
MPIManager::init_mpi( int*, char*** )
{
  // if ! HAVE_MPI, initialize process entries for 1 rank
  // use 2 processes entries (need at least two
  // entries per process to use flag of first entry as validity and
  // last entry to communicate end of communication)
  kernel().mpi_manager.set_buffer_size_target_data( 2 );
  kernel().mpi_manager.set_buffer_size_spike_data( 2 );

  recv_counts_secondary_events_in_int_per_rank_.resize( 1, 0 );
  recv_displacements_secondary_events_in_int_per_rank_.resize( 1, 0 );
  send_counts_secondary_events_in_int_per_rank_.resize( 1, 0 );
  send_displacements_secondary_events_in_int_per_rank_.resize( 1, 0 );
}

#else /* HAVE_MPI */

void
MPIManager::set_communicator( MPI_Comm global_comm )
{
  comm = global_comm;
  MPI_Comm_size( comm, &num_processes_ );
  MPI_Comm_rank( comm, &rank_ );
  recv_buffer_size_ = send_buffer_size_ * get_num_processes();

  // use at least 2 * number of processes entries (need at least two
  // entries per process to use flag of first entry as validity and
  // last entry to communicate end of communication)
  kernel().mpi_manager.set_buffer_size_target_data( 2 * kernel().mpi_manager.get_num_processes() );
  kernel().mpi_manager.set_buffer_size_spike_data( 2 * kernel().mpi_manager.get_num_processes() );
#ifdef HAVE_MORPH
  kernel().mpi_manager.set_buffer_size_target_data_long_delay( 2 * kernel().mpi_manager.get_num_processes() );
  kernel().mpi_manager.set_buffer_size_spike_data_long_delay( 2 * kernel().mpi_manager.get_num_processes() );

  // By default, the local group of morph consists of this process only.
  set_comm_local_ranks( { rank_ } );
#endif
}

#ifdef HAVE_MORPH
void
MPIManager::set_comm_local_ranks( const std::vector< long >& ranks )
{
  std::vector< int > new_ranks( ranks.begin(), ranks.end() );
  std::sort( new_ranks.begin(), new_ranks.end() );

  // Local checks. The processes decide together, so that either all raise or all reach the collective calls below.
  std::string error;
  if ( new_ranks.empty() )
  {
    error = "comm_local_ranks must not be empty.";
  }
  else if ( std::adjacent_find( new_ranks.begin(), new_ranks.end() ) != new_ranks.end() )
  {
    error = "comm_local_ranks must not contain a rank twice.";
  }
  else if ( new_ranks.front() < 0 or new_ranks.back() >= num_processes_ )
  {
    error = String::compose( "comm_local_ranks must contain ranks between 0 and %1.", num_processes_ - 1 );
  }
  else if ( not std::binary_search( new_ranks.begin(), new_ranks.end(), rank_ ) )
  {
    error = String::compose( "comm_local_ranks of process %1 must contain its own rank.", rank_ );
  }
  if ( any_true( not error.empty() ) )
  {
    throw BadProperty( error.empty() ? "comm_local_ranks is invalid on another process." : error );
  }

  // Global check: the groups must partition the processes. A group is identified by its smallest rank; all members
  // of a group must pass the same group, and every process naming the same smallest rank must be a member. A group
  // consisting of this process only needs no check if all processes use such groups, as after initialization.
  if ( num_processes_ > 1 )
  {
    std::vector< long > group_first( num_processes_, 0 );
    std::vector< long > group_size( num_processes_, 0 );
    group_first[ rank_ ] = new_ranks.front();
    group_size[ rank_ ] = new_ranks.size();
    const bool only_self = new_ranks.size() == 1;
    if ( not kernel().mpi_manager.any_true( not only_self ) )
    {
      // all processes form groups of one; consistent by construction
    }
    else
    {
      communicate( group_first );
      communicate( group_size );
      bool consistent = true;
      for ( int r = 0; r < num_processes_; ++r )
      {
        const bool member = std::binary_search( new_ranks.begin(), new_ranks.end(), r );
        const bool same_group =
          group_first[ r ] == new_ranks.front() and group_size[ r ] == static_cast< long >( new_ranks.size() );
        if ( member != same_group )
        {
          consistent = false;
        }
      }
      if ( kernel().mpi_manager.any_true( not consistent ) )
      {
        throw BadProperty(
          "comm_local_ranks must partition the processes: every process must pass the ranks of its own group." );
      }
    }
  }

  if ( comm_local_ != MPI_COMM_NULL )
  {
    MPI_Comm_free( &comm_local_ );
  }
  MPI_Group group_global;
  MPI_Comm_group( comm, &group_global );
  MPI_Group group_local;
  MPI_Group_incl( group_global, new_ranks.size(), new_ranks.data(), &group_local );
  MPI_Comm_create_group( comm, group_local, 0, &comm_local_ );
  MPI_Group_free( &group_local );
  MPI_Group_free( &group_global );

  comm_local_ranks_ = new_ranks;
  idx_in_comm_local_group_.assign( num_processes_, -1 );
  for ( size_t idx = 0; idx < comm_local_ranks_.size(); ++idx )
  {
    idx_in_comm_local_group_[ comm_local_ranks_[ idx ] ] = idx;
  }
}

void
MPIManager::communicate_Alltoall_short_path_( void* send_buffer, void* recv_buffer, const unsigned int send_recv_count )
{
  MPI_Alltoall( send_buffer,
    send_recv_count,
    MPI_UNSIGNED,
    recv_buffer,
    send_recv_count,
    MPI_UNSIGNED,
    kernel().connection_manager.is_morph_active() ? comm_local_ : comm );
}

void
MPIManager::synchronize_short_path()
{
  MPI_Barrier( kernel().connection_manager.is_morph_active() ? comm_local_ : comm );
}
#endif

void
MPIManager::init_mpi( int* argc, char** argv[] )
{
  int init;
  MPI_Initialized( &init );

  if ( init == 0 )
  {
#ifdef HAVE_MUSIC
    kernel().music_manager.init_music( argc, argv );
    // get a communicator from MUSIC
    set_communicator( static_cast< MPI_Comm >( kernel().music_manager.communicator() ) );
#else  /* #ifdef HAVE_MUSIC */
    int provided_thread_level;
    MPI_Init_thread( argc, argv, MPI_THREAD_FUNNELED, &provided_thread_level );
    set_communicator( MPI_COMM_WORLD );
#endif /* #ifdef HAVE_MUSIC */
  }
  else
  {
#ifdef HAVE_MUSIC
    LOG( VerbosityLevel::ERROR,
      "MPIManager::init_mpi()",
      "When compiled with MUSIC, NEST must be initialized before any other modules that call MPI_Init(). "
      "Calling MPI_Abort()." );
    comm = MPI_COMM_WORLD;
    mpi_abort( 1 );
#else
    set_communicator( MPI_COMM_WORLD );
#endif
  }

  recv_counts_secondary_events_in_int_per_rank_.resize( get_num_processes(), 0 );
  recv_displacements_secondary_events_in_int_per_rank_.resize( get_num_processes(), 0 );
  send_counts_secondary_events_in_int_per_rank_.resize( get_num_processes(), 0 );
  send_displacements_secondary_events_in_int_per_rank_.resize( get_num_processes(), 0 );

  // create off-grid-spike type for MPI communication
  // creating derived datatype
  OffGridSpike::assert_datatype_compatibility_();
  MPI_Datatype source_types[ 2 ];
  int blockcounts[ 2 ];
  MPI_Aint offsets[ 2 ];
  MPI_Aint start_address, address;
  OffGridSpike ogs( 0, 0.0 );

  // OffGridSpike.node_id
  offsets[ 0 ] = 0;
  source_types[ 0 ] = MPI_DOUBLE;
  blockcounts[ 0 ] = 1;

  // OffGridSpike.offset
  MPI_Get_address( &( ogs.node_id_ ), &start_address );
  MPI_Get_address( &( ogs.offset_ ), &address );
  offsets[ 1 ] = address - start_address;
  source_types[ 1 ] = MPI_DOUBLE;
  blockcounts[ 1 ] = 1;

  // generate and commit struct
  MPI_Type_create_struct( 2, blockcounts, offsets, source_types, &MPI_OFFGRID_SPIKE );
  MPI_Type_commit( &MPI_OFFGRID_SPIKE );

  use_mpi_ = true;
}

#endif /* #ifdef HAVE_MPI */

void
MPIManager::initialize( const bool adjust_number_of_threads_or_rng_only )
{
  if ( adjust_number_of_threads_or_rng_only )
  {
    return;
  }

#ifdef HAVE_MORPH
  // ResetKernel restores the default local group of morph: this process only.
  if ( use_mpi_ )
  {
    set_comm_local_ranks( { rank_ } );
  }
#endif

#ifndef HAVE_MPI
  char* pmix_rank_set = std::getenv( "PMIX_RANK" );  // set by OpenMPI's launcher
  char* pmi_rank_set = std::getenv( "PMI_RANK" );    // set by MPICH's launcher
  const bool mpi_launcher_or_mpi4py_used = pmix_rank_set or pmi_rank_set;

  long mpi_num_procs = 0;
  char* mpi_localnranks = std::getenv( "MPI_LOCALNRANKS" );
  if ( mpi_localnranks )
  {
    mpi_num_procs = std::atoi( mpi_localnranks );
  }

  char* ompi_comm_world_size = std::getenv( "OMPI_COMM_WORLD_SIZE" );
  if ( ompi_comm_world_size )
  {
    mpi_num_procs = std::atoi( ompi_comm_world_size );
  }

  if ( mpi_launcher_or_mpi4py_used and mpi_num_procs > 1 )
  {
    LOG( VerbosityLevel::FATAL,
      "MPIManager::initialize()",
      "You seem to be using NEST via an MPI launcher like mpirun, mpiexec or srun "
      "although NEST was not compiled with MPI support. Please see the NEST "
      "documentation about parallel and distributed computing. Exiting." );
    std::exit( 127 );
  }
#endif
}

void
MPIManager::finalize( const bool )
{
}

void
MPIManager::set_status( const Dictionary& dict )
{
  dict.update_value( names::adaptive_target_buffers, adaptive_target_buffers_ );

  long mbstd = 0;
  if ( dict.update_value( names::max_buffer_size_target_data, mbstd ) )
  {
    if ( mbstd < 2 * num_processes_ )
    {
      throw BadProperty( "max_buffer_size_target_data ≥ 2 * nest.num_processes required." );
    }
    max_buffer_size_target_data_ = mbstd;

    // enforce maximum
    if ( buffer_size_target_data_ > max_buffer_size_target_data_ )
    {
      set_buffer_size_target_data( max_buffer_size_target_data_ );
    }
  }

  long new_buffer_size_target_data = buffer_size_target_data_;
  dict.update_value( names::buffer_size_target_data, new_buffer_size_target_data );
  if ( new_buffer_size_target_data < 2 * num_processes_
    or new_buffer_size_target_data > static_cast< long >( max_buffer_size_target_data_ ) )
  {
    throw BadProperty( "2 * nest.num_processes ≤ buffer_size_target_data ≤ max_buffer_size_target_data required." );
  }
  if ( new_buffer_size_target_data != static_cast< long >( buffer_size_target_data_ ) )
  {
    set_buffer_size_target_data( new_buffer_size_target_data );
  }

  long new_buffer_size_spike_data = buffer_size_spike_data_;
  dict.update_value( names::buffer_size_spike_data, new_buffer_size_spike_data );
  if ( new_buffer_size_spike_data != static_cast< long >( buffer_size_spike_data_ ) )
  {
    set_buffer_size_spike_data( new_buffer_size_spike_data );
  }

#ifdef HAVE_MORPH
  long new_buffer_size_spike_data_long_delay = buffer_size_spike_data_long_delay_;
  dict.update_value( names::buffer_size_spike_data_long_delay, new_buffer_size_spike_data_long_delay );
  if ( new_buffer_size_spike_data_long_delay != static_cast< long >( buffer_size_spike_data_long_delay_ ) )
  {
    // The long path is exchanged among all processes; each needs at least two entries, as set in set_communicator().
    if ( new_buffer_size_spike_data_long_delay < 2 * num_processes_ )
    {
      throw BadProperty(
        String::compose( "buffer_size_spike_data_long_delay must be at least twice the number of processes (%1).",
          2 * num_processes_ ) );
    }
    set_buffer_size_spike_data_long_delay( new_buffer_size_spike_data_long_delay );
  }
#endif

  dict.update_value( names::growth_factor_buffer_spike_data, growth_factor_buffer_spike_data_ );
  double new_growth_factor_buffer_target_data = 0;
  if ( dict.update_value( names::growth_factor_buffer_target_data, new_growth_factor_buffer_target_data ) )
  {
    // A factor below 1 would shrink the buffer in each round, below 2 * nest.num_processes.
    // Written as not( x ≥ 1 ) to reject NaN as well.
    if ( not( new_growth_factor_buffer_target_data >= 1 ) )
    {
      throw BadProperty( "growth_factor_buffer_target_data ≥ 1 required." );
    }
    growth_factor_buffer_target_data_ = new_growth_factor_buffer_target_data;
  }

  dict.update_value( names::shrink_factor_buffer_spike_data, shrink_factor_buffer_spike_data_ );

#ifdef HAVE_MORPH
  std::vector< long > new_comm_local_ranks;
  if ( dict.update_value( names::comm_local_ranks, new_comm_local_ranks ) )
  {
    std::vector< long > sorted_ranks( new_comm_local_ranks );
    std::sort( sorted_ranks.begin(), sorted_ranks.end() );
    // Processes that keep their group take part in the collective calls of set_comm_local_ranks() if any group
    // changes.
    const bool changed =
      not std::equal( sorted_ranks.begin(), sorted_ranks.end(), comm_local_ranks_.begin(), comm_local_ranks_.end() );
    if ( any_true( changed ) )
    {
      if ( kernel().simulation_manager.has_been_simulated() )
      {
        throw KernelException( "comm_local_ranks cannot be changed after the simulation has started." );
      }
      // The checks of new connections depend on the local group (see ConnectionManager::connect_()); connections on
      // any process count.
      if ( any_true( kernel().connection_manager.get_num_connections() > 0 ) )
      {
        throw KernelException( "comm_local_ranks must be set before connections are created." );
      }
      set_comm_local_ranks( new_comm_local_ranks );
    }
  }
#else
  if ( dict.known( names::comm_local_ranks ) or dict.known( names::buffer_size_spike_data_long_delay ) )
  {
    throw KernelException(
      "Kernel parameters 'comm_local_ranks' and 'buffer_size_spike_data_long_delay' require "
      "morph: NEST was built without morph (-Dwith-morph=ON)." );
  }
#endif
}

void
MPIManager::get_status( Dictionary& dict )
{
  dict[ names::num_processes ] = num_processes_;
  dict[ names::mpi_rank ] = rank_;
  dict[ names::adaptive_target_buffers ] = adaptive_target_buffers_;
  dict[ names::buffer_size_target_data ] = static_cast< long >( buffer_size_target_data_ );
  dict[ names::buffer_size_spike_data ] = static_cast< long >( buffer_size_spike_data_ );
#ifdef HAVE_MORPH
  dict[ names::buffer_size_spike_data_long_delay ] = static_cast< long >( buffer_size_spike_data_long_delay_ );
#endif
  dict[ names::send_buffer_size_secondary_events ] =
    static_cast< long >( get_send_buffer_size_secondary_events_in_int() );
  dict[ names::recv_buffer_size_secondary_events ] =
    static_cast< long >( get_recv_buffer_size_secondary_events_in_int() );
  dict[ names::max_buffer_size_target_data ] = static_cast< long >( max_buffer_size_target_data_ );
  dict[ names::growth_factor_buffer_spike_data ] = growth_factor_buffer_spike_data_;
  dict[ names::growth_factor_buffer_target_data ] = growth_factor_buffer_target_data_;
#ifdef HAVE_MORPH
  dict[ names::comm_local_ranks ] = std::vector< long >( comm_local_ranks_.begin(), comm_local_ranks_.end() );
#endif
}

#ifdef HAVE_MPI

void
MPIManager::mpi_finalize( int exitcode )
{
  MPI_Type_free( &MPI_OFFGRID_SPIKE );
#ifdef HAVE_MORPH
  if ( comm_local_ != MPI_COMM_NULL )
  {
    MPI_Comm_free( &comm_local_ );
  }
#endif

  int finalized;
  MPI_Finalized( &finalized );

  int initialized;
  MPI_Initialized( &initialized );

  if ( finalized == 0 and initialized == 1 )
  {
    if ( exitcode == 0 )
    {
      kernel().music_manager.music_finalize();  // calls MPI_Finalize()
    }
    else
    {
      LOG( VerbosityLevel::INFO, "MPIManager::finalize()", "Calling MPI_Abort() due to errors in the script." );
      mpi_abort( exitcode );
    }
  }
}

#else /* #ifdef HAVE_MPI */

void
MPIManager::mpi_finalize( int )
{
}

#endif /* #ifdef HAVE_MPI */

#ifdef HAVE_MPI

void
MPIManager::mpi_abort( int exitcode )
{
  MPI_Abort( comm, exitcode );
}


std::string
MPIManager::get_processor_name()
{
  char name[ 1024 ];
  int len;
  MPI_Get_processor_name( name, &len );
  name[ len ] = '\0';
  return name;
}

void
MPIManager::communicate( std::vector< size_t >& local_nodes, std::vector< size_t >& global_nodes )
{
  const size_t num_procs = get_num_processes();

  // We need to work with int in much what follows, because several MPI_Allgatherv() arguments must be int.
  assert( local_nodes.size() <= std::numeric_limits< int >::max() );
  const int num_local_nodes = static_cast< int >( local_nodes.size() );

  // Get number of nodes per rank and total.
  std::vector< int > num_nodes_per_rank( num_procs );
  num_nodes_per_rank[ get_rank() ] = num_local_nodes;
  communicate( num_nodes_per_rank );
  const int num_globals = std::accumulate( num_nodes_per_rank.begin(), num_nodes_per_rank.end(), 0 );
  if ( num_globals == 0 )
  {
    return;  // Must return here to avoid passing address to empty global_nodes below
  }

  global_nodes.resize( num_globals, 0L );

  // Set up displacements vector. Entry i specifies the displacement (relative
  // to recv_buffer ) at which to place the incoming data from process i
  std::vector< int > displacements( num_procs, 0 );
  for ( size_t i = 1; i < num_procs; ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + num_nodes_per_rank.at( i - 1 );
  }

  // Avoid dereferencing empty vector. As long as sendcount is 0, we can pass any pointer for sendbuf.
  size_t dummy = 0;
  MPI_Allgatherv( num_local_nodes > 0 ? &local_nodes[ 0 ] : &dummy,
    num_local_nodes,
    MPI_Type< size_t >::type,
    &global_nodes[ 0 ],
    &num_nodes_per_rank[ 0 ],
    &displacements[ 0 ],
    MPI_Type< size_t >::type,
    comm );
}

void
MPIManager::communicate( std::vector< unsigned int >& send_buffer,
  std::vector< unsigned int >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  if ( get_num_processes() == 1 )  // purely thread-based
  {
    displacements[ 0 ] = 0;
    if ( static_cast< unsigned int >( recv_buffer_size_ ) < send_buffer.size() )
    {
      recv_buffer_size_ = send_buffer_size_ = send_buffer.size();
      recv_buffer.resize( recv_buffer_size_ );
    }
    recv_buffer.swap( send_buffer );
  }
  else
  {
    communicate_Allgather( send_buffer, recv_buffer, displacements );
  }
}

void
MPIManager::communicate_Allgather( std::vector< unsigned int >& send_buffer,
  std::vector< unsigned int >& recv_buffer,
  std::vector< int >& displacements )
{
  std::vector< int > recv_counts( get_num_processes(), send_buffer_size_ );

  // attempt Allgather
  if ( send_buffer.size() == static_cast< unsigned int >( send_buffer_size_ ) )
  {
    MPI_Allgather(
      &send_buffer[ 0 ], send_buffer_size_, MPI_UNSIGNED, &recv_buffer[ 0 ], send_buffer_size_, MPI_UNSIGNED, comm );
  }
  else
  {
    // DEC cxx required 0U literal, HEP 2007-03-26
    std::vector< unsigned int > overflow_buffer( send_buffer_size_, 0U );
    overflow_buffer[ 0 ] = COMM_OVERFLOW_ERROR;
    overflow_buffer[ 1 ] = send_buffer.size();
    MPI_Allgather( &overflow_buffer[ 0 ],
      send_buffer_size_,
      MPI_UNSIGNED,
      &recv_buffer[ 0 ],
      send_buffer_size_,
      MPI_UNSIGNED,
      comm );
  }
  // check for overflow condition
  int disp = 0;
  unsigned int max_recv_count = send_buffer_size_;
  bool overflow = false;
  for ( size_t pid = 0; pid < get_num_processes(); ++pid )
  {
    unsigned int block_disp = pid * send_buffer_size_;
    displacements[ pid ] = disp;
    if ( recv_buffer[ block_disp ] == COMM_OVERFLOW_ERROR )
    {
      overflow = true;
      recv_counts[ pid ] = recv_buffer[ block_disp + 1 ];
      if ( static_cast< unsigned int >( recv_counts[ pid ] ) > max_recv_count )
      {
        max_recv_count = recv_counts[ pid ];
      }
    }
    disp += recv_counts[ pid ];
  }

  // do Allgatherv if necessary
  if ( overflow )
  {
    recv_buffer.resize( disp, 0 );
    MPI_Allgatherv( &send_buffer[ 0 ],
      send_buffer.size(),
      MPI_UNSIGNED,
      &recv_buffer[ 0 ],
      &recv_counts[ 0 ],
      &displacements[ 0 ],
      MPI_UNSIGNED,
      comm );
    send_buffer_size_ = max_recv_count;
    recv_buffer_size_ = send_buffer_size_ * get_num_processes();
  }
}

template < typename T >
void
MPIManager::communicate_Allgather( std::vector< T >& send_buffer,
  std::vector< T >& recv_buffer,
  std::vector< int >& displacements )
{
  std::vector< int > recv_counts( get_num_processes(), send_buffer_size_ );

  // attempt Allgather
  if ( send_buffer.size() == static_cast< unsigned int >( send_buffer_size_ ) )
  {
    MPI_Allgather( &send_buffer[ 0 ],
      send_buffer_size_,
      MPI_Type< T >::type,
      &recv_buffer[ 0 ],
      send_buffer_size_,
      MPI_Type< T >::type,
      comm );
  }
  else
  {
    // DEC cxx required 0U literal, HEP 2007-03-26
    std::vector< unsigned int > overflow_buffer( send_buffer_size_, 0U );
    overflow_buffer[ 0 ] = COMM_OVERFLOW_ERROR;
    overflow_buffer[ 1 ] = send_buffer.size();
    MPI_Allgather( &overflow_buffer[ 0 ],
      send_buffer_size_,
      MPI_Type< T >::type,
      &recv_buffer[ 0 ],
      send_buffer_size_,
      MPI_Type< T >::type,
      comm );
  }
  // check for overflow condition
  int disp = 0;
  unsigned int max_recv_count = send_buffer_size_;
  bool overflow = false;
  for ( size_t pid = 0; pid < get_num_processes(); ++pid )
  {
    unsigned int block_disp = pid * send_buffer_size_;
    displacements[ pid ] = disp;
    if ( recv_buffer[ block_disp ] == COMM_OVERFLOW_ERROR )
    {
      overflow = true;
      recv_counts[ pid ] = recv_buffer[ block_disp + 1 ];
      if ( static_cast< unsigned int >( recv_counts[ pid ] ) > max_recv_count )
      {
        max_recv_count = recv_counts[ pid ];
      }
    }
    disp += recv_counts[ pid ];
  }

  // do Allgatherv if necessary
  if ( overflow )
  {
    recv_buffer.resize( disp, 0 );
    MPI_Allgatherv( &send_buffer[ 0 ],
      send_buffer.size(),
      MPI_Type< T >::type,
      &recv_buffer[ 0 ],
      &recv_counts[ 0 ],
      &displacements[ 0 ],
      MPI_Type< T >::type,
      comm );
    send_buffer_size_ = max_recv_count;
    recv_buffer_size_ = send_buffer_size_ * get_num_processes();
  }
}

void
MPIManager::communicate( std::vector< OffGridSpike >& send_buffer,
  std::vector< OffGridSpike >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  if ( get_num_processes() == 1 )  // purely thread-based
  {
    displacements[ 0 ] = 0;
    if ( static_cast< unsigned int >( recv_buffer_size_ ) < send_buffer.size() )
    {
      recv_buffer_size_ = send_buffer_size_ = send_buffer.size();
      recv_buffer.resize( recv_buffer_size_ );
    }
    recv_buffer.swap( send_buffer );
  }
  else
  {
    communicate_Allgather( send_buffer, recv_buffer, displacements );
  }
}

void
MPIManager::communicate_Allgather( std::vector< OffGridSpike >& send_buffer,
  std::vector< OffGridSpike >& recv_buffer,
  std::vector< int >& displacements )
{
  std::vector< int > recv_counts( get_num_processes(), send_buffer_size_ );
  // attempt Allgather
  if ( send_buffer.size() == static_cast< unsigned int >( send_buffer_size_ ) )
  {
    MPI_Allgather( &send_buffer[ 0 ],
      send_buffer_size_,
      MPI_OFFGRID_SPIKE,
      &recv_buffer[ 0 ],
      send_buffer_size_,
      MPI_OFFGRID_SPIKE,
      comm );
  }
  else
  {
    std::vector< OffGridSpike > overflow_buffer( send_buffer_size_ );
    overflow_buffer[ 0 ] = OffGridSpike( COMM_OVERFLOW_ERROR, 0.0 );
    overflow_buffer[ 1 ] = OffGridSpike( send_buffer.size(), 0.0 );
    MPI_Allgather( &overflow_buffer[ 0 ],
      send_buffer_size_,
      MPI_OFFGRID_SPIKE,
      &recv_buffer[ 0 ],
      send_buffer_size_,
      MPI_OFFGRID_SPIKE,
      comm );
  }

  // check for overflow condition
  int disp = 0;
  unsigned int max_recv_count = send_buffer_size_;
  bool overflow = false;
  for ( size_t pid = 0; pid < get_num_processes(); ++pid )
  {
    unsigned int block_disp = pid * send_buffer_size_;
    displacements[ pid ] = disp;
    if ( ( recv_buffer[ block_disp ] ).get_node_id() == COMM_OVERFLOW_ERROR )
    {
      overflow = true;
      recv_counts[ pid ] = ( recv_buffer[ block_disp + 1 ] ).get_node_id();
      if ( static_cast< unsigned int >( recv_counts[ pid ] ) > max_recv_count )
      {
        max_recv_count = recv_counts[ pid ];
      }
    }
    disp += recv_counts[ pid ];
  }

  // do Allgatherv if necessary
  if ( overflow )
  {
    recv_buffer.resize( disp );
    MPI_Allgatherv( &send_buffer[ 0 ],
      send_buffer.size(),
      MPI_OFFGRID_SPIKE,
      &recv_buffer[ 0 ],
      &recv_counts[ 0 ],
      &displacements[ 0 ],
      MPI_OFFGRID_SPIKE,
      comm );
    send_buffer_size_ = max_recv_count;
    recv_buffer_size_ = send_buffer_size_ * get_num_processes();
  }
}

void
MPIManager::communicate( std::vector< double >& send_buffer,
  std::vector< double >& recv_buffer,
  std::vector< int >& displacements )
{
  // get size of buffers
  std::vector< int > n_nodes( get_num_processes() );
  n_nodes[ get_rank() ] = send_buffer.size();
  communicate( n_nodes );
  // Set up displacements vector.
  displacements.resize( get_num_processes(), 0 );
  for ( size_t i = 1; i < get_num_processes(); ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + n_nodes.at( i - 1 );
  }

  // Calculate total number of node data items to be gathered.
  size_t n_globals = std::accumulate( n_nodes.begin(), n_nodes.end(), 0 );

  if ( n_globals != 0 )
  {
    recv_buffer.resize( n_globals, 0.0 );
    communicate_Allgatherv( send_buffer, recv_buffer, displacements, n_nodes );
  }
  else
  {
    recv_buffer.clear();
  }
}

void
MPIManager::communicate( std::vector< unsigned long >& send_buffer,
  std::vector< unsigned long >& recv_buffer,
  std::vector< int >& displacements )
{
  // get size of buffers
  std::vector< int > n_nodes( num_processes_ );
  n_nodes[ rank_ ] = send_buffer.size();
  communicate( n_nodes );
  // Set up displacements vector.
  displacements.resize( num_processes_, 0 );
  for ( int i = 1; i < num_processes_; ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + n_nodes.at( i - 1 );
  }

  // Calculate total number of node data items to be gathered.
  size_t n_globals = std::accumulate( n_nodes.begin(), n_nodes.end(), 0 );

  if ( n_globals != 0 )
  {
    recv_buffer.resize( n_globals, 0.0 );
    communicate_Allgatherv( send_buffer, recv_buffer, displacements, n_nodes );
  }
  else
  {
    recv_buffer.clear();
  }
}

void
MPIManager::communicate( std::vector< int >& send_buffer,
  std::vector< int >& recv_buffer,
  std::vector< int >& displacements )
{
  // get size of buffers
  std::vector< int > n_nodes( num_processes_ );
  n_nodes[ rank_ ] = send_buffer.size();
  communicate( n_nodes );
  // Set up displacements vector.
  displacements.resize( num_processes_, 0 );
  for ( int i = 1; i < num_processes_; ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + n_nodes.at( i - 1 );
  }

  // Calculate total number of node data items to be gathered.
  size_t n_globals = std::accumulate( n_nodes.begin(), n_nodes.end(), 0 );

  if ( n_globals != 0 )
  {
    recv_buffer.resize( n_globals, 0.0 );
    communicate_Allgatherv( send_buffer, recv_buffer, displacements, n_nodes );
  }
  else
  {
    recv_buffer.clear();
  }
}

void
MPIManager::communicate( double send_val, std::vector< double >& recv_buffer )
{
  recv_buffer.resize( get_num_processes() );
  MPI_Allgather( &send_val, 1, MPI_DOUBLE, &recv_buffer[ 0 ], 1, MPI_DOUBLE, comm );
}


/**
 * communicate function for sending set-up information
 */
void
MPIManager::communicate( std::vector< int >& buffer )
{
  communicate_Allgather( buffer );
}

void
MPIManager::communicate( std::vector< long >& buffer )
{
  communicate_Allgather( buffer );
}

void
MPIManager::communicate_Allgather( std::vector< int >& buffer )
{
  // avoid aliasing, see http://www.mpi-forum.org/docs/mpi-11-html/node10.html
  int my_val = buffer[ get_rank() ];
  MPI_Allgather( &my_val, 1, MPI_INT, &buffer[ 0 ], 1, MPI_INT, comm );
}

void
MPIManager::communicate_Allreduce_sum_in_place( double buffer )
{
  MPI_Allreduce( MPI_IN_PLACE, &buffer, 1, MPI_Type< double >::type, MPI_SUM, comm );
}

void
MPIManager::communicate_Allreduce_sum_in_place( std::vector< double >& buffer )
{
  MPI_Allreduce( MPI_IN_PLACE, &buffer[ 0 ], buffer.size(), MPI_Type< double >::type, MPI_SUM, comm );
}

void
MPIManager::communicate_Allreduce_sum_in_place( std::vector< int >& buffer )
{
  MPI_Allreduce( MPI_IN_PLACE, &buffer[ 0 ], buffer.size(), MPI_Type< int >::type, MPI_SUM, comm );
}

void
MPIManager::communicate_Allreduce_sum( std::vector< double >& send_buffer, std::vector< double >& recv_buffer )
{
  assert( recv_buffer.size() == send_buffer.size() );
  MPI_Allreduce( &send_buffer[ 0 ], &recv_buffer[ 0 ], send_buffer.size(), MPI_Type< double >::type, MPI_SUM, comm );
}

bool
MPIManager::equal_cross_ranks( const double value )
{
  // Flipping the sign of one argument to check both min and max values.
  double values[ 2 ];
  values[ 0 ] = -value;
  values[ 1 ] = value;
  MPI_Allreduce( MPI_IN_PLACE, &values, 2, MPI_DOUBLE, MPI_MIN, comm );
  return values[ 0 ] == -values[ 1 ] and values[ 1 ] != -std::numeric_limits< double >::infinity();
}

void
MPIManager::communicate_Allgather( std::vector< long >& buffer )
{
  // avoid aliasing, see http://www.mpi-forum.org/docs/mpi-11-html/node10.html
  long my_val = buffer[ get_rank() ];
  MPI_Allgather( &my_val, 1, MPI_LONG, &buffer[ 0 ], 1, MPI_LONG, comm );
}

void
MPIManager::communicate_Alltoall_( void* send_buffer, void* recv_buffer, const unsigned int send_recv_count )
{
  MPI_Alltoall( send_buffer, send_recv_count, MPI_UNSIGNED, recv_buffer, send_recv_count, MPI_UNSIGNED, comm );
}

void
MPIManager::communicate_Alltoallv_( void* send_buffer,
  const int* send_counts,
  const int* send_displacements,
  void* recv_buffer,
  const int* recv_counts,
  const int* recv_displacements )
{
  MPI_Alltoallv( send_buffer,
    send_counts,
    send_displacements,
    MPI_UNSIGNED,
    recv_buffer,
    recv_counts,
    recv_displacements,
    MPI_UNSIGNED,
    comm );
}

void
MPIManager::communicate_recv_counts_secondary_events()
{

  communicate_Alltoall(
    recv_counts_secondary_events_in_int_per_rank_, send_counts_secondary_events_in_int_per_rank_, 1 );

  std::partial_sum( send_counts_secondary_events_in_int_per_rank_.begin(),
    send_counts_secondary_events_in_int_per_rank_.end() - 1,
    send_displacements_secondary_events_in_int_per_rank_.begin() + 1 );
}

void
MPIManager::synchronize()
{
  MPI_Barrier( comm );
}


// any_true: takes a single bool, exchanges with all other processes,
// and returns "true" if one or more processes provide "true"
bool
MPIManager::any_true( const bool my_bool )
{
  if ( get_num_processes() == 1 )
  {
    return my_bool;
  }

  const int my_int = my_bool;
  int global_int;
  MPI_Allreduce( &my_int, &global_int, 1, MPI_INT, MPI_LOR, comm );
  return global_int == 1;
}

// average communication time for a packet size of num_bytes using Allgather
double
MPIManager::time_communicate( int num_bytes, int samples )
{
  if ( get_num_processes() == 1 )
  {
    return 0.0;
  }
  unsigned int packet_length = num_bytes / sizeof( unsigned int );
  if ( packet_length < 1 )
  {
    packet_length = 1;
  }
  std::vector< unsigned int > test_send_buffer( packet_length );
  std::vector< unsigned int > test_recv_buffer( packet_length * get_num_processes() );
  // start time measurement here
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > stopwatch;
  stopwatch.start();
  for ( int i = 0; i < samples; ++i )
  {
    MPI_Allgather(
      &test_send_buffer[ 0 ], packet_length, MPI_UNSIGNED, &test_recv_buffer[ 0 ], packet_length, MPI_UNSIGNED, comm );
  }
  // finish time measurement here
  stopwatch.stop();
  return stopwatch.elapsed() / samples;
}

// average communication time for a packet size of num_bytes using Allgatherv
double
MPIManager::time_communicatev( int num_bytes, int samples )
{
  if ( get_num_processes() == 1 )
  {
    return 0.0;
  }
  unsigned int packet_length = num_bytes / sizeof( unsigned int );
  if ( packet_length < 1 )
  {
    packet_length = 1;
  }
  std::vector< unsigned int > test_send_buffer( packet_length );
  std::vector< unsigned int > test_recv_buffer( packet_length * get_num_processes() );
  std::vector< int > n_nodes( get_num_processes(), packet_length );
  std::vector< int > displacements( get_num_processes(), 0 );

  for ( size_t i = 1; i < get_num_processes(); ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + n_nodes.at( i - 1 );
  }

  // start time measurement here
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > stopwatch;
  stopwatch.start();
  for ( int i = 0; i < samples; ++i )
  {
    communicate_Allgatherv( test_send_buffer, test_recv_buffer, displacements, n_nodes );
  }

  // finish time measurement here
  stopwatch.stop();
  return stopwatch.elapsed() / samples;
}

// average communication time for a packet size of num_bytes
double
MPIManager::time_communicate_offgrid( int num_bytes, int samples )
{
  if ( get_num_processes() == 1 )
  {
    return 0.0;
  }
  unsigned int packet_length = num_bytes / sizeof( OffGridSpike );
  if ( packet_length < 1 )
  {
    packet_length = 1;
  }
  std::vector< OffGridSpike > test_send_buffer( packet_length );
  std::vector< OffGridSpike > test_recv_buffer( packet_length * get_num_processes() );
  // start time measurement here
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > stopwatch;
  stopwatch.start();
  for ( int i = 0; i < samples; ++i )
  {
    MPI_Allgather( &test_send_buffer[ 0 ],
      packet_length,
      MPI_OFFGRID_SPIKE,
      &test_recv_buffer[ 0 ],
      packet_length,
      MPI_OFFGRID_SPIKE,
      comm );
  }
  // finish time measurement here
  stopwatch.stop();
  return stopwatch.elapsed() / samples;
}

// average communication time for a packet size of num_bytes using Alltoall
double
MPIManager::time_communicate_alltoall( int num_bytes, int samples )
{
  if ( get_num_processes() == 1 )
  {
    return 0.0;
  }
  unsigned int packet_length = num_bytes / sizeof( unsigned int );         // this size should be sent to each process
  unsigned int total_packet_length = packet_length * get_num_processes();  // total size of send and receive buffers
  if ( total_packet_length < 1 )
  {
    total_packet_length = 1;
  }
  std::vector< unsigned int > test_send_buffer( total_packet_length );
  std::vector< unsigned int > test_recv_buffer( total_packet_length );
  // start time measurement here
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > stopwatch;
  stopwatch.start();
  for ( int i = 0; i < samples; ++i )
  {
    MPI_Alltoall(
      &test_send_buffer[ 0 ], packet_length, MPI_UNSIGNED, &test_recv_buffer[ 0 ], packet_length, MPI_UNSIGNED, comm );
  }
  // finish time measurement here
  stopwatch.stop();
  return stopwatch.elapsed() / samples;
}

// average communication time for a packet size of num_bytes using Alltoallv
double
MPIManager::time_communicate_alltoallv( int num_bytes, int samples )
{
  if ( get_num_processes() == 1 )
  {
    return 0.0;
  }
  unsigned int packet_length = num_bytes / sizeof( unsigned int );         // this size should be sent to each process
  unsigned int total_packet_length = packet_length * get_num_processes();  // total size of send and receive buffers
  if ( total_packet_length < 1 )
  {
    total_packet_length = 1;
  }
  std::vector< unsigned int > test_send_buffer( total_packet_length );
  std::vector< unsigned int > test_recv_buffer( total_packet_length );
  std::vector< int > n_nodes( get_num_processes(), packet_length );
  std::vector< int > displacements( get_num_processes(), 0 );

  for ( size_t i = 1; i < get_num_processes(); ++i )
  {
    displacements.at( i ) = displacements.at( i - 1 ) + n_nodes.at( i - 1 );
  }

  // start time measurement here
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > stopwatch;
  stopwatch.start();
  for ( int i = 0; i < samples; ++i )
  {
    MPI_Alltoallv( &test_send_buffer[ 0 ],
      &n_nodes[ 0 ],
      &displacements[ 0 ],
      MPI_UNSIGNED,
      &test_recv_buffer[ 0 ],
      &n_nodes[ 0 ],
      &displacements[ 0 ],
      MPI_UNSIGNED,
      comm );
  }
  // finish time measurement here
  stopwatch.stop();
  return stopwatch.elapsed() / samples;
}

#else /* #ifdef HAVE_MPI */

// communicate (on-grid) if compiled without MPI
void
MPIManager::communicate( std::vector< unsigned int >& send_buffer,
  std::vector< unsigned int >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  displacements[ 0 ] = 0;
  if ( static_cast< size_t >( recv_buffer_size_ ) < send_buffer.size() )
  {
    recv_buffer_size_ = send_buffer_size_ = send_buffer.size();
    recv_buffer.resize( recv_buffer_size_ );
  }
  recv_buffer.swap( send_buffer );
}

// communicate (off-grid) if compiled without MPI
void
MPIManager::communicate( std::vector< OffGridSpike >& send_buffer,
  std::vector< OffGridSpike >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  displacements[ 0 ] = 0;
  if ( static_cast< size_t >( recv_buffer_size_ ) < send_buffer.size() )
  {
    recv_buffer_size_ = send_buffer_size_ = send_buffer.size();
    recv_buffer.resize( recv_buffer_size_ );
  }
  recv_buffer.swap( send_buffer );
}

void
MPIManager::communicate( std::vector< double >& send_buffer,
  std::vector< double >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  displacements[ 0 ] = 0;
  recv_buffer.swap( send_buffer );
}

void
MPIManager::communicate( std::vector< unsigned long >& send_buffer,
  std::vector< unsigned long >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  displacements[ 0 ] = 0;
  recv_buffer.swap( send_buffer );
}

void
MPIManager::communicate( std::vector< int >& send_buffer,
  std::vector< int >& recv_buffer,
  std::vector< int >& displacements )
{
  displacements.resize( num_processes_, 0 );
  displacements[ 0 ] = 0;
  recv_buffer.swap( send_buffer );
}

void
MPIManager::communicate( double send_val, std::vector< double >& recv_buffer )
{
  recv_buffer.resize( 1 );
  recv_buffer[ 0 ] = send_val;
}

void
MPIManager::communicate( std::vector< size_t >&, std::vector< size_t >& )
{
}

void
MPIManager::communicate_Allreduce_sum_in_place( double )
{
}

void
MPIManager::communicate_Allreduce_sum_in_place( std::vector< double >& )
{
}

void
MPIManager::communicate_Allreduce_sum_in_place( std::vector< int >& )
{
}

void
MPIManager::communicate_Allreduce_sum( std::vector< double >& send_buffer, std::vector< double >& recv_buffer )
{
  recv_buffer.swap( send_buffer );
}

bool
MPIManager::equal_cross_ranks( const double )
{
  return true;
}

void
MPIManager::communicate_recv_counts_secondary_events()
{
  // since we only have one process, the send count is equal to the recv count
  send_counts_secondary_events_in_int_per_rank_ = recv_counts_secondary_events_in_int_per_rank_;

  // since we only have one process, the send displacement is zero
  assert( send_displacements_secondary_events_in_int_per_rank_.size() == 1 );
  send_displacements_secondary_events_in_int_per_rank_[ 0 ] = 0;
}

#endif /* #ifdef HAVE_MPI  */

}  // namespace nest
