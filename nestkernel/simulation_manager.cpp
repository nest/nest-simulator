/*
 *  simulation_manager.cpp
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

#include "simulation_manager.h"

// C includes:
#include <sys/time.h>

// C++ includes:
#include <iomanip>
#include <limits>
#include <vector>

// Includes from libnestutil:
#include "compose.hpp"
#include "numerics.h"

// Includes from nestkernel:
#include "axonal_delay_archiving_node.h"
#include "event_delivery_manager.h"
#include "kernel_manager.h"
#include "stopwatch_impl.h"


namespace nest
{
SimulationManager::SimulationManager()
  : clock_( Time::tic( 0L ) )
  , slice_( 0L )
  , to_do_( 0L )
  , to_do_total_( 0L )
  , from_step_( 0L )
  , to_step_( 0L )  // consistent with to_do_ == 0
  , t_real_( 0L )
  , prepared_( false )
  , simulating_( false )
  , simulated_( false )
  , inconsistent_state_( false )
  , print_time_( false )
  , use_wfr_( true )
  , wfr_comm_interval_( 1.0 )
  , wfr_tol_( 0.0001 )
  , wfr_max_iterations_( 15 )
  , wfr_interpolation_order_( 3 )
  , update_time_limit_( std::numeric_limits< double >::infinity() )
  , min_update_time_( std::numeric_limits< double >::infinity() )
  , max_update_time_( -std::numeric_limits< double >::infinity() )
  , tree_barrier_( std::make_unique< TreeBarrierControl_ >() )
  , eprop_update_interval_( 1000. )
  , eprop_learning_window_( 1000. )
  , eprop_reset_neurons_on_update_( true )
{
}

void
SimulationManager::initialize( const bool adjust_number_of_threads_or_rng_only )
{
  if ( adjust_number_of_threads_or_rng_only )
  {
    return;
  }

  Time::reset_to_defaults();
  Time::reset_resolution();

  clock_.set_to_zero();
  clock_.calibrate();

  to_do_ = 0;
  to_do_total_ = 0;
  slice_ = 0;
  from_step_ = 0;
  to_step_ = 0;  // consistent with to_do_ = 0
  t_real_ = 0;

  prepared_ = false;
  simulating_ = false;
  simulated_ = false;
  inconsistent_state_ = false;
  print_time_ = false;
  tree_barrier_->use_ = false;
  tree_barrier_->fan_in_ = 8;
  tree_barrier_->single_ = false;
  use_wfr_ = true;

  wfr_comm_interval_ = 1.0;
  wfr_tol_ = 0.0001;
  wfr_max_iterations_ = 15;
  wfr_interpolation_order_ = 3;
  update_time_limit_ = std::numeric_limits< double >::infinity();
  min_update_time_ = std::numeric_limits< double >::infinity();
  max_update_time_ = -std::numeric_limits< double >::infinity();

  reset_timers_for_preparation();
  reset_timers_for_dynamics();

#ifdef CYCLE_TIMERS
  cycle_time_log_.clear();
#endif
}

void
SimulationManager::finalize( const bool )
{
}

void
SimulationManager::reset_timers_for_preparation()
{
  sw_communicate_prepare_.reset();
  sw_gather_target_data_.reset();
}

void
SimulationManager::reset_timers_for_dynamics()
{
  sw_simulate_.reset();
  sw_gather_spike_data_.reset();
  sw_gather_secondary_data_.reset();
  sw_update_.reset();
  sw_deliver_spike_data_.reset();
  sw_deliver_secondary_data_.reset();
}

void
SimulationManager::set_status( const Dictionary& d )
{
  // Create an instance of time converter here to capture the current
  // representation of time objects: TICS_PER_MS and TICS_PER_STEP
  // will be stored in time_converter.
  // This object can then be used to convert times in steps
  // (e.g. Connection::delay_) or tics to the new representation.
  // We pass this object to ConnectionManager::calibrate to update
  // all time objects in the connection system to the new representation.
  // MH 08-04-14
  TimeConverter time_converter;

  double time;
  if ( d.update_value( names::biological_time, time ) )
  {
    if ( time != 0.0 )
    {
      throw BadProperty( "The simulation time can only be set to 0.0." );
    }

    if ( clock_ > TimeZero )
    {
      // reset only if time has passed
      LOG( VerbosityLevel::WARNING,
        "SimulationManager::set_status",
        "Simulation time reset to t=0.0. Resetting the simulation time is not "
        "fully supported in NEST at present. Some spikes may be lost, and "
        "stimulation devices may behave unexpectedly. PLEASE REVIEW YOUR "
        "SIMULATION OUTPUT CAREFULLY!" );

      clock_ = Time::step( 0 );
      from_step_ = 0;
      slice_ = 0;
      // clear all old spikes
      kernel().event_delivery_manager.configure_spike_data_buffers();
    }
  }

  d.update_value( names::print_time, print_time_ );
  d.update_value( names::tree_barrier, tree_barrier_->use_ );
  long fan_in = tree_barrier_->fan_in_;
  if ( d.update_value( names::tree_barrier_fan_in, fan_in ) )
  {
    if ( fan_in < 2 )
    {
      throw BadProperty( "tree_barrier_fan_in >= 2 required." );
    }
    tree_barrier_->fan_in_ = fan_in;
  }
  d.update_value( names::single_cycle_barrier, tree_barrier_->single_ );

  // tics_per_ms and resolution must come after local_num_thread /
  // total_num_threads because they might reset the network and the time
  // representation
  long tics_per_ms = 0;
  bool tics_per_ms_updated = d.update_value( names::tics_per_ms, tics_per_ms );
  double resd = 0.0;
  bool res_updated = d.update_value( names::resolution, resd );

  if ( tics_per_ms_updated or res_updated )
  {
    std::vector< std::string > errors;
    if ( kernel().node_manager.size() > 0 )
    {
      errors.push_back( "Nodes have already been created" );
    }
    if ( has_been_simulated() )
    {
      errors.push_back( "Network has been simulated" );
    }
    if ( kernel().model_manager.are_model_defaults_modified() )
    {
      errors.push_back( "Model defaults were modified" );
    }

    if ( errors.size() == 1 )
    {
      throw KernelException( errors[ 0 ] + ": time representation cannot be changed." );
    }
    if ( errors.size() > 1 )
    {
      std::string msg = "Time representation unchanged. Error conditions:";
      for ( auto& error : errors )
      {
        msg += " " + error + ".";
      }
      throw KernelException( msg );
    }

    // only allow TICS_PER_MS to be changed together with resolution
    if ( res_updated and tics_per_ms_updated )
    {
      if ( resd < 1.0 / tics_per_ms )
      {
        throw KernelException( "Resolution must be greater than or equal to one tic. Value unchanged." );
      }
      else if ( not is_integer( resd * tics_per_ms ) )
      {
        throw KernelException( "Resolution must be a multiple of the tic length. Value unchanged." );
      }
      else
      {
        const double old_res = Time::get_resolution().get_ms();
        const tic_t old_tpms = Time::get_resolution().get_tics_per_ms();

        Time::set_resolution( tics_per_ms, resd );
        // adjust to new resolution
        clock_.calibrate();
        // adjust delays in the connection system to new resolution
        kernel().connection_manager.calibrate( time_converter );
        kernel().model_manager.calibrate( time_converter );

        std::string msg =
          String::compose( "Tics per ms and resolution changed from %1 tics and %2 ms to %3 tics and %4 ms.",
            old_tpms,
            old_res,
            tics_per_ms,
            resd );
        LOG( VerbosityLevel::INFO, "SimulationManager::set_status", msg );

        // make sure that wfr communication interval is always greater or equal
        // to resolution if no wfr is used explicitly set wfr_comm_interval
        // to resolution because communication in every step is needed
        if ( wfr_comm_interval_ < Time::get_resolution().get_ms() or not use_wfr_ )
        {
          wfr_comm_interval_ = Time::get_resolution().get_ms();
        }
      }
    }
    else if ( res_updated )  // only resolution changed
    {
      if ( resd < Time::get_ms_per_tic() )
      {
        throw KernelException( "Resolution must be greater than or equal to one tic. Value unchanged." );
      }
      else if ( not is_integer( resd / Time::get_ms_per_tic() ) )
      {
        throw KernelException( "Resolution must be a multiple of the tic length. Value unchanged." );
      }
      else
      {
        const double old_res = Time::get_resolution().get_ms();

        Time::set_resolution( resd );
        clock_.calibrate();  // adjust to new resolution
        // adjust delays in the connection system to new resolution
        kernel().connection_manager.calibrate( time_converter );
        kernel().model_manager.calibrate( time_converter );

        std::string msg = String::compose( "Temporal resolution changed from %1 to %2 ms.", old_res, resd );
        LOG( VerbosityLevel::INFO, "SimulationManager::set_status", msg );

        // make sure that wfr communication interval is always greater or equal
        // to resolution if no wfr is used explicitly set wfr_comm_interval
        // to resolution because communication in every step is needed
        if ( wfr_comm_interval_ < Time::get_resolution().get_ms() or not use_wfr_ )
        {
          wfr_comm_interval_ = Time::get_resolution().get_ms();
        }
      }
    }
    else
    {
      throw KernelException( "Change of tics_per_ms requires simultaneous specification of resolution." );
    }
  }

  // The decision whether the waveform relaxation is used
  // must be set before nodes are created.
  // Important: wfr_comm_interval_ may change depending on use_wfr_
  bool wfr;
  if ( d.update_value( names::use_wfr, wfr ) )
  {
    if ( kernel().node_manager.size() > 0 )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "Cannot enable/disable usage of waveform relaxation after nodes have "
        "been created. Please call ResetKernel first." );
      throw KernelException();
    }
    else
    {
      use_wfr_ = wfr;
      // if no wfr is used explicitly set wfr_comm_interval to resolution
      // because communication in every step is needed
      if ( not use_wfr_ )
      {
        wfr_comm_interval_ = Time::get_resolution().get_ms();
      }
    }
  }

  // wfr_comm_interval_ can only be changed if use_wfr_ is true and before
  // connections are created. If use_wfr_ is false wfr_comm_interval_ is set to
  // the resolution whenever the resolution changes.
  double wfr_interval;
  if ( d.update_value( names::wfr_comm_interval, wfr_interval ) )
  {
    if ( not use_wfr_ )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "Cannot set waveform communication interval when usage of waveform "
        "relaxation is disabled. Set use_wfr to true first." );
      throw KernelException();
    }
    else if ( kernel().connection_manager.get_num_connections() != 0 )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "Cannot change waveform communication interval after connections have "
        "been created. Please call ResetKernel first." );
      throw KernelException();
    }
    else if ( wfr_interval < Time::get_resolution().get_ms() )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "Communication interval of the waveform relaxation must be greater or "
        "equal to the resolution of the simulation." );
      throw KernelException();
    }
    else
    {
      LOG( VerbosityLevel::INFO,
        "SimulationManager::set_status",
        "Waveform communication interval changed successfully. " );
      wfr_comm_interval_ = wfr_interval;
    }
  }

  // set the convergence tolerance for the waveform relaxation method
  double tol;
  if ( d.update_value( names::wfr_tol, tol ) )
  {
    if ( tol < 0.0 )
    {
      LOG( VerbosityLevel::ERROR, "SimulationManager::set_status", "Tolerance must be zero or positive" );
      throw KernelException();
    }
    else
    {
      wfr_tol_ = tol;
    }
  }

  // set the maximal number of iterations for the waveform relaxation method
  long max_iter;
  if ( d.update_value( names::wfr_max_iterations, max_iter ) )
  {
    if ( max_iter <= 0 )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "Maximal number of iterations  for the waveform relaxation must be "
        "positive. To disable waveform relaxation set use_wfr instead." );
      throw KernelException();
    }
    else
    {
      wfr_max_iterations_ = max_iter;
    }
  }

  // set the interpolation order for the waveform relaxation method
  long interp_order;
  if ( d.update_value( names::wfr_interpolation_order, interp_order ) )
  {
    if ( ( interp_order < 0 ) or ( interp_order == 2 ) or ( interp_order > 3 ) )
    {
      LOG( VerbosityLevel::ERROR, "SimulationManager::set_status", "Interpolation order must be 0, 1, or 3." );
      throw KernelException();
    }
    else
    {
      wfr_interpolation_order_ = interp_order;
    }
  }

  // update time limit
  double t_new = 0.0;
  if ( d.update_value( names::update_time_limit, t_new ) )
  {
    if ( t_new <= 0 )
    {
      LOG( VerbosityLevel::ERROR, "SimulationManager::set_status", "update_time_limit > 0 required." );
      throw KernelException();
    }

    update_time_limit_ = t_new;
  }

  // eprop update interval
  double eprop_update_interval_new = 0.0;
  if ( d.update_value( names::eprop_update_interval, eprop_update_interval_new ) )
  {
    if ( eprop_update_interval_new <= 0 )
    {
      LOG( VerbosityLevel::ERROR, "SimulationManager::set_status", "eprop_update_interval > 0 required." );
      throw KernelException();
    }

    eprop_update_interval_ = eprop_update_interval_new;
  }

  // eprop learning window
  double eprop_learning_window_new = 0.0;
  if ( d.update_value( names::eprop_learning_window, eprop_learning_window_new ) )
  {
    if ( eprop_learning_window_new <= 0 )
    {
      LOG( VerbosityLevel::ERROR, "SimulationManager::set_status", "eprop_learning_window > 0 required." );
      throw KernelException();
    }
    if ( eprop_learning_window_new > eprop_update_interval_ )
    {
      LOG( VerbosityLevel::ERROR,
        "SimulationManager::set_status",
        "eprop_learning_window <= eprop_update_interval required." );
      throw KernelException();
    }

    eprop_learning_window_ = eprop_learning_window_new;
  }

  d.update_value( names::eprop_reset_neurons_on_update, eprop_reset_neurons_on_update_ );
}

void
SimulationManager::get_status( Dictionary& d )
{
  d[ names::ms_per_tic ] = Time::get_ms_per_tic();
  d[ names::tics_per_ms ] = Time::get_tics_per_ms();
  d[ names::tics_per_step ] =
    static_cast< long >( Time::get_tics_per_step() );  // casting to avoid extra checks of any types
  d[ names::resolution ] = Time::get_resolution().get_ms();

  d[ names::T_min ] = Time::min().get_ms();
  d[ names::T_max ] = Time::max().get_ms();

  d[ names::biological_time ] = get_time().get_ms();
  d[ names::to_do ] = static_cast< long >( to_do_ );  // casting to avoid extra checks of any types
  d[ names::print_time ] = print_time_;
  d[ names::tree_barrier ] = tree_barrier_->use_;
  d[ names::tree_barrier_fan_in ] = static_cast< long >( tree_barrier_->fan_in_ );
  d[ names::single_cycle_barrier ] = tree_barrier_->single_;

  d[ names::prepared ] = prepared_;

  d[ names::use_wfr ] = use_wfr_;
  d[ names::wfr_comm_interval ] = wfr_comm_interval_;
  d[ names::wfr_tol ] = wfr_tol_;
  d[ names::wfr_max_iterations ] = wfr_max_iterations_;
  d[ names::wfr_interpolation_order ] = static_cast< long >( wfr_interpolation_order_ );

  d[ names::update_time_limit ] = update_time_limit_;
  d[ names::min_update_time ] = min_update_time_;
  d[ names::max_update_time ] = max_update_time_;

  sw_simulate_.get_status( d, names::time_simulate, names::time_simulate_cpu );
  sw_communicate_prepare_.get_status( d, names::time_communicate_prepare, names::time_communicate_prepare_cpu );
  sw_gather_spike_data_.get_status( d, names::time_gather_spike_data, names::time_gather_spike_data_cpu );
  sw_gather_secondary_data_.get_status( d, names::time_gather_secondary_data, names::time_gather_secondary_data_cpu );
  sw_update_.get_status( d, names::time_update, names::time_update_cpu );
  sw_gather_target_data_.get_status( d, names::time_gather_target_data, names::time_gather_target_data_cpu );
  sw_deliver_spike_data_.get_status( d, names::time_deliver_spike_data, names::time_deliver_spike_data_cpu );
  sw_deliver_secondary_data_.get_status(
    d, names::time_deliver_secondary_data, names::time_deliver_secondary_data_cpu );

  d[ names::eprop_update_interval ] = eprop_update_interval_;
  d[ names::eprop_learning_window ] = eprop_learning_window_;
  d[ names::eprop_reset_neurons_on_update ] = eprop_reset_neurons_on_update_;

#ifdef CYCLE_TIMERS
  Dictionary log_events;
  cycle_time_log_.to_dict( log_events );
  d[ names::cycle_time_log ] = log_events;
#endif
}

void
SimulationManager::prepare()
{
  assert( kernel().is_initialized() );

  if ( prepared_ )
  {
    std::string msg = "Prepare called twice.";
    LOG( VerbosityLevel::ERROR, "SimulationManager::prepare", msg );
    throw KernelException();
  }

  if ( inconsistent_state_ )
  {
    throw KernelException(
      "Kernel is in inconsistent state after an "
      "earlier error. Please run ResetKernel first." );
  }

  check_structural_plasticity_axonal_delays_();

  // reset profiling timers
  reset_timers_for_dynamics();
  kernel().event_delivery_manager.reset_timers_for_dynamics();

  t_real_ = 0;
  t_slice_begin_ = timeval();  // set to timeval{0, 0} as unset flag
  t_slice_end_ = timeval();    // set to timeval{0, 0} as unset flag

  check_connection_changes_();

  // find shortest and longest delay across all MPI processes
  // this call sets the member variables
  kernel().connection_manager.update_delay_extrema_( true );
  kernel().event_delivery_manager.init_moduli();

  // if at the beginning of a simulation, set up spike buffers
  if ( not simulated_ )
  {
    kernel().event_delivery_manager.configure_spike_data_buffers();
  }

  kernel().node_manager.update_thread_local_node_data();
  kernel().node_manager.prepare_nodes();

  // Nodes created after a Simulate() that ended inside a slice are updated, and can spike, before the connection
  // infrastructure is rebuilt at the start of the next slice; the target table must have their entries by then.
  if ( simulated_ and kernel().node_manager.have_nodes_changed() )
  {
#pragma omp parallel
    {
      kernel().connection_manager.prepare_target_table( kernel().vp_manager.get_thread_id() );
    }
  }

  // we have to do enter_runtime after prepare_nodes, since we use
  // calibrate to map the ports of MUSIC devices, which has to be done
  // before enter_runtime
  if ( not simulated_ )  // only enter the runtime mode once
  {
    double tick = Time::get_resolution().get_ms() * kernel().connection_manager.get_min_delay();
    kernel().music_manager.enter_runtime( tick );
  }
  prepared_ = true;

  // check whether waveform relaxation is used on any MPI process; needs to be called before
  // update_connection_infrastructure() since it resizes coefficient arrays for secondary events
  kernel().node_manager.check_wfr_use();

  // Only update connection infrastructure if we have not simulated yet. Otherwise,
  // there might still be spikes in the event delivery data structures destined for
  // connections that have been deleted. See #3489.
  // We must do this here once before the first simulation round because WFR otherwise
  // cannot do its pre-step in the first time slice.
  if ( not simulated_
    and ( kernel().node_manager.have_nodes_changed() or kernel().connection_manager.connections_have_changed()
      or kernel().connection_manager.compressed_spike_data_copies_changed() ) )
  {
#pragma omp parallel
    {
      const size_t tid = kernel().vp_manager.get_thread_id();
      update_connection_infrastructure( tid );
    }  // of omp parallel
  }
}

void
SimulationManager::assert_valid_simtime( Time const& t )
{
  if ( t == Time::ms( 0.0 ) )
  {
    return;
  }

  if ( t < Time::step( 1 ) )
  {
    LOG( VerbosityLevel::ERROR,
      "SimulationManager::run",
      String::compose( "Simulation time must be >= %1 ms (one time step).", Time::get_resolution().get_ms() ) );
    throw KernelException();
  }

  if ( t.is_finite() )
  {
    Time time1 = clock_ + t;
    if ( not time1.is_finite() )
    {
      std::string msg = String::compose(
        "A clock overflow will occur after %1 of %2 ms. Please reset network "
        "clock first!",
        ( Time::max() - clock_ ).get_ms(),
        t.get_ms() );
      LOG( VerbosityLevel::ERROR, "SimulationManager::run", msg );
      throw KernelException();
    }
  }
  else
  {
    std::string msg = String::compose(
      "The requested simulation time exceeds the largest time NEST can handle "
      "(T_max = %1 ms). Please use a shorter time!",
      Time::max().get_ms() );
    LOG( VerbosityLevel::ERROR, "SimulationManager::run", msg );
    throw KernelException();
  }
}

void
SimulationManager::check_connection_changes_()
{
  // SynapseCollection.disconnect() changes only local connections and can be called on some ranks only, as in
  // `if conns: conns.disconnect()`. update_delay_extrema_() in prepare() and update_() decide on each rank from these
  // flags whether to enter MPI collectives, so all ranks must agree. Checked in builds with assertions.
  if ( kernel().mpi_manager.any_true( kernel().connection_manager.connections_have_changed() )
    and not kernel().connection_manager.connections_have_changed() )
  {
    kernel().connection_manager.set_connections_have_changed();
  }
  assert( kernel().mpi_manager.equal_cross_ranks( kernel().node_manager.have_nodes_changed()
    + 2 * kernel().connection_manager.connections_have_changed()
    + 4 * kernel().connection_manager.compressed_spike_data_copies_changed() ) );

  // The correction entries of neurons with predominantly axonal delays refer to synapses by their local connection
  // index, which the rebuild of the connection infrastructure after a change renumbers, and their buffers are sized
  // in prepare(). The flag of the change agrees across ranks, so either all ranks or none enter any_true() and throw.
  if ( ( simulated_ or prepared_ ) and kernel().connection_manager.connections_have_changed()
    and kernel().mpi_manager.any_true( kernel().connection_manager.have_predominant_axonal_delays() ) )
  {
    throw KernelException(
      "Connections have changed during simulation, which is not allowed when using axonal delays!" );
  }
}

void
SimulationManager::check_structural_plasticity_axonal_delays_()
{
  // have_predominant_axonal_delays() is rank-local, whereas is_structural_plasticity_enabled() agrees across ranks.
  // Check structural plasticity first so all ranks enter any_true() together and skip MPI communication when off.
  if ( kernel().sp_manager.is_structural_plasticity_enabled()
    and kernel().mpi_manager.any_true( kernel().connection_manager.have_predominant_axonal_delays() ) )
  {
    throw KernelException( "Structural plasticity is not compatible with axonal delays!" );
  }
}

void
SimulationManager::run( Time const& t )
{
  assert_valid_simtime( t );

  kernel().random_manager.check_rng_synchrony();

  if ( not prepared_ )
  {
    std::string msg = "Run called without calling Prepare.";
    LOG( VerbosityLevel::ERROR, "SimulationManager::run", msg );
    throw KernelException();
  }

  // Run() does not call prepare(), but update_() rebuilds the connection infrastructure after changes between Run()
  // calls, so the same checks apply.
  check_connection_changes_();
  check_structural_plasticity_axonal_delays_();

  to_do_ += t.get_steps();
  to_do_total_ = to_do_;

  if ( to_do_ == 0 )
  {
    return;
  }

  kernel().io_manager.pre_run_hook();

  // Reset local spike counters within event_delivery_manager
  kernel().event_delivery_manager.reset_counters();

  sw_simulate_.start();

  // from_step_ is not touched here.  If we are at the beginning
  // of a simulation, it has been reset properly elsewhere.  If
  // a simulation was ended and is now continued, from_step_ will
  // have the proper value.  to_step_ is set as in advance_time().
  to_step_ = std::min( from_step_ + to_do_, kernel().connection_manager.get_min_delay() );


  // Warn about possible inconsistencies, see #504.
  // This test cannot come any earlier, because we first need to compute
  // min_delay_
  // above.
  if ( t.get_steps() % kernel().connection_manager.get_min_delay() != 0 )
  {
    LOG( VerbosityLevel::WARNING,
      "SimulationManager::run",
      "The requested simulation time is not an integer multiple of the minimal "
      "delay in the network. This may result in inconsistent results under the "
      "following conditions: (i) A network contains more than one source of "
      "randomness, e.g., two different poisson_generators, and (ii) Simulate "
      "is called repeatedly with simulation times that are not multiples of "
      "the minimal delay." );
  }

  call_update_();

  kernel().io_manager.post_run_hook();
  kernel().random_manager.check_rng_synchrony();

  sw_simulate_.stop();
}

void
SimulationManager::cleanup()
{
  if ( not prepared_ )
  {
    std::string msg = "Cleanup called without calling Prepare.";
    LOG( VerbosityLevel::ERROR, "SimulationManager::cleanup", msg );
    throw KernelException();
  }

  if ( not simulated_ )
  {
    prepared_ = false;
    return;
  }

  kernel().node_manager.finalize_nodes();
  prepared_ = false;
}

void
SimulationManager::call_update_()
{
  assert( kernel().is_initialized() and not inconsistent_state_ );

  std::ostringstream os;
  double t_sim = to_do_ * Time::get_resolution().get_ms();

  size_t num_active_nodes = kernel().node_manager.get_num_active_nodes();
  os << "Number of local nodes: " << num_active_nodes << std::endl;
  os << "Simulation time (ms): " << t_sim;

#ifdef _OPENMP
  os << std::endl << "Number of OpenMP threads: " << kernel().vp_manager.get_num_threads();
#else
  os << std::endl << "Not using OpenMP";
#endif

#ifdef HAVE_MPI
  os << std::endl << "Number of MPI processes: " << kernel().mpi_manager.get_num_processes();
#else
  os << std::endl << "Not using MPI";
#endif

  LOG( VerbosityLevel::INFO, "SimulationManager::start_updating_", os.str() );


  if ( to_do_ == 0 )
  {
    return;
  }

  if ( print_time_ )
  {
    // TODO: Remove direct output
    std::cout << std::endl;
    print_progress_();
  }

  simulating_ = true;
  simulated_ = true;

  update_();

  simulating_ = false;

  if ( print_time_ )
  {
    std::cout << std::endl;
  }

  kernel().mpi_manager.synchronize();

  LOG( VerbosityLevel::INFO, "SimulationManager::run", "Simulation finished." );
}

void
SimulationManager::update_connection_infrastructure( const size_t tid )
{
  kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier
  kernel().get_omp_synchronization_construction_stopwatch().stop();

  sw_communicate_prepare_.start();

  // Only sort when connections changed: sort_connections() uses an unstable sort, so rebuilding after Create() alone
  // would reorder connections with the same source and invalidate existing SynapseCollections.
  if ( kernel().connection_manager.connections_have_changed() )
  {
    kernel().connection_manager.sort_connections( tid );
  }
  sw_gather_target_data_.start();
  kernel().connection_manager.restructure_connection_tables( tid );
  kernel().connection_manager.collect_compressed_spike_data( tid );
  sw_gather_target_data_.stop();

  kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier  // wait for all threads to finish sorting
  kernel().get_omp_synchronization_construction_stopwatch().stop();

#pragma omp single
  {
    kernel().connection_manager.compute_target_data_buffer_size();
    kernel().event_delivery_manager.resize_send_recv_buffers_target_data();

    // check whether primary and secondary connections exists on any
    // compute node
    kernel().connection_manager.sync_has_primary_connections();
    kernel().connection_manager.check_secondary_connections_exist();
  }

  if ( kernel().connection_manager.secondary_connections_exist() )
  {
    kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier
    kernel().get_omp_synchronization_construction_stopwatch().stop();

    kernel().connection_manager.compute_compressed_secondary_recv_buffer_positions( tid );

    kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier
    kernel().get_omp_synchronization_construction_stopwatch().stop();

#pragma omp single
    {
      kernel().mpi_manager.communicate_recv_counts_secondary_events();
      kernel().event_delivery_manager.configure_secondary_buffers();
    }
  }

  sw_gather_target_data_.start();

  // communicate connection information from postsynaptic to
  // presynaptic side
  if ( kernel().connection_manager.use_compressed_spikes() )
  {
#pragma omp barrier
#pragma omp single
    {
      kernel().connection_manager.initialize_iteration_state();  // could possibly be combined with s'th above
    }
    kernel().event_delivery_manager.gather_target_data_compressed( tid );
  }
  else
  {
    kernel().event_delivery_manager.gather_target_data( tid );
  }

  sw_gather_target_data_.stop();

  if ( kernel().connection_manager.secondary_connections_exist() )
  {
    kernel().connection_manager.compress_secondary_send_buffer_pos( tid );
  }

  kernel().get_omp_synchronization_construction_stopwatch().start();
#pragma omp barrier
  kernel().get_omp_synchronization_construction_stopwatch().stop();
#pragma omp single
  {
    kernel().connection_manager.clear_compressed_spike_data_map();
    kernel().node_manager.set_have_nodes_changed( false );
    if ( kernel().connection_manager.use_compressed_spikes()
      and kernel().connection_manager.connections_have_changed() )
    {
      kernel().connection_manager.increment_connection_table_version();
    }
    kernel().connection_manager.unset_connections_have_changed();
  }
  sw_communicate_prepare_.stop();
}

bool
SimulationManager::wfr_update_( Node* n )
{
  return ( n->wfr_update( clock_, from_step_, to_step_ ) );
}

void
SimulationManager::update_()
{
  // to store done values of the different threads
  std::vector< bool > done;
  bool done_all = true;
  long old_to_step;

  // These variables will be updated only by the master thread below
  double start_current_update = sw_simulate_.elapsed();
  bool update_time_limit_exceeded = false;
  // End of variables updated by master thread

  std::vector< std::exception_ptr > exceptions_raised( kernel().vp_manager.get_num_threads() );

#ifdef CYCLE_TIMERS
  double start_current_communicate = kernel().event_delivery_manager.get_sw_communicate_spike_data().elapsed();
  size_t start_local_spike_counter = kernel().event_delivery_manager.get_local_spike_counter();
#endif

  const bool use_tree_barrier = tree_barrier_->use_;
  const bool use_single_barrier = use_tree_barrier and tree_barrier_->single_;
  if ( use_tree_barrier )
  {
    // Prepared again for every run, so that a changed thread count or fan-in takes effect and
    // no state of an earlier run is carried over. This costs a few allocations per run, not per cycle.
    // With one barrier per cycle, the groups of the barrier are those of the collocation, so that the last thread
    // of a group to arrive can collocate it.
    tree_barrier_->barrier_.initialize( tree_barrier_->fan_in_,
      use_single_barrier and kernel().event_delivery_manager.use_group_collocation()
        ? kernel().event_delivery_manager.get_collocation_group_bounds()
        : std::vector< size_t > { 0, kernel().vp_manager.get_num_threads() } );
  }

// parallel section begins
#pragma omp parallel
  {
    const size_t tid = kernel().vp_manager.get_thread_id();

    // We update in a parallel region. Therefore, we need to catch
    // exceptions here and then handle them after the parallel region.
    try
    {
      do
      {
        if ( print_time_ )
        {
          gettimeofday( &t_slice_begin_, nullptr );
        }

        // Do not deliver events at beginning of first slice, nothing can be there yet
        // and invalid markers have not been properly set in send buffers.
        if ( slice_ > 0 and from_step_ == 0 )
        {
          // Deliver secondary events before primary events
          //
          // Delivering secondary events ahead of primary events ensures that LearningSignalConnectionEvents
          // reach target neurons before spikes are propagated through eprop synapses.
          // This sequence safeguards the gradient computation from missing critical information
          // from the time step preceding the arrival of the spike triggering the weight update.
          if ( kernel().connection_manager.secondary_connections_exist() )
          {
            sw_deliver_secondary_data_.start();
            kernel().event_delivery_manager.deliver_secondary_events( tid, false );
            sw_deliver_secondary_data_.stop();
          }

          if ( kernel().connection_manager.has_primary_connections() )
          {
            sw_deliver_spike_data_.start();
            // Deliver spikes from receive buffer to ring buffers.
            kernel().event_delivery_manager.deliver_events( tid );

            sw_deliver_spike_data_.stop();
          }

#ifdef HAVE_MUSIC
          // advance the time of music by one step (min_delay * h) must
          // be done after deliver_events_() since it calls
          // music_event_out_proxy::handle(), which hands the spikes over to
          // MUSIC *before* MUSIC time is advanced

          // wait until all threads are done -> synchronize
          kernel().get_omp_synchronization_simulation_stopwatch().start();
#pragma omp barrier
          kernel().get_omp_synchronization_simulation_stopwatch().stop();
// the following block is executed by the master thread only
// the other threads are enforced to wait at the end of the block
#pragma omp master
          {
            // advance the time of music by one step (min_delay * h) must
            // be done after deliver_events_() since it calls
            // music_event_out_proxy::handle(), which hands the spikes over to
            // MUSIC *before* MUSIC time is advanced
            if ( slice_ > 0 )
            {
              kernel().music_manager.advance_music_time();
            }

            // the following could be made thread-safe
            kernel().music_manager.update_music_event_handlers( clock_, from_step_, to_step_ );
          }
// end of master section, all threads have to synchronize at this point
#pragma omp barrier
#endif

          // The spikes and secondary events of the previous slice have been delivered through the tables they were
          // sent with, so the connection infrastructure can be rebuilt now (#3489). Rebuilding before the
          // waveform-relaxation iterations and the structural-plasticity update lets both use the new tables.
          if ( kernel().node_manager.have_nodes_changed() or kernel().connection_manager.connections_have_changed()
            or kernel().connection_manager.compressed_spike_data_copies_changed() )
          {
            update_connection_infrastructure( tid );
          }
        }  // if from_step == 0

        // preliminary update of nodes that use waveform relaxation, only
        // necessary if secondary connections exist and any node uses
        // wfr
        if ( kernel().connection_manager.secondary_connections_exist() and kernel().node_manager.wfr_is_used() )
        {
#pragma omp single
          {
            // if the end of the simulation is in the middle
            // of a min_delay_ step, we need to make a complete
            // step in the wfr_update and only do
            // the partial step in the final update
            // needs to be done in omp single since to_step_ is a scheduler
            // variable
            old_to_step = to_step_;
            if ( to_step_ < kernel().connection_manager.get_min_delay() )
            {
              to_step_ = kernel().connection_manager.get_min_delay();
            }
          }

          bool max_iterations_reached = true;
          const std::vector< Node* >& thread_local_wfr_nodes = kernel().node_manager.get_wfr_nodes_on_thread( tid );
          for ( long n = 0; n < wfr_max_iterations_; ++n )
          {
            bool done_p = true;

            // this loop may be empty for those threads
            // that do not have any nodes requiring wfr_update
            for ( std::vector< Node* >::const_iterator i = thread_local_wfr_nodes.begin();
              i != thread_local_wfr_nodes.end();
              ++i )
            {
              done_p = wfr_update_( *i ) and done_p;
            }

// add done value of thread p to done vector
#pragma omp critical
            {
              done.push_back( done_p );
            }
            // parallel section ends, wait until all threads are done -> synchronize
            kernel().get_omp_synchronization_simulation_stopwatch().start();
#pragma omp barrier
            kernel().get_omp_synchronization_simulation_stopwatch().stop();

// the following block is executed by a single thread
// the other threads wait at the end of the block
#pragma omp single
            {
              // check whether all threads are done
              for ( size_t i = 0; i < done.size(); ++i )
              {
                done_all = done[ i ] and done_all;
              }

              // gather SecondaryEvents (e.g. GapJunctionEvents)
              kernel().event_delivery_manager.gather_secondary_events( done_all );

              // reset done and done_all
              //(needs to be in the single threaded part)
              done_all = true;
              done.clear();
            }

            // deliver SecondaryEvents generated during wfr_update
            // returns the done value over all threads
            done_p = kernel().event_delivery_manager.deliver_secondary_events( tid, true );

            if ( done_p )
            {
              max_iterations_reached = false;
              break;
            }
          }  // of for (wfr_max_iterations) ...

#pragma omp single
          {
            to_step_ = old_to_step;
            if ( max_iterations_reached )
            {
              std::string msg = String::compose( "Maximum number of iterations reached at interval %1-%2 ms",
                clock_.get_ms(),
                clock_.get_ms() + to_step_ * Time::get_resolution().get_ms() );
              LOG( VerbosityLevel::WARNING, "SimulationManager::wfr_update", msg );
            }
          }

        }  // of if(wfr_is_used)
           // end of preliminary update

        if ( kernel().sp_manager.is_structural_plasticity_enabled()
          and ( std::fmod( Time( Time::step( clock_.get_steps() + from_step_ ) ).get_ms(),
                  kernel().sp_manager.get_structural_plasticity_update_interval() )
            == 0 ) )
        {
#pragma omp barrier
          for ( SparseNodeArray::const_iterator i = kernel().node_manager.get_local_nodes( tid ).begin();
            i != kernel().node_manager.get_local_nodes( tid ).end();
            ++i )
          {
            Node* node = i->get_node();
            node->update_synaptic_elements( Time( Time::step( clock_.get_steps() + from_step_ ) ).get_ms() );
          }
          kernel().get_omp_synchronization_simulation_stopwatch().start();
#pragma omp barrier
          kernel().get_omp_synchronization_simulation_stopwatch().stop();
#pragma omp single
          {
            kernel().sp_manager.update_structural_plasticity();
          }
          // Remove 10% of the vacant elements
          for ( SparseNodeArray::const_iterator i = kernel().node_manager.get_local_nodes( tid ).begin();
            i != kernel().node_manager.get_local_nodes( tid ).end();
            ++i )
          {
            Node* node = i->get_node();
            node->decay_synaptic_elements_vacant();
          }

          // after structural plasticity has created and deleted
          // connections, update the connection infrastructure; implies
          // complete removal of presynaptic part and reconstruction
          // from postsynaptic data
          update_connection_infrastructure( tid );

        }  // of structural plasticity

        sw_update_.start();
        const SparseNodeArray& thread_local_nodes = kernel().node_manager.get_local_nodes( tid );

        for ( SparseNodeArray::const_iterator n = thread_local_nodes.begin(); n != thread_local_nodes.end(); ++n )
        {
          Node* node = n->get_node();
          if ( not( node )->is_frozen() )
          {
            ( node )->update( clock_, from_step_, to_step_ );
          }
        }

        // Retire expired entries before advance_time_() rotates the buffer indices.
        // Frozen nodes still receive spikes, so include them here.
        if ( kernel().node_manager.has_axonal_delay_nodes() )
        {
          for ( AxonalDelayArchivingNode* node : kernel().node_manager.get_axonal_delay_nodes_on_thread( tid ) )
          {
            node->retire_correction_entries_stdp_ax_delay( from_step_, to_step_ );
          }
        }

        sw_update_.stop();

        // Decided before the barrier, because the master thread changes to_step_ in advance_time_() while other threads
        // may still be on their way out of the barrier.
        const bool collocate_in_groups = to_step_ == kernel().connection_manager.get_min_delay()
          and kernel().connection_manager.has_primary_connections()
          and kernel().event_delivery_manager.use_group_collocation();

        // Master section: exchange of the spikes, advance of the time, bookkeeping of the cycle. Executed by the master
        // thread, between the two barriers or as the master step of the single barrier.
        const auto master_section = [ & ]()
        {
          // gather and deliver only at end of slice, i.e., end of min_delay step
          if ( to_step_ == kernel().connection_manager.get_min_delay() )
          {
            if ( kernel().connection_manager.has_primary_connections() )
            {
              sw_gather_spike_data_.start();
              kernel().event_delivery_manager.gather_spike_data();
              sw_gather_spike_data_.stop();
            }
            if ( kernel().connection_manager.secondary_connections_exist() )
            {
              sw_gather_secondary_data_.start();
              kernel().event_delivery_manager.gather_secondary_events( true );
              sw_gather_secondary_data_.stop();
            }
          }

          advance_time_();

          if ( print_time_ )
          {
            gettimeofday( &t_slice_end_, nullptr );
            print_progress_();
          }

          // Track time needed for single update cycle
          const double end_current_update = sw_simulate_.elapsed();
          const double update_time = end_current_update - start_current_update;
          start_current_update = end_current_update;

          min_update_time_ = std::min( min_update_time_, update_time );
          max_update_time_ = std::max( max_update_time_, update_time );

          // If the simulation slowed down excessively, we cannot throw an exception here
          // in the master section, as it will not be caught by our mechanism for handling
          // exceptions in parallel context. So we set a flag and process it immediately
          // after the master section.
          update_time_limit_exceeded = update_time > update_time_limit_;
#ifdef CYCLE_TIMERS

          const double end_current_communicate =
            kernel().event_delivery_manager.get_sw_communicate_spike_data().elapsed();
          const double communicate_time = end_current_communicate - start_current_communicate;
          start_current_communicate = end_current_communicate;

          const size_t end_local_spike_counter = kernel().event_delivery_manager.get_local_spike_counter();
          const size_t local_spike_counter = end_local_spike_counter - start_local_spike_counter;
          start_local_spike_counter = end_local_spike_counter;

          cycle_time_log_.add_entry( update_time, communicate_time, local_spike_counter );

#endif
        };

        if ( use_single_barrier )
        {
          // One barrier per cycle: the last thread of each group to arrive collocates its group, the master thread
          // executes the master section after all groups are complete, then all threads leave. The synchronization
          // time therefore includes the steps of the threads that execute them.
          kernel().get_omp_synchronization_simulation_stopwatch().start();
          tree_barrier_->barrier_.wait(
            tid,
            [ & ]( const size_t g )
            {
              if ( collocate_in_groups )
              {
                kernel().event_delivery_manager.collocate_group( g );
              }
            },
            master_section );
          kernel().get_omp_synchronization_simulation_stopwatch().stop();
        }
        else
        {
          // parallel section ends, wait until all threads are done -> synchronize
          kernel().get_omp_synchronization_simulation_stopwatch().start();
          if ( use_tree_barrier )
          {
            tree_barrier_->barrier_.wait( tid );
          }
          else
          {
#pragma omp barrier
          }
          kernel().get_omp_synchronization_simulation_stopwatch().stop();

          // Collocation by several threads: the first thread of every group of threads collocates its group, all
          // groups in parallel, instead of the master thread alone (see EventDeliveryManager::use_group_collocation()).
          if ( collocate_in_groups )
          {
            kernel().event_delivery_manager.collocate_groups( tid );
          }

#pragma omp master
          master_section();

          // end of master section, all threads have to synchronize at this point
          if ( use_tree_barrier )
          {
            tree_barrier_->barrier_.wait( tid );
          }
          else
          {
#pragma omp barrier
          }
        }

        if ( update_time_limit_exceeded )
        {
          LOG( VerbosityLevel::ERROR, "SimulationManager::update", "Update time limit exceeded." );
          throw KernelException();
        }

        // if block to avoid omp barrier if SIONLIB is not used
#ifdef HAVE_SIONLIB
        kernel().io_manager.post_step_hook();
        // enforce synchronization after post-step activities of the recording backends
        kernel().get_omp_synchronization_simulation_stopwatch().start();
#pragma omp barrier
        kernel().get_omp_synchronization_simulation_stopwatch().stop();
#endif

      } while ( to_do_ > 0 );

      // End of the slice, we update the number of synaptic elements
      for ( SparseNodeArray::const_iterator i = kernel().node_manager.get_local_nodes( tid ).begin();
        i != kernel().node_manager.get_local_nodes( tid ).end();
        ++i )
      {
        Node* node = i->get_node();
        node->update_synaptic_elements( Time( Time::step( clock_.get_steps() + to_step_ ) ).get_ms() );
      }
    }
    catch ( ... )
    {
      // Capture the current exception object and create an std::exception_ptr
      exceptions_raised.at( tid ) = std::current_exception();
    }
  }  // of omp parallel

  if ( update_time_limit_exceeded )
  {
    LOG( VerbosityLevel::ERROR, "SimulationManager::update", "Update time limit exceeded." );
    throw KernelException();
  }

  // check if any exceptions have been raised
  for ( auto eptr : exceptions_raised )
  {
    if ( eptr )
    {
      simulating_ = false;  // must mark this here, see #311
      inconsistent_state_ = true;
      std::rethrow_exception( eptr );
    }
  }
}

void
SimulationManager::advance_time_()
{
  // time now advanced time by the duration of the previous step
  to_do_ -= to_step_ - from_step_;

  // advance clock, update modulos, slice counter only if slice completed
  if ( to_step_ == kernel().connection_manager.get_min_delay() )
  {
    clock_ += Time::step( kernel().connection_manager.get_min_delay() );
    ++slice_;
    kernel().event_delivery_manager.update_moduli();
    from_step_ = 0;
  }
  else
  {
    from_step_ = to_step_;
  }

  long end_sim = from_step_ + to_do_;

  if ( kernel().connection_manager.get_min_delay() < end_sim )
  {
    // update to end of time slice
    to_step_ = kernel().connection_manager.get_min_delay();
  }
  else
  {
    to_step_ = end_sim;  // update to end of simulation time
  }

  assert( to_step_ - from_step_ <= kernel().connection_manager.get_min_delay() );
}

void
SimulationManager::print_progress_()
{
  double rt_factor = 0.0;

  if ( t_slice_end_.tv_sec != 0 )
  {
    // usec
    long t_real_s = ( t_slice_end_.tv_sec - t_slice_begin_.tv_sec ) * 1e6;
    // usec
    t_real_ += t_real_s + ( t_slice_end_.tv_usec - t_slice_begin_.tv_usec );
    // ms
    double t_real_acc = ( t_real_ ) / 1000.;
    double t_sim_acc = ( to_do_total_ - to_do_ ) * Time::get_resolution().get_ms();
    // real-time factor = wall-clock time / model time
    rt_factor = t_real_acc / t_sim_acc;
  }

  int percentage = ( 100 - static_cast< int >( static_cast< double >( to_do_ ) / to_do_total_ * 100 ) );

  std::cout << "\r[ " << std::setw( 3 ) << std::right << percentage << "% ] "
            << "Model time: " << std::fixed << std::setprecision( 1 ) << clock_.get_ms() << " ms, "
            << "Real-time factor: " << std::setprecision( 4 ) << rt_factor
            << std::resetiosflags( std::ios_base::floatfield );
  std::flush( std::cout );
}

Time const
SimulationManager::get_previous_slice_origin() const
{
  return clock_ - Time::step( kernel().connection_manager.get_min_delay() );
}

}  // namespace nest
