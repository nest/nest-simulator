/*
 *  simulation_manager.h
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

#ifndef SIMULATION_MANAGER_H
#define SIMULATION_MANAGER_H

// C includes:
#include <sys/time.h>

// C++ includes:
#include <vector>

// Includes from libnestutil:
#include "manager_interface.h"
#include "stopwatch.h"

// Includes from nestkernel:
#include "cycle_time_log.h"
#include "kernel_status.h"
#include "nest_names.h"
#include "nest_time.h"
#include "nest_types.h"


namespace nest
{
class Node;

class SimulationManager : public ManagerInterface
{
public:
  SimulationManager();

  void initialize( const bool ) override;
  void finalize( const bool ) override;

  static constexpr auto
  status_entries()
  {
    constexpr auto base =
      concat( status_entry< &SimulationManager::get_biological_time_ms_, &SimulationManager::set_biological_time_ >(
                names::biological_time ),
        status_entry< &SimulationManager::print_time_ >( names::print_time, StatusAccess::ReadWrite ),
        status_pair< &SimulationManager::get_tics_per_ms_,
          &SimulationManager::get_resolution_ms_,
          &SimulationManager::set_time_representation_ >( names::tics_per_ms, names::resolution ),
        status_entry< &SimulationManager::use_wfr_, &SimulationManager::set_use_wfr_ >( names::use_wfr ),
        status_entry< &SimulationManager::wfr_comm_interval_, &SimulationManager::set_wfr_comm_interval_ >(
          names::wfr_comm_interval ),
        status_entry< &SimulationManager::wfr_tol_, &SimulationManager::set_wfr_tol_ >( names::wfr_tol ),
        status_entry< &SimulationManager::wfr_max_iterations_, &SimulationManager::set_wfr_max_iterations_ >(
          names::wfr_max_iterations ),
        status_entry< &SimulationManager::wfr_interpolation_order_, &SimulationManager::set_wfr_interpolation_order_ >(
          names::wfr_interpolation_order ),
        status_entry< &SimulationManager::update_time_limit_, &SimulationManager::set_update_time_limit_ >(
          names::update_time_limit ),
        status_entry< &SimulationManager::eprop_update_interval_, &SimulationManager::set_eprop_update_interval_ >(
          names::eprop_update_interval ),
        status_entry< &SimulationManager::eprop_learning_window_, &SimulationManager::set_eprop_learning_window_ >(
          names::eprop_learning_window ),
        status_entry< &SimulationManager::eprop_reset_neurons_on_update_ >(
          names::eprop_reset_neurons_on_update, StatusAccess::ReadWrite ),
        status_entry< &SimulationManager::get_ms_per_tic_ >( names::ms_per_tic ),
        status_entry< &SimulationManager::get_tics_per_step_ >( names::tics_per_step ),
        status_entry< &SimulationManager::get_t_min_ms_ >( names::T_min ),
        status_entry< &SimulationManager::get_t_max_ms_ >( names::T_max ),
        status_entry< &SimulationManager::to_do_ >( names::to_do ),
        status_entry< &SimulationManager::prepared_ >( names::prepared ),
        status_entry< &SimulationManager::min_update_time_ >( names::min_update_time ),
        status_entry< &SimulationManager::max_update_time_ >( names::max_update_time ),
        stopwatch_entries< &SimulationManager::sw_simulate_ >( names::time_simulate, names::time_simulate_cpu ),
        stopwatch_entries< &SimulationManager::sw_communicate_prepare_ >(
          names::time_communicate_prepare, names::time_communicate_prepare_cpu ),
        stopwatch_entries< &SimulationManager::sw_gather_spike_data_ >(
          names::time_gather_spike_data, names::time_gather_spike_data_cpu ),
        stopwatch_entries< &SimulationManager::sw_gather_secondary_data_ >(
          names::time_gather_secondary_data, names::time_gather_secondary_data_cpu ),
        stopwatch_entries< &SimulationManager::sw_update_ >( names::time_update, names::time_update_cpu ),
        stopwatch_entries< &SimulationManager::sw_gather_target_data_ >(
          names::time_gather_target_data, names::time_gather_target_data_cpu ),
        stopwatch_entries< &SimulationManager::sw_deliver_spike_data_ >(
          names::time_deliver_spike_data, names::time_deliver_spike_data_cpu ),
        stopwatch_entries< &SimulationManager::sw_deliver_secondary_data_ >(
          names::time_deliver_secondary_data, names::time_deliver_secondary_data_cpu ) );
#ifdef CYCLE_TIMERS
    return concat( base, status_entry< &SimulationManager::get_cycle_time_log_ >( names::cycle_time_log ) );
#else
    return base;
#endif
  }

  /**
   *  Check for errors in time before run
   *
   *   @throws KernelException if illegal time passed
   */
  void assert_valid_simtime( Time const& );

  /**
   * Initialize simulation for a set of run calls.
   *
   * Must be called before a sequence of runs, and again after cleanup.
   */
  void prepare() override;

  /**
   * Run a simulation for another `Time`.
   *
   * Can be repeated ad infinitum with
   * calls to get_status(), but any changes to the network are undefined,
   * leading serious risk of incorrect results.
   */
  void run( Time const& );

  /**
   * Closes a set of runs, doing finalizations such as file closures.
   *
   * After cleanup() is called, no more run()s can be called before another
   * prepare() call.
   */
  void cleanup() override;

  /**
   * Returns true if waveform relaxation is used.
   */
  bool use_wfr() const;

  /**
   * Get the desired communication interval for the waveform relaxation
   */
  double get_wfr_comm_interval() const;

  /**
   * Get the convergence tolerance of the waveform relaxation method
   */
  double get_wfr_tol() const;

  /**
   * Get the interpolation order of the waveform relaxation method
   */
  size_t get_wfr_interpolation_order() const;

  /**
   * Get the time at the beginning of the current time slice.
   */
  Time const& get_slice_origin() const;

  /**
   * Get the time at the beginning of the previous time slice.
   */
  Time const get_previous_slice_origin() const;

  /**
   * Precise time of simulation.
   *
   * @note The precise time of the simulation is defined only
   *       while the simulation is not in progress.
   */
  Time const get_time() const;

  /**
   * Return true, if the SimulationManager has already been simulated for some
   * time.
   *
   * This does NOT indicate that simulate has been called (i.e. if
   * Simulate is called with 0 as argument, the flag is still set to false.)
   */
  bool has_been_simulated() const;

  /**
   * Return true, if the SimulationManager has been prepared for simulation.
   * This is the case from the time when the Prepare function is called until
   * the simulation context is left by a call to Cleanup.
   */
  bool has_been_prepared() const;

  /**
   * Get slice number. Increased by one for each slice. Can be used
   * to choose alternating buffers.
   */
  size_t get_slice() const;

  //! Return current simulation time.
  // TODO: Precisely how defined? Rename!
  Time const& get_clock() const;

  /**
   * Get the simulation duration in the current call to run().
   */
  Time run_duration() const;

  /**
   * Get the start time of the current call to run().
   */
  Time run_start_time() const;

  /**
   * Get the simulation's time at the end of the current call to run().
   */
  Time run_end_time() const;

  //! Return start of current time slice, in steps.
  // TODO: rename / precisely how defined?
  long get_from_step() const;

  //! Return end of current time slice, in steps.
  // TODO: rename / precisely how defined?
  long get_to_step() const;

  //! Sorts source table and connections and create new target table.
  void update_connection_infrastructure( const size_t tid );

  /**
   * Set time measurements for internal profiling to zero (reg. prep.)
   */
  virtual void reset_timers_for_preparation();

  /**
   * Set time measurements for internal profiling to zero (reg. sim. dyn.)
   */
  virtual void reset_timers_for_dynamics();

  Time get_eprop_update_interval() const;
  Time get_eprop_learning_window() const;
  bool get_eprop_reset_neurons_on_update() const;

private:
  /**
   * Agree on changes of connections across ranks and reject them after prepare() or a simulation with axonal delays.
   *
   * Called by prepare() and run(), because update_() rebuilds the connection infrastructure also between Run() calls.
   */
  void check_connection_changes_();

  /**
   * Reject combinations of structural plasticity and predominantly axonal delays across all MPI ranks.
   *
   * Called by prepare() (before setting prepared_) and run() (because EnableStructuralPlasticity() can be called
   * after Prepare() or between Run() calls).
   */
  void check_structural_plasticity_axonal_delays_();

  void call_update_();  //!< actually run simulation, aka wrap update_
  void update_();       //! actually perform simulation
  bool wfr_update_( Node* );
  void advance_time_();    //!< Update time to next time step
  void print_progress_();  //!< TODO: Remove, replace by logging!

  double get_ms_per_tic_() const;
  tic_t get_tics_per_ms_() const;
  long get_tics_per_step_() const;
  double get_resolution_ms_() const;
  double get_t_min_ms_() const;
  double get_t_max_ms_() const;
  double get_biological_time_ms_() const;

  void set_biological_time_( const Dictionary& );
  void set_time_representation_( const Dictionary& );
  void set_use_wfr_( const Dictionary& );
  void set_wfr_comm_interval_( const Dictionary& );
  void set_wfr_tol_( const Dictionary& );
  void set_wfr_max_iterations_( const Dictionary& );
  void set_wfr_interpolation_order_( const Dictionary& );
  void set_update_time_limit_( const Dictionary& );
  void set_eprop_update_interval_( const Dictionary& );
  void set_eprop_learning_window_( const Dictionary& );

#ifdef CYCLE_TIMERS
  Dictionary get_cycle_time_log_() const;
#endif

  Time clock_;                      //!< SimulationManager clock, updated once per slice
  long slice_;                      //!< current update slice
  long to_do_;                      //!< number of pending steps
  long to_do_total_;                //!< number of requested steps in current simulation
  long from_step_;                  //!< update clock_+from_step<=T<clock_+to_step_
  long to_step_;                    //!< update clock_+from_step<=T<clock_+to_step_
  timeval t_slice_begin_;           //!< Wall-clock time at the begin of a time slice
  timeval t_slice_end_;             //!< Wall-clock time at the end of time slice
  long t_real_;                     //!< Accumulated wall-clock time spent simulating (in us)
  bool prepared_;                   //!< Indicates whether the SimulationManager is in a prepared
                                    //!< state
  bool simulating_;                 //!< true if simulation in progress
  bool simulated_;                  //!< indicates whether the SimulationManager has already been
                                    //!< simulated for sometime
  bool inconsistent_state_;         //!< true after exception during update_
                                    //!< simulation must not be resumed
  bool print_time_;                 //!< Indicates whether time should be printed during
                                    //!< simulations (or not)
  bool use_wfr_;                    //!< Indicates wheter waveform relaxation is used
  double wfr_comm_interval_;        //!< Desired waveform relaxation communication
                                    //!< interval (in ms)
  double wfr_tol_;                  //!< Convergence tolerance of waveform relaxation method
  long wfr_max_iterations_;         //!< maximal number of iterations used for waveform
                                    //!< relaxation
  size_t wfr_interpolation_order_;  //!< interpolation order for waveform
                                    //!< relaxation method
  double update_time_limit_;        //!< throw exception if single update cycle takes longer
                                    //!< than update_time_limit_ (seconds, default inf)
  double min_update_time_;          //!< shortest update time seen so far (seconds)
  double max_update_time_;          //!< longest update time seen so far (seconds)

  // private stop watches for benchmarking purposes
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > sw_simulate_;
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::Threaded > sw_communicate_prepare_;
  // intended for internal core developers, not for use in the public API
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > sw_gather_spike_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > sw_gather_secondary_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::Threaded > sw_update_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::Threaded > sw_gather_target_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::Threaded > sw_deliver_spike_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::Threaded > sw_deliver_secondary_data_;

#ifdef CYCLE_TIMERS
  CycleTimeLog cycle_time_log_;
#endif

  double eprop_update_interval_;
  double eprop_learning_window_;
  bool eprop_reset_neurons_on_update_;
};

inline Time const&
SimulationManager::get_slice_origin() const
{
  return clock_;
}

inline Time const
SimulationManager::get_time() const
{
  assert( not simulating_ );
  return clock_ + Time::step( from_step_ );
}

inline bool
SimulationManager::has_been_simulated() const
{
  return simulated_;
}

inline bool
SimulationManager::has_been_prepared() const
{
  return prepared_;
}

inline size_t
SimulationManager::get_slice() const
{
  return slice_;
}

inline Time const&
SimulationManager::get_clock() const
{
  return clock_;
}

inline Time
SimulationManager::run_duration() const
{
  return to_do_total_ * Time::get_resolution();
}

inline Time
SimulationManager::run_start_time() const
{
  assert( not simulating_ );  // implicit due to using get_time()
  return get_time() - ( to_do_total_ - to_do_ ) * Time::get_resolution();
}

inline Time
SimulationManager::run_end_time() const
{
  assert( not simulating_ );  // implicit due to using get_time()
  return ( get_time().get_steps() + to_do_ ) * Time::get_resolution();
}

inline long
SimulationManager::get_from_step() const
{
  return from_step_;
}

inline long
SimulationManager::get_to_step() const
{
  return to_step_;
}

inline bool
SimulationManager::use_wfr() const
{
  return use_wfr_;
}

inline double
SimulationManager::get_wfr_comm_interval() const
{
  return wfr_comm_interval_;
}

inline double
SimulationManager::get_wfr_tol() const
{
  return wfr_tol_;
}

inline size_t
SimulationManager::get_wfr_interpolation_order() const
{
  return wfr_interpolation_order_;
}

inline Time
SimulationManager::get_eprop_update_interval() const
{
  return Time::ms( eprop_update_interval_ );
}

inline Time
SimulationManager::get_eprop_learning_window() const
{
  return Time::ms( eprop_learning_window_ );
}

inline bool
SimulationManager::get_eprop_reset_neurons_on_update() const
{
  return eprop_reset_neurons_on_update_;
}

}


#endif /* #ifndef SIMULATION_MANAGER_H */
