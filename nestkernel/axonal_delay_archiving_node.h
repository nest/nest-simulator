/*
 *  axonal_delay_archiving_node.h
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

#ifndef AXONAL_DELAY_ARCHIVING_NODE_H
#define AXONAL_DELAY_ARCHIVING_NODE_H

// C++ includes:
#include <vector>

// Includes from nestkernel:
#include "nest_time.h"
#include "nest_types.h"
#include "static_assert.h"
#include "structural_plasticity_node.h"

namespace nest
{

/**
 * Information on a received pre-synaptic spike which is buffered by an AxonalDelayArchivingNode, so that the weight of
 * the synapse which transmitted it, and the spike itself, can be corrected retrospectively.
 *
 * Entries are handed to the synapse when it is corrected; the synapse reads the entry and records the outcome of the
 * correction in it.
 */
class CorrectionEntrySTDPAxDelay
{
public:
  CorrectionEntrySTDPAxDelay( const size_t lcid,
    const synindex syn_id,
    const double t_last_pre_spike,
    const double weight_revert,
    const double new_weight,
    const double K_plus_revert,
    const long next_offset = -1 )
    : lcid_( lcid )
    , syn_id_( syn_id )
    , t_last_pre_spike_( t_last_pre_spike )
    , weight_revert_( weight_revert )
    , new_weight_( new_weight )
    , K_plus_revert_( K_plus_revert )
    , next_offset_( next_offset )
  {
  }

  //! Local connection index of the synapse which transmitted the spike.
  size_t
  get_lcid() const
  {
    return lcid_;
  }

  //! Synapse type of the synapse which transmitted the spike.
  synindex
  get_syn_id() const
  {
    return syn_id_;
  }

  /**
   * Whether the spike was transmitted by the connection with the given synapse type and local connection index. Local
   * connection indices are only unique among the connections of one synapse type, so both are needed.
   */
  bool
  is_from_connection( const synindex syn_id, const size_t lcid ) const
  {
    return syn_id_ == syn_id and lcid_ == lcid;
  }

  //! Time of the last pre-synaptic spike before this spike.
  double
  get_t_last_pre_spike() const
  {
    return t_last_pre_spike_;
  }

  //! Synaptic weight to revert to (STDP depression needs to be undone) before a correction.
  double
  get_weight_revert() const
  {
    return weight_revert_;
  }

  void
  set_weight_revert( const double weight_revert )
  {
    weight_revert_ = weight_revert;
  }

  //! Weight of the synapse after the latest correction.
  double
  get_new_weight() const
  {
    return new_weight_;
  }

  void
  set_new_weight( const double new_weight )
  {
    new_weight_ = new_weight;
  }

  //! Pre-synaptic trace before the possibly incorrect facilitation.
  double
  get_K_plus_revert() const
  {
    return K_plus_revert_;
  }

  /**
   * Whether another spike on this connection follows this one, including spikes in the same slot.
   */
  bool
  has_next() const
  {
    return next_offset_ != -1;
  }

  /**
   * Steps from the slot of this entry to the slot of the next spike on this connection. Stored as an interval rather
   * than a lag because the lag of a given slot decreases by min_delay every slice.
   */
  long
  get_next_offset() const
  {
    return next_offset_;
  }

  void
  set_next_offset( const long next_offset )
  {
    next_offset_ = next_offset;
  }

private:
  unsigned int lcid_;        //!< local connection index
  unsigned int syn_id_;      //!< synapse-type index
  double t_last_pre_spike_;  //!< time of the last pre-synaptic spike before this spike
  double weight_revert_;     //!< synaptic weight to revert to (STDP depression needs to be undone)
  double new_weight_;        //!< new weight after the latest correction
  double K_plus_revert_;     //!< pre-synaptic trace before possibly incorrect facilitation
  long next_offset_;         //!< steps to the next spike on this connection (-1 if none)
};

//! check for correct correction entry size
using success_correction_entry_size = StaticAssert< sizeof( CorrectionEntrySTDPAxDelay ) == 48 >::success;

/**
 * A node which buffers the information needed to retrospectively correct incoming STDP synapses with
 * predominantly axonal delays.
 *
 * Due to the long axonal delays, relevant spikes of this neuron might not yet be available at the time when
 * incoming synapses are updated (spike delivery). Therefore, for each spike received through an STDP synapse
 * with predominantly axonal delay, information is stored for a short period of time allowing for
 * retrospective correction of the synapse and the already delivered spike.
 *
 * This is deliberately kept separate from ArchivingNode, which archives post-synaptic spike history: the two
 * concerns are independent, and a model can support axonal delays without inheriting the spike history (as
 * NESTML-generated models do, which derive from StructuralPlasticityNode and generate their own archiving
 * code).
 *
 * To support incoming synapses with predominantly axonal delays, derived models must call pre_run_hook_()
 * from pre_run_hook(), handle WeightCorrectionEvent and return true from supports_axonal_delay_corrections().
 *
 * ArchivingNode::set_spiketime() calls correct_synapses_stdp_ax_delay_() once per emitted spike. Models with
 * their own spike archive must make these calls themselves and count the returned number of connections as
 * history reads for each spike.
 *
 * During preparation, pre_run_hook_() registers affected nodes with the NodeManager.
 * The SimulationManager retires expired entries after each update, including those of frozen nodes.
 */
class AxonalDelayArchivingNode : public StructuralPlasticityNode
{
public:
  AxonalDelayArchivingNode();

  AxonalDelayArchivingNode( const AxonalDelayArchivingNode& );

  /**
   * Register a new incoming STDP connection, so this node knows whether it has to maintain correction
   * entries at all.
   *
   * Nodes which also archive post-synaptic spike history reach this through
   * ArchivingNode::register_stdp_connection(); nodes which do not have to call it themselves.
   */
  void register_axonal_delay_connection( const double dendritic_delay, const double axonal_delay );

  /**
   * Buffer a correction entry for the critical time window.
   *
   * @param spike_event Incoming pre-synaptic spike which could potentially need a correction after the next
   * post-synaptic spike.
   * @param t_last_pre_spike The time of the last pre-synaptic spike that was processed before the current one.
   * @param weight_revert The synaptic weight before depression after facilitation as baseline for potential later
   * correction.
   * @param new_weight The synaptic weight after the spike was transmitted, i.e., the weight the synapse is left with
   * if no correction follows.
   * @param K_plus_revert The pre-synaptic trace before the possibly incorrect facilitation.
   * @param time_while_critical The number of time steps until the spike no longer needs to be corrected.
   */
  void add_correction_entry_stdp_ax_delay( SpikeEvent& spike_event,
    const double t_last_pre_spike,
    const double weight_revert,
    const double new_weight,
    const double K_plus_revert,
    const double time_while_critical );

  /**
   * Update the base weight for all buffered spikes on this connection.
   */
  void update_weight_revert( const synindex syn_id, const size_t lcid, const double weight_revert );

  /**
   * Retire correction entries for lags in [from, to) of the current slice.
   *
   * The last spike on a connection in each slot passes its final weight to the next slot for that connection.
   * The SimulationManager retires slots after the update. A post-synaptic spike can retire earlier slots
   * during the update. These slots stay empty until the next delivery.
   */
  void retire_correction_entries_stdp_ax_delay( const long from, const long to );

protected:
  /**
   * For nodes with predominantly axonal input, resize the correction buffer as needed and register the node
   * with the NodeManager.
   */
  void pre_run_hook_();

  /**
   * @deprecated This function has no effect. It is retained for compatibility with models written for NEST 3.11.
   */
  void
  clear_expired_correction_entries_stdp_ax_delay_( const size_t )
  {
  }

  /**
   * Triggered when this neuron spikes, to correct all relevant incoming STDP synapses with predominantly axonal delays
   * and corresponding received spikes.
   *
   * Each call accounts for a single post-synaptic spike, so a spike with multiplicity m requires m calls.
   *
   * @returns the number of corrected synapses, i.e., the number of incoming STDP connections which have seen
   * this spike through a correction rather than through the regular spike history. A connection with several spikes
   * in flight is corrected for each of them, but counts once.
   */
  size_t correct_synapses_stdp_ax_delay_( const Time& t_spike );

private:
  //! Retire the correction entries of the time slot of the given step of the current slice.
  void retire_correction_slot_stdp_ax_delay_( const long lag );

  /**
   * Correction entries grouped by the end of the critical interval (t_pre + axonal delay - dendritic delay).
   */
  std::vector< std::vector< CorrectionEntrySTDPAxDelay > > correction_entries_stdp_ax_delay_;

  //! false by default and set to true if any incoming connection has predominant axonal delays
  bool has_predominant_stdp_ax_delay_;
};

}  // of namespace

#endif
