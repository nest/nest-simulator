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
#include <memory>
#include <vector>

// Includes from libnestutil:
#include "manager_interface.h"
#include "stopwatch.h"
#include "tree_barrier.h"

// Includes from nestkernel:
#include "cycle_time_log.h"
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
  void set_status( const Dictionary& ) override;
  void get_status( Dictionary& ) override;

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

  //! Switch, fan-in and state of the spinning tree barrier of the update loop.
  struct TreeBarrierControl_
  {
    bool use_ = false;     //!< Use the tree barrier instead of the OpenMP barriers in the update loop
    size_t fan_in_ = 8;    //!< Fan-in of the tree barrier (threads per group)
    bool single_ = false;  //!< One barrier per cycle, with the collocation and the master section as its steps
    TreeBarrier barrier_;
  };

  /**
   * Tree barrier of the update loop, held through a single pointer on purpose.
   *
   * The speed of large simulations depends on the layout of SimulationManager and of the managers that follow it in
   * KernelManager. On the multi-area model (8 nodes, barrier switched off) adding the members of the tree barrier
   * directly, or 64 unused bytes, made the simulation 0.8 to 2.3 % slower, whereas 8 additional bytes made no
   * difference. All members of the tree barrier therefore live on the heap.
   */
  std::unique_ptr< TreeBarrierControl_ > tree_barrier_;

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
