/*
 *  event_delivery_manager.h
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

#ifndef EVENT_DELIVERY_MANAGER_H
#define EVENT_DELIVERY_MANAGER_H

// C++ includes:
#include <cassert>
#include <limits>
#include <vector>

// Includes from libnestutil:
#include "config.h"
#include "manager_interface.h"
#include "stopwatch.h"

// Includes from nestkernel:
#include "buffer_resize_log.h"
#include "event.h"
#include "mpi_manager.h"  // OffGridSpike
#include "nest_time.h"
#include "nest_types.h"
#include "node.h"
#include "per_thread_bool_indicator.h"
#include "secondary_event.h"
#include "spike_data.h"
#include "target_table.h"
#include "vp_manager.h"


namespace nest
{
typedef MPIManager::OffGridSpike OffGridSpike;

class TargetData;
class SendBufferPosition;
class TargetSendBufferPosition;


class EventDeliveryManager : public ManagerInterface
{
public:
  EventDeliveryManager();
  ~EventDeliveryManager() override;

  void initialize( const bool ) override;
  void finalize( const bool ) override;
  void set_status( const Dictionary& ) override;
  void get_status( Dictionary& ) override;

  /**
   * Standard routine for sending events.
   *
   * This method decides if the event has to be delivered locally or globally. It exists
   * to keep a clean and unitary interface for the event sending mechanism.
   * @note Only specializations of SpikeEvent send remotely. A specialization for
   *       DSSpikeEvent exists to avoid that these events are sent to remote processes.
   * \see send_local()
   */
  template < class EventT >
  void send( Node& source, EventT& e, const long lag = 0 );

  /**
   * Send a secondary event remote.
   */
  void send_secondary( Node& source, SecondaryEvent& e );

  /**
   * Send event e to all targets of node source on thread t
   */
  void send_local( size_t t, Node& source, Event& e );

  /**
   * Add node ID of event sender to the spike_register.
   *
   * An event sent through this method will remain in the queue until
   * the network time has advanced by min_delay_ steps. After this period
   * the buffers are collocated and sent to the partner machines.

   * Old documentation from network.h:
   * Place an event in the global event queue.
   * Add event to the queue to be delivered
   * when it is due.
   * At the delivery time, the target list of the sender is iterated
   * and the event is delivered to all targets.
   * The event is guaranteed to arrive at the receiver when all
   * elements are updated and the system is
   * in a synchronised (single threaded) state.
   * @see send_to_targets()
   */
  void send_remote( size_t tid, SpikeEvent&, const long lag = 0 );

  /**
   * Add node ID of event sender to the spike_register.
   *
   * Store event offset with node ID.
   * An event sent through this method will remain in the queue until
   * the network time has advanced by min_delay_ steps. After this period
   * the buffers are collocated and sent to the partner machines.

   * Old documentation from network.h:
   * Place an event in the global event queue.
   * Add event to the queue to be delivered
   * when it is due.
   * At the delivery time, the target list of the sender is iterated
   * and the event is delivered to all targets.
   * The event is guaranteed to arrive at the receiver when all
   * elements are updated and the system is
   * in a synchronised (single threaded) state.
   * @see send_to_targets()
   */
  void send_off_grid_remote( size_t tid, SpikeEvent& e, const long lag = 0 );

  /**
   * Send event e directly to its target node.
   *
   * This should be
   * used only where necessary, e.g. if a node wants to reply
   * to a *RequestEvent immediately.
   */
  void send_to_node( Event& e );

  /**
   * return current communication style.
   * A result of true means off_grid, false means on_grid communication.
   */
  bool get_off_grid_communication() const;

  /**
   * set communication style to off_grid (true) or on_grid
   */
  void set_off_grid_communication( bool off_grid_spiking );

  /**
   * Return 0 for even, 1 for odd time slices.
   *
   * This is useful for buffers that need to be written alternatingly
   * by time slice. The value is given by get_slice_() % 2.
   * @see read_toggle
   */
  size_t write_toggle() const;

  /**
   * Return 1 - write_toggle().
   *
   * This is useful for buffers that need to be read alternatingly
   * by slice. The value is given by 1-write_toggle().
   * @see write_toggle
   */
  size_t read_toggle() const;

  /**
   * Return (T+d) mod max_delay.
   */
  long get_modulo( long d );


  /**
   * Index to slice-based buffer.
   * Return ((T+d)/min_delay) % ceil(max_delay/min_delay).
   */
  long get_slice_modulo( long d );

  /**
   * Resize spike_register and comm_buffer to correct dimensions.
   *
   * Resizes also off_grid_*_buffer_.
   * This is done by simulate() when called for the first time.
   * The spike buffers cannot be reconfigured later, whence neither
   * the number of local threads or the min_delay can change after
   * simulate() has been called. ConnectorModel::check_delay() and
   * Network::set_status() ensure this.
   */
  void configure_spike_data_buffers();

  void configure_spike_register();

  /**
   * Resize the MPI buffers for target data.
   *
   * The flag is_long_delay selects the buffers of the long path of morph; it has no effect in builds without morph.
   */
  void resize_send_recv_buffers_target_data( const bool is_long_delay = false );

  void configure_secondary_buffers();

  /**
   * Collocates spikes from register to MPI buffers, communicates via
   * MPI and delivers events to targets.
   *
   * The flag is_long_delay selects the long path of morph; it has no effect in builds without morph.
   */
  void gather_spike_data( const bool is_long_delay = false );

  /**
   * Collocates presynaptic connection information, communicates via
   * MPI and creates presynaptic connection infrastructure.
   *
   * The flag is_long_delay selects the long path of morph; it has no effect in builds without morph.
   */
  void gather_target_data( const size_t tid, const bool is_long_delay = false );

  void gather_target_data_compressed( const size_t tid, const bool is_long_delay = false );


  /**
   * Delivers events to targets.
   *
   * The flag is_long_delay selects the long path of morph; it has no effect in builds without morph.
   */
  void deliver_events( const size_t tid, const bool is_long_delay = false );

#ifdef HAVE_MORPH
  /**
   * Return true if the last exchange of the long path of morph carried spikes.
   *
   * The value is the same on all processes: each process receives the largest number of spikes that any process sent.
   */
  bool long_delay_exchange_carried_spikes() const;
#endif

  /**
   * Collocates presynaptic connection information for secondary events (MPI
   * buffer offsets), communicates via MPI and create presynaptic connection
   * infrastructure for secondary events.
   */
  void gather_secondary_target_data();

  void write_done_marker_secondary_events_( const bool done );

  void gather_secondary_events( const bool done );

  bool deliver_secondary_events( const size_t tid, const bool called_from_wfr_update );

  /**
   * Advance the modulo tables to the current network clock.
   *
   * This function is called by the master thread whenever the network clock advances (once per time slice). The tables
   * themselves are fixed (see init_moduli()); only the offsets into them change. The tables are read for every event
   * written into a ring buffer, by all threads; rewriting them in every slice would force every thread to fetch them
   * again from the cache of the master thread in every slice.
   */
  void update_moduli();

  /**
   * Initialize the modulo tables for the present min_delay and max_delay and set the offsets to the network clock.
   *
   * TODO: can probably be private
   */
  void init_moduli();

  /**
   * Set local spike counter to zero.
   */
  virtual void reset_counters();

  /**
   * Set time measurements for internal profiling to zero (reg. prep.)
   */
  virtual void reset_timers_for_preparation();

  /**
   * Set time measurements for internal profiling to zero (reg. sim. dyn.)
   */
  virtual void reset_timers_for_dynamics();

#ifdef CYCLE_TIMERS
  /**
   * Returns the elapsed time of sw_communicate_spike_data_
   * Used in SimulationManager::update_() for cycle timers
   */
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > get_sw_communicate_spike_data() const;

  /**
   * Accumulates the spike counts stored in local_spike_counter_
   * Used in SimulationManager::update_() for cycle timers
   */
  size_t get_local_spike_counter() const;
#endif

private:
  template < typename SpikeDataT >
  void gather_spike_data_( std::vector< SpikeDataT >& send_buffer,
    std::vector< SpikeDataT >& recv_buffer,
    const bool is_long_delay );

  void resize_send_recv_buffers_spike_data_( const bool is_long_delay = false );

  /**
   * Moves spikes from on grid and off grid spike registers to correct
   * locations in MPI buffers.
   *
   * Accumulates count of spikes to be sent to any rank in num_spikes_per_rank.
   * Passed as argument, so that values accumulate as we call once for plain and once for offgrid spikes.
   */
  template < typename SpikeDataWithRankT, typename SpikeDataT >
  void collocate_spike_data_buffers_( SendBufferPosition& send_buffer_position,
    std::vector< std::vector< SpikeDataWithRankT >* >& spike_register,
    std::vector< SpikeDataT >& send_buffer,
    std::vector< size_t >& num_spikes_per_rank );

  /**
   * Set end marker for per-rank-chunks signalling completion and providing shrink/grow information.
   */
  template < typename SpikeDataT >
  void set_end_marker_( const SendBufferPosition& send_buffer_position,
    std::vector< SpikeDataT >& send_buffer,
    size_t local_max_spikes_per_rank,
    const size_t num_procs,
    const bool is_long_delay );

  /**
   * Resets marker in MPI buffer that signals end of communication
   * across MPI ranks.
   */
  template < typename SpikeDataT >
  void reset_complete_marker_spike_data_( const SendBufferPosition& send_buffer_position,
    std::vector< SpikeDataT >& send_buffer,
    const size_t num_procs ) const;

  /**
   * Get required buffer size.
   *
   * @returns maximum of required buffer sizes communicated by all ranks
   */
  template < typename SpikeDataT >
  size_t get_global_max_spikes_per_rank_( const SendBufferPosition& send_buffer_position,
    std::vector< SpikeDataT >& recv_buffer,
    const size_t num_procs,
    const bool is_long_delay ) const;


  /**
   * Reads spikes from MPI buffers and delivers them to ringbuffer of nodes.
   */
  template < typename SpikeDataT >
  void deliver_events_( const size_t tid, const std::vector< SpikeDataT >& recv_buffer, const bool is_long_delay );

  /**
   * Deletes all spikes from spike registers and resets spike counters.
   */
  void reset_spike_register_( const size_t tid );

#ifdef HAVE_MORPH
  //! Delete all spikes from the spike registers of the long path of morph.
  void reset_spike_register_long_delay_( const size_t tid );
#endif

  /**
   * Resizes spike registers according minimal delay so it can accommodate all possible lags.
   */
  static bool is_marked_for_removal_( const Target& target );

  /**
   * Fills MPI buffer for communication of connection information from
   * presynaptic to postsynaptic side. Builds TargetData objects from
   * SourceTable and connections information.
   */
  bool collocate_target_data_buffers_( const size_t tid,
    const AssignedRanks& assigned_ranks,
    TargetSendBufferPosition& send_buffer_position );

#ifdef HAVE_MORPH
  //! Variant of collocate_target_data_buffers_() for the long path of morph.
  bool collocate_target_data_buffers_long_delay_( const size_t tid,
    const AssignedRanks& assigned_ranks,
    TargetSendBufferPosition& send_buffer_position );
#endif

  bool collocate_target_data_buffers_compressed_( const size_t tid,
    const AssignedRanks& assigned_ranks,
    TargetSendBufferPosition& send_buffer_position );

#ifdef HAVE_MORPH
  //! Variant of collocate_target_data_buffers_compressed_() for the long path of morph.
  bool collocate_target_data_buffers_compressed_long_delay_( const size_t tid,
    const AssignedRanks& assigned_ranks,
    TargetSendBufferPosition& send_buffer_position );
#endif

  /**
   * Sets marker in MPI buffer that signals end of communication across MPI ranks.
   */
  void set_complete_marker_target_data_( const AssignedRanks& assigned_ranks,
    const TargetSendBufferPosition& send_buffer_position,
    const bool is_long_delay );

  /**
   * Reads TargetData objects from MPI buffers and creates Target objects on TargetTable (presynaptic part of
   * connection infrastructure).
   */
  bool distribute_target_data_buffers_( const size_t tid );

#ifdef HAVE_MORPH
  //! Variant of distribute_target_data_buffers_() for the long path of morph.
  bool distribute_target_data_buffers_long_delay_( const size_t tid );

  /**
   * Variant of distribute_target_data_buffers_() for the short path of morph.
   *
   * The target table stores the index of the target process within the local group, because the short-path
   * spikes are exchanged on the communicator of the local group.
   */
  bool distribute_target_data_buffers_comm_local_( const size_t tid );
#endif

  /**
   * Sends event e to all targets of node source. Delivers events from devices directly to targets.
   */
  template < class EventT >
  void send_local_( Node& source, EventT& e, const long lag );
  void send_local_( Node& source, SecondaryEvent& e, const long lag );

  //--------------------------------------------------//

  bool off_grid_spiking_;  //!< indicates whether spikes are not constrained to the grid

  /**
   * Table of pre-computed modulos.
   *
   * This table is used to map time steps, given as offset from now, to ring-buffer bins. There are
   * n = min_delay + max_delay bins in a ring buffer. The table holds i mod n for i = 0, ..., 2n - 1 and does not change
   * during a simulation; the bin of offset d is moduli_[ moduli_offset_ + d ], with moduli_offset_ = T mod n for the
   * network clock T (see CycleOffsets_).
   * @see RingBuffer
   */
  std::vector< long > moduli_;

  /**
   * Table of pre-computed slice-based modulos.
   *
   * This table is used to map time steps, given as offset from now, to slice-based ring-buffer bins. There are
   * nbuff = ceil( ( min_delay + max_delay ) / min_delay ) bins in a slice-based ring buffer, one per slice. The value
   * for the step T + d is ( ( T + d ) / min_delay ) mod nbuff, which is periodic in T with the period
   * p = min_delay * nbuff. The table holds ( i / min_delay ) mod nbuff for i = 0, ..., p + min_delay + max_delay - 1
   * and does not change during a simulation; the bin of offset d is slice_moduli_[ slice_moduli_offset_ + d ], with
   * slice_moduli_offset_ = T mod p.
   * @see SliceRingBuffer
   */
  std::vector< long > slice_moduli_;

  //! Number of entries of a ring buffer, min_delay + max_delay (the valid offsets d are 0, ..., num_moduli_ - 1).
  long num_moduli_;

  /**
   * Offsets into the modulo tables, the only part that changes when the network clock advances.
   *
   * They have a cache line of their own, so that the rest of the object, which all threads read for every event, is
   * not invalidated in every time slice.
   */
  struct alignas( 64 ) CycleOffsets_
  {
    long moduli_offset_ = 0;
    long slice_moduli_offset_ = 0;
  };
  CycleOffsets_ offsets_;
  long slice_moduli_period_;  //!< min_delay * nbuff, period of the slice-based modulos

  /**
   * Register of emitted spikes.
   *
   * All spikes to be delivered non-locally are first written to this register by the thread generating the spike.
   * They are later transferred to communication buffers and exchanged globally.
   *
   * The outer dimension represents the thread generating the spikes, the second dimension the individual spikes.
   *
   * @note We store here pointers to the vectors for the individual threads so that those vectors, including their
   * administrative metadata will be stored in thread-local memory.
   */
  std::vector< std::vector< SpikeDataWithRank >* > emitted_spikes_register_;

#ifdef HAVE_MORPH
  //! Register of emitted spikes of the long path of morph; lag relative to the beginning of the interval
  std::vector< std::vector< SpikeDataWithRank >* > emitted_spikes_register_long_delay_;
#endif

  /**
   * Register of emitted off-grid spikes.
   *
   * All off-grid spikes to be delivered non-locally are first written to this register by the thread generating the
   * spike. They are later transferred to communication buffers and exchanged globally.
   *
   * The outer dimension represents the thread generating the spikes, the second dimension the individual spikes.
   *
   * @note We store here pointers to the vectors for the individual threads so that those vectors, including their
   * administrative metadata will be stored in thread-local memory.
   */
  std::vector< std::vector< OffGridSpikeDataWithRank >* > off_grid_emitted_spikes_register_;

#ifdef HAVE_MORPH
  //! Register of emitted off-grid spikes of the long path of morph
  std::vector< std::vector< OffGridSpikeDataWithRank >* > off_grid_emitted_spikes_register_long_delay_;
#endif

  /**
   * Buffer to collect the secondary events after serialization.
   */
  std::vector< unsigned int > send_buffer_secondary_events_;
  std::vector< unsigned int > recv_buffer_secondary_events_;

  /**
   * Number of generated spike events (both off- and on-grid) during the last call to simulate.
   */
  std::vector< unsigned long > local_spike_counter_;

  std::vector< SpikeData > send_buffer_spike_data_;
  std::vector< SpikeData > recv_buffer_spike_data_;
  std::vector< OffGridSpikeData > send_buffer_off_grid_spike_data_;
  std::vector< OffGridSpikeData > recv_buffer_off_grid_spike_data_;

  std::vector< TargetData > send_buffer_target_data_;
  std::vector< TargetData > recv_buffer_target_data_;

  //! whether size of MPI buffer for communication of connections was changed
  bool buffer_size_target_data_has_changed_;

#ifdef HAVE_MORPH
  //! MPI buffers of the long path of morph
  std::vector< SpikeData > send_buffer_spike_data_long_delay_;
  std::vector< SpikeData > recv_buffer_spike_data_long_delay_;
  std::vector< OffGridSpikeData > send_buffer_off_grid_spike_data_long_delay_;
  std::vector< OffGridSpikeData > recv_buffer_off_grid_spike_data_long_delay_;
  std::vector< TargetData > send_buffer_target_data_long_delay_;
  std::vector< TargetData > recv_buffer_target_data_long_delay_;
  bool buffer_size_target_data_has_changed_long_delay_;
#endif
  /**
   * Largest number of spikes sent from any rank to any other rank in last spike exchange round.
   *
   * The spike buffer section for any rank must be at least this size. Therefore, this number controls
   * buffer resizing.
   */
  size_t global_max_spikes_per_rank_;
#ifdef HAVE_MORPH
  size_t global_max_spikes_per_rank_long_delay_;  //!< as global_max_spikes_per_rank_, for the long path of morph
#endif

  double send_recv_buffer_shrink_limit_;  //!< shrink buffer only if below this limit
  double send_recv_buffer_shrink_spare_;  //!< leave this fraction more space than minimally needed
  double send_recv_buffer_grow_extra_;    //!< when growing, add this fraction extra space

  /**
   * Log all resize events.
   *
   * This is maintained by the main thread, which is responsible for communication and resizing.
   */
  BufferResizeLog send_recv_buffer_resize_log_;
#ifdef HAVE_MORPH
  BufferResizeLog send_recv_buffer_resize_log_long_delay_;  //!< resize log of the long path of morph
#endif

  PerThreadBoolIndicator gather_completed_checker_;

  // private stop watches for benchmarking purposes
  // (intended for internal core developers, not for use in the public API)
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > sw_collocate_spike_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > sw_communicate_spike_data_;
  Stopwatch< StopwatchGranularity::Detailed, StopwatchParallelism::MasterOnly > sw_communicate_target_data_;
};

inline void
EventDeliveryManager::reset_spike_register_( const size_t tid )
{
  emitted_spikes_register_[ tid ]->clear();
  off_grid_emitted_spikes_register_[ tid ]->clear();
}

#ifdef HAVE_MORPH
inline void
EventDeliveryManager::reset_spike_register_long_delay_( const size_t tid )
{
  emitted_spikes_register_long_delay_[ tid ]->clear();
  off_grid_emitted_spikes_register_long_delay_[ tid ]->clear();
}
#endif

inline bool
EventDeliveryManager::is_marked_for_removal_( const Target& target )
{
  return target.is_processed();
}

inline void
EventDeliveryManager::send_to_node( Event& e )
{
  e();
}

inline bool
EventDeliveryManager::get_off_grid_communication() const
{
  return off_grid_spiking_;
}

inline void
EventDeliveryManager::set_off_grid_communication( bool off_grid_spiking )
{
  off_grid_spiking_ = off_grid_spiking;
}

inline size_t
EventDeliveryManager::read_toggle() const
{
  // define in terms of write_toggle() to ensure consistency
  return 1 - write_toggle();
}

inline long
EventDeliveryManager::get_modulo( long d )
{
  // Note, here d may be 0, since bin 0 represents the "current" time
  // when all events due are read out.
  assert( 0 <= d and d < num_moduli_ );

  return moduli_[ offsets_.moduli_offset_ + d ];
}

inline long
EventDeliveryManager::get_slice_modulo( long d )
{
  // Note, here d may be 0, since bin 0 represents the "current" time
  // when all events due are read out.
  assert( 0 <= d and d < num_moduli_ );

  return slice_moduli_[ offsets_.slice_moduli_offset_ + d ];
}

#ifdef HAVE_MORPH
inline bool
EventDeliveryManager::long_delay_exchange_carried_spikes() const
{
  return global_max_spikes_per_rank_long_delay_ > 0;
}
#endif

}  // namespace nest

#endif /* EVENT_DELIVERY_MANAGER_H */
