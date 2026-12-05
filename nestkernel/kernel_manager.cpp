/*
 *  kernel_manager.cpp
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

#include "kernel_manager.h"

#include <assert.h>
#include <stdexcept>
#include <stdlib.h>

// Include concrete manager headers only in the implementation.
#include "compose.hpp"
#include "config.h"
#include "connection_manager.h"
#include "event_delivery_manager.h"
#include "io_manager.h"
#include "logging_manager.h"
#include "model_manager.h"
#include "modelrange_manager.h"
#include "module_manager.h"
#include "mpi_manager.h"
#include "music_manager.h"
#include "node_manager.h"
#include "random_manager.h"
#include "simulation_manager.h"
#include "sp_manager.h"
#include "vp_manager.h"

namespace nest
{

namespace
{

bool managers_created_ = false;

/**
 * Construct manager `ManagerT` in its storage.
 *
 * Placement new starts the lifetime of the manager object inside the union kernel::manager_storage< ManagerT >, after
 * which kernel::manager< ManagerT > refers to a valid object. See the description in kernel_manager.h.
 */
template < typename ManagerT >
void
construct_manager_()
{
  ::new ( static_cast< void* >( &kernel::manager_storage< ManagerT >.object ) ) ManagerT();
}

}  // namespace

void
kernel::create_managers()
{
  if ( managers_created_ )
  {
    return;
  }

  // Construction order: a manager's constructor may only use managers constructed before it. Keep this order
  // identical to KernelManager::managers, which determines the order of initialize() and finalize().
  // KernelManager comes last, as its constructor only stores the addresses of the other managers.
  construct_manager_< LoggingManager >();
  construct_manager_< MPIManager >();
  construct_manager_< VPManager >();
  construct_manager_< ModuleManager >();
  construct_manager_< RandomManager >();
  construct_manager_< SimulationManager >();
  construct_manager_< ModelRangeManager >();
  construct_manager_< ConnectionManager >();
  construct_manager_< SPManager >();
  construct_manager_< EventDeliveryManager >();
  construct_manager_< IOManager >();
  construct_manager_< ModelManager >();
  construct_manager_< MUSICManager >();
  construct_manager_< NodeManager >();
  construct_manager_< KernelManager >();

  managers_created_ = true;
}

bool
kernel::managers_created()
{
  return managers_created_;
}

Dictionary
KernelManager::get_build_info_()
{
  // Exit codes
  constexpr unsigned int EXITCODE_UNKNOWN_ERROR = 10;
  constexpr unsigned int EXITCODE_USERABORT = 15;
  constexpr unsigned int EXITCODE_EXCEPTION = 125;
  constexpr unsigned int EXITCODE_SCRIPTERROR = 126;
  constexpr unsigned int EXITCODE_FATAL = 127;

  // The range 200-215 is reserved for test skipping exitcodes. Any new codes must
  // also be added to testsuite/do_tests_sh.in.
  constexpr unsigned int EXITCODE_SKIPPED = 200;
  constexpr unsigned int EXITCODE_SKIPPED_NO_MPI = 201;
  constexpr unsigned int EXITCODE_SKIPPED_HAVE_MPI = 202;
  constexpr unsigned int EXITCODE_SKIPPED_NO_THREADING = 203;
  constexpr unsigned int EXITCODE_SKIPPED_NO_GSL = 204;
  constexpr unsigned int EXITCODE_SKIPPED_NO_MUSIC = 205;

  Dictionary build_info;

  build_info[ "version" ] = std::string( NEST_VERSION );
  build_info[ "exitcode" ] = EXIT_SUCCESS;
  build_info[ "built" ] = std::string( String::compose( "%1 %2", __DATE__, __TIME__ ) );
  build_info[ "datadir" ] = std::string( NEST_INSTALL_PREFIX "/" NEST_INSTALL_DATADIR );
  build_info[ "docdir" ] = std::string( NEST_INSTALL_PREFIX "/" NEST_INSTALL_DOCDIR );
  build_info[ "prefix" ] = std::string( NEST_INSTALL_PREFIX );
  build_info[ "host" ] = std::string( NEST_HOST );
  build_info[ "hostos" ] = std::string( NEST_HOSTOS );
  build_info[ "hostvendor" ] = std::string( NEST_HOSTVENDOR );
  build_info[ "hostcpu" ] = std::string( NEST_HOSTCPU );

#ifdef _OPENMP
  build_info[ "have_threads" ] = true;
  build_info[ "threads_model" ] = std::string( "openmp" );
#else
  build_info[ "have_threads" ] = false;
#endif

#ifdef HAVE_MPI
  build_info[ "have_mpi" ] = true;
  build_info[ "mpiexec" ] = std::string( MPIEXEC );
  build_info[ "mpiexec_numproc_flag" ] = std::string( MPIEXEC_NUMPROC_FLAG );
  build_info[ "mpiexec_max_numprocs" ] = std::string( MPIEXEC_MAX_NUMPROCS );
  build_info[ "mpiexec_preflags" ] = std::string( MPIEXEC_PREFLAGS );
  build_info[ "mpiexec_postflags" ] = std::string( MPIEXEC_POSTFLAGS );
#else
  build_info[ "have_mpi" ] = false;
#endif

#ifdef HAVE_GSL
  build_info[ "have_gsl" ] = true;
#else
  build_info[ "have_gsl" ] = false;
#endif

#ifdef HAVE_BOOST
  build_info[ "have_boost" ] = true;
#else
  build_info[ "have_boost" ] = false;
#endif

#ifdef HAVE_MUSIC
  build_info[ "have_music" ] = true;
#else
  build_info[ "have_music" ] = false;
#endif

#ifdef HAVE_SIONLIB
  build_info[ "have_sionlib" ] = true;
#else
  build_info[ "have_sionlib" ] = false;
#endif

#ifdef HAVE_OPENEB
  build_info[ "have_openeb" ] = true;
#else
  build_info[ "have_openeb" ] = false;
#endif

#ifdef HAVE_HDF5
  build_info[ "have_hdf5" ] = true;
#else
  build_info[ "have_hdf5" ] = false;
#endif

#ifdef NDEBUG
  build_info[ "ndebug" ] = true;
#else
  build_info[ "ndebug" ] = false;
#endif

  Dictionary exitcodes;

  exitcodes[ "success" ] = EXIT_SUCCESS;
  exitcodes[ "skipped" ] = EXITCODE_SKIPPED;
  exitcodes[ "skipped_no_mpi" ] = EXITCODE_SKIPPED_NO_MPI;
  exitcodes[ "skipped_have_mpi" ] = EXITCODE_SKIPPED_HAVE_MPI;
  exitcodes[ "skipped_no_threading" ] = EXITCODE_SKIPPED_NO_THREADING;
  exitcodes[ "skipped_no_gsl" ] = EXITCODE_SKIPPED_NO_GSL;
  exitcodes[ "skipped_no_music" ] = EXITCODE_SKIPPED_NO_MUSIC;
  exitcodes[ "scripterror" ] = EXITCODE_SCRIPTERROR;
  exitcodes[ "abort" ] = NEST_EXITCODE_ABORT;
  exitcodes[ "userabort" ] = EXITCODE_USERABORT;
  exitcodes[ "segfault" ] = NEST_EXITCODE_SEGFAULT;
  exitcodes[ "exception" ] = EXITCODE_EXCEPTION;
  exitcodes[ "fatal" ] = EXITCODE_FATAL;
  exitcodes[ "unknownerror" ] = EXITCODE_UNKNOWN_ERROR;

  build_info[ "test_exitcodes" ] = exitcodes;

  return build_info;
}

KernelManager::KernelManager()
  : fingerprint_( 0 )
  , managers( { &kernel::manager< LoggingManager >,
      &kernel::manager< MPIManager >,
      &kernel::manager< VPManager >,
      &kernel::manager< ModuleManager >,
      &kernel::manager< RandomManager >,
      &kernel::manager< SimulationManager >,
      &kernel::manager< ModelRangeManager >,
      &kernel::manager< ConnectionManager >,
      &kernel::manager< SPManager >,
      &kernel::manager< EventDeliveryManager >,
      &kernel::manager< IOManager >,
      &kernel::manager< ModelManager >,
      &kernel::manager< MUSICManager >,
      &kernel::manager< NodeManager > } )
  , initialized_( false )
{
}

KernelManager::~KernelManager()
{
}

void
KernelManager::initialize( const bool adjust_number_of_threads_or_rng_only )
{
  assert( not adjust_number_of_threads_or_rng_only );
  assert( kernel::managers_created() );

  for ( auto& manager : managers )
  {
    manager->initialize( /* adjust_number_of_threads_or_rng_only */ false );
  }

  ++fingerprint_;
  initialized_ = true;
  FULL_LOGGING_ONLY( dump_.open( String::compose(
    "dump_%1_%2.log", kernel::manager< MPIManager >.get_num_processes(), kernel::manager< MPIManager >.get_rank() )
      .c_str() ); )
}

void
KernelManager::prepare()
{
  for ( auto manager : managers )
  {
    manager->prepare();
  }
}

void
KernelManager::cleanup()
{
  for ( auto it = managers.rbegin(); it != managers.rend(); ++it )
  {
    ( *it )->cleanup();
  }
}

void
KernelManager::finalize( const bool adjust_number_of_threads_or_rng_only )
{
  assert( not adjust_number_of_threads_or_rng_only );

  FULL_LOGGING_ONLY( dump_.close(); )

  for ( auto it = managers.rbegin(); it != managers.rend(); ++it )
  {
    ( *it )->finalize( /* adjust_number_of_threads_or_rng_only */ false );
  }
  initialized_ = false;
}

void
KernelManager::reset()
{
  finalize();
  initialize();
}

void
KernelManager::change_number_of_threads( size_t new_num_threads )
{
  // Inputs are checked in VPManager::set_status().
  // Just double check here that all values are legal.
  assert( kernel::manager< NodeManager >.size() == 0 );
  assert( not kernel::manager< ConnectionManager >.get_user_set_delay_extrema() );
  assert( not kernel::manager< SimulationManager >.has_been_simulated() );
  assert( not kernel::manager< SPManager >.is_structural_plasticity_enabled() or new_num_threads == 1 );

  // Finalize in reverse order of initialization with old thread number set
  for ( auto it = managers.rbegin(); it != managers.rend(); ++it )
  {
    ( *it )->finalize( /* adjust_number_of_threads_or_rng_only */ true );
  }

  kernel::manager< VPManager >.set_num_threads( new_num_threads );

  // Initialize in original order with new number of threads set
  for ( auto& manager : managers )
  {
    manager->initialize( /* adjust_number_of_threads_or_rng_only */ true );
  }

  // Finalizing deleted all register components. Now that all infrastructure
  // is in place again, we can tell modules to re-register the components
  // they provide.
  kernel::manager< ModuleManager >.reinitialize_dynamic_modules();

  // Prepare timers and set the number of threads for multi-threaded timers
  kernel::manager< SimulationManager >.reset_timers_for_preparation();
  kernel::manager< SimulationManager >.reset_timers_for_dynamics();
  kernel::manager< EventDeliveryManager >.reset_timers_for_preparation();
  kernel::manager< EventDeliveryManager >.reset_timers_for_dynamics();
}

void
KernelManager::set_status( const Dictionary& dict )
{
  assert( is_initialized() );

  for ( auto& manager : managers )
  {
    manager->set_status( dict );
  }
}

void
KernelManager::get_status( Dictionary& dict )
{
  assert( is_initialized() );

  for ( auto& manager : managers )
  {
    manager->get_status( dict );
  }

  dict[ "build_info" ] = get_build_info_();
  if ( NEST_HOSTOS == std::string( "linux" ) )
  {
    dict[ "memory_size" ] = static_cast< long >( get_memsize_linux_() );
  }
  else if ( NEST_HOSTOS == std::string( "darwin" ) )
  {
    dict[ "memory_size" ] = static_cast< long >( get_memsize_darwin_() );
  }
  else
  {
    // Not available for this OS.
    dict[ "memory_size" ] = -1;
  }
}

void
KernelManager::write_to_dump( const std::string& msg )
{
#pragma omp critical
  // In critical section to avoid any garbling of output.
  {
    dump_ << msg << std::endl << std::flush;
  }
}

bool
KernelManager::is_initialized() const
{
  return initialized_;
}

unsigned long
KernelManager::get_fingerprint() const
{
  return fingerprint_;
}

#ifdef __linux__

#include <fstream>
#include <sstream>

size_t
KernelManager::get_memsize_linux_() const
{
  // code based on mistral.ai
  std::ifstream file( "/proc/self/status" );
  if ( not file.is_open() )
  {
    throw std::runtime_error( "Could not open /proc/self/status" );
  }

  std::string line;
  while ( std::getline( file, line ) )
  {
    if ( line.rfind( "VmSize:", 0 ) == 0 )
    {
      std::istringstream stream( line );
      std::string key;
      size_t value;
      std::string unit;
      stream >> key >> value >> unit;
      file.close();
      if ( unit != "kB" )
      {
        throw std::runtime_error( "VmSize not reported in kB" );
      }
      return value;
    }
  }

  file.close();
  throw std::runtime_error( "VmSize not found in /proc/self/status" );
}

#else

size_t
KernelManager::get_memsize_linux_() const
{
  assert( false || "Only implemented on Linux systems." );
  return 0;
}

#endif


#if defined __APPLE__

#include <mach/mach.h>

size_t
KernelManager::get_memsize_darwin_() const
{
  struct task_basic_info t_info;
  mach_msg_type_number_t t_info_count = TASK_BASIC_INFO_COUNT;

  kern_return_t result = task_info( mach_task_self(), TASK_BASIC_INFO, ( task_info_t ) &t_info, &t_info_count );
  assert( result == KERN_SUCCESS || "Problem occurred during getting of task_info." );

  // For macOS, vmsize is not informative, it is an extremly large address range, usually O(2^40).
  // resident_size gives the most reasonable information. Information is in bytes, thus divide.
  return t_info.resident_size / 1024;
}

#else

size_t
KernelManager::get_memsize_darwin_() const
{
  assert( false || "Only implemented on macOS." );
  return 0;
}

#endif

}  // namespace nest
