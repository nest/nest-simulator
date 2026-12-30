/*
 *  connector_base.h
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

#ifndef CONNECTOR_BASE_H
#define CONNECTOR_BASE_H

// Generated includes:
#include "config.h"

// C++ includes:
#include <cstdlib>
#include <vector>

// Includes from libnestutil:
#include "compose.hpp"
#include "sort.h"
#include "vector_util.h"

// Includes from nestkernel:
#include "common_synapse_properties.h"
#include "connection_id.h"
#include "connection_label.h"
#include "connector_model.h"
#include "direct_spike_delivery.h"
#include "event.h"
#include "nest_names.h"
#include "node.h"
#include "node_collection.h"
#include "source.h"
#include "source_table.h"
#include "spikecounter.h"


namespace nest
{

class CorrectionEntrySTDPAxDelay;

/**
 * Base class to allow storing Connectors for different synapse types in vectors. We define the interface here to avoid
 * casting.
 *
 * @note If any member functions need to do something special for a given connection type, declare specializations in
 * the corresponding header file and define them in the corresponding source file. For an example, see
 * `eprop_synapse_bsshslm_2020`.
 */
class ConnectorBase
{

public:
  // Destructor needs to be declared virtual to avoid undefined
  // behavior, avoid possible memory leak and needs to be defined to
  // avoid linker error, see, e.g., Meyers, S. (2005) p40ff
  virtual ~ConnectorBase() {};

  /**
   * Return syn_id_ of the synapse type of this Connector (size_t in list of synapse prototypes).
   */
  virtual synindex get_syn_id() const = 0;

  /**
   * Return the number of connections in this Connector.
   */
  virtual size_t size() const = 0;

  /**
   * Write status of the connection at position lcid to the dictionary dict.
   */
  virtual void get_synapse_status( const size_t tid, const size_t lcid, Dictionary& dict ) const = 0;

  /**
   * Set status of the connection at position lcid according to the dictionary dict.
   */
  virtual void set_synapse_status( const size_t tid, const Dictionary& dict, ConnectorModel& cm ) = 0;

  /**
   * Add ConnectionID with given source_node_id and lcid to conns. If target_node_id is given, only add connection if
   * target_node_id matches the node_id of the target of the connection.
   */
  virtual void get_connection( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const size_t lcid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const = 0;

  /**
   * Add Connections with given source_node_id and lcid to conns. If target is given, only add connection if
   * target contains the node ID of the target of the connection.
   *
   * @note target must be passed as const& to NodeCollectionPTR, because otherwise reference counting on
   * the shared_ptr in a thread-parallel context will lead to significant thread contention.
   */
  virtual void get_connection_with_specified_targets( const size_t source_node_id,
    const NodeCollectionPTR& target,
    const size_t tid,
    const size_t lcid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const = 0;

  /**
   * Add ConnectionIDs with given source_node_id to conns, looping over all lcids. If target_node_id is given, only add
   * connection if target_node_id matches the node ID of the target of the connection.
   */
  virtual void get_all_connections( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const = 0;

  /**
   * For a given target_node_id add lcids of all connections with matching node ID of target to source_lcids.
   */
  virtual void
  get_source_lcids( const size_t tid, const size_t target_node_id, std::vector< size_t >& source_lcids ) const = 0;

  /**
   * For a given start_lcid add node IDs of all targets that belong to the same source to target_node_ids.
   */
  virtual void get_target_node_ids( const size_t tid,
    const size_t start_lcid,
    const std::string& post_synaptic_element,
    std::vector< size_t >& target_node_ids ) const = 0;

  /**
   * For a given lcid return the node ID of the target of the connection.
   */
  virtual size_t get_target_node_id( const size_t tid, const unsigned int lcid ) const = 0;

  /**
   * Send the event e to all connections of this Connector.
   */
  virtual void send_to_all( const size_t tid, const std::vector< ConnectorModel* >& cm, Event& e ) = 0;

  /**
   * Send the event e to the connection at position lcid. Return bool indicating whether the following connection
   * belongs to the same source.
   */
  virtual size_t send( const size_t tid, const size_t lcid, const std::vector< ConnectorModel* >& cm, Event& e ) = 0;

  /**
   * On occurrence of a post-synaptic spike, correct the weight update of a previous pre-synaptic spike which was
   * processed before the current post-synaptic spike, but had to be processed after it, if it was known at this point
   * in time. The new weight of the synapse is recorded in the correction entry.
   *
   * @param tid The thread storing the synapse.
   * @param entry Correction entry of the pre-synaptic spike which needs a correction. It identifies the synapse
   * (synapse type and local connection index) and holds the data required for the correction.
   * @param t_spike_critical_interval_end End of the critical interval of the pre-synaptic spike which needs a
   * correction.
   * @param t_post_spike Time of the current post-synaptic spike.
   */
  virtual void correct_weight_stdp_ax_delay( const size_t tid,
    CorrectionEntrySTDPAxDelay& entry,
    const Time& t_spike_critical_interval_end,
    const double t_post_spike ) = 0;

  virtual void
  send_weight_event( const size_t tid, const unsigned int lcid, Event& e, const CommonSynapseProperties& cp ) = 0;

  /**
   * Update weights of dopamine modulated STDP connections.
   */
  virtual void trigger_update_weight( const long vt_node_id,
    const size_t tid,
    const std::vector< spikecounter >& dopa_spikes,
    const double t_trig,
    const std::vector< ConnectorModel* >& cm ) = 0;

  /**
   * Sort connections according to source node IDs.
   */
  virtual void sort_connections( BlockVector< Source >& ) = 0;

  /**
   * Set a flag in the connection indicating whether the following connection belongs to the same source.
   */
  virtual void set_source_has_more_targets( const size_t lcid, const bool has_more_targets ) = 0;

  /**
   * Return lcid of the first connection after start_lcid (inclusive) where the node_id of the target matches
   * target_node_id. If there are no matches, the function returns invalid_index.
   */
  virtual size_t find_first_target( const size_t tid, const size_t start_lcid, const size_t target_node_id ) const = 0;

  /**
   * Return lcid of first connection matching source and target node id and that
   * is not disabled.
   *
   * Intended for use with unsorted (uncompressed) connections.
   */
  virtual size_t find_enabled_connection( const size_t tid,
    const size_t syn_id,
    const size_t source_node_id,
    const size_t target_node_id,
    const SourceTable& source_table ) const = 0;

  /**
   * Disable the transfer of events through the connection at position lcid.
   */
  virtual void disable_connection( const size_t lcid ) = 0;

  /**
   * Remove disabled connections from the connector.
   */
  virtual void remove_disabled_connections( const size_t first_disabled_index ) = 0;

  /**
   * Discard the input-buffer addresses of the targets used by direct spike delivery.
   *
   * Called by SimulationManager::prepare(), because input buffers may be reallocated there.
   */
  virtual void clear_direct_spike_table() = 0;
};

/**
 * Homogeneous connector, contains synapses of one particular type (syn_id_).
 */
template < typename ConnectionT >
class Connector : public ConnectorBase
{
private:
  BlockVector< ConnectionT > C_;

  /**
   * Input-buffer addresses of the targets, indexed by target index.
   *
   * Only used for hpc connections with ConnectionT::supports_direct_delivery, see send_direct_().
   */
  DirectSpikeTable direct_table_;
  const synindex syn_id_;

  /**
   * Whether any connection held here can ever require a retrospective correction.
   *
   * Only a connection whose axonal delay is at least its dendritic delay can be reached by a correction, and only
   * such a connection needs the receiving neuron to be able to find its way back to it. Keeping this as a flag on the
   * Connector rather than testing each connection keeps the check out of the per-connection send loop.
   */
  bool axonal_delay_correction_required_;

  /**
   * Fold a newly added or modified connection into axonal_delay_correction_required_ and the kernel-wide
   * predominant axonal delay flag. Implemented in connector_base_impl.h.
   */
  void register_axonal_delay_correction_required_( const ConnectionT& c );

public:
  explicit Connector( const synindex syn_id )
    : syn_id_( syn_id )
    , axonal_delay_correction_required_( false )
  {
  }

  ~Connector() override
  {
    C_.clear();
  }

  synindex
  get_syn_id() const override
  {
    return syn_id_;
  }

  size_t
  size() const override
  {
    return C_.size();
  }

  void
  get_synapse_status( const size_t tid, const size_t lcid, Dictionary& dict ) const override
  {
    assert( lcid < C_.size() );

    C_[ lcid ].get_status( dict );

    // get target node ID here, where tid is available
    // necessary for hpc synapses using TargetIdentifierIndex
    dict[ names::target ] = static_cast< long >( C_[ lcid ].get_target( tid )->get_node_id() );
  }

  void
  set_synapse_status( const size_t lcid, const Dictionary& dict, ConnectorModel& cm ) override
  {
    assert( lcid < C_.size() );

    C_[ lcid ].set_status( dict, static_cast< GenericConnectorModel< ConnectionT >& >( cm ) );

    // the delays may have changed
    register_axonal_delay_correction_required_( C_[ lcid ] );
  }

  void
  push_back( const ConnectionT& c )
  {
    register_axonal_delay_correction_required_( c );
    C_.push_back( c );
  }

  void
  push_back( ConnectionT&& c )
  {
    register_axonal_delay_correction_required_( c );
    C_.push_back( std::move( c ) );
  }

  void
  get_connection( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const size_t lcid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const override
  {
    if ( not C_[ lcid ].is_disabled() )
    {
      if ( synapse_label == UNLABELED_CONNECTION or C_[ lcid ].get_label() == synapse_label )
      {
        const size_t current_target_node_id = C_[ lcid ].get_target( tid )->get_node_id();
        if ( target_node_id == 0 or target_node_id == current_target_node_id )
        {
          conns.push_back( ConnectionID( source_node_id, current_target_node_id, tid, syn_id_, lcid ) );
        }
      }
    }
  }

  void
  get_connection_with_specified_targets( const size_t source_node_id,
    const NodeCollectionPTR& target,
    const size_t tid,
    const size_t lcid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const override
  {
    if ( not C_[ lcid ].is_disabled() )
    {
      if ( synapse_label == UNLABELED_CONNECTION or C_[ lcid ].get_label() == synapse_label )
      {
        const size_t current_target_node_id = C_[ lcid ].get_target( tid )->get_node_id();
        if ( target->contains( current_target_node_id ) )
        {
          conns.push_back( ConnectionID( source_node_id, current_target_node_id, tid, syn_id_, lcid ) );
        }
      }
    }
  }

  void
  get_all_connections( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const long synapse_label,
    std::deque< ConnectionID >& conns ) const override
  {
    for ( size_t lcid = 0; lcid < C_.size(); ++lcid )
    {
      get_connection( source_node_id, target_node_id, tid, lcid, synapse_label, conns );
    }
  }

  void
  get_source_lcids( const size_t tid, const size_t target_node_id, std::vector< size_t >& source_lcids ) const override
  {
    for ( size_t lcid = 0; lcid < C_.size(); ++lcid )
    {
      const size_t current_target_node_id = C_[ lcid ].get_target( tid )->get_node_id();
      if ( current_target_node_id == target_node_id and not C_[ lcid ].is_disabled() )
      {
        source_lcids.push_back( lcid );
      }
    }
  }

  void
  get_target_node_ids( const size_t tid,
    const size_t start_lcid,
    const std::string& post_synaptic_element,
    std::vector< size_t >& target_node_ids ) const override
  {
    size_t lcid = start_lcid;
    while ( true )
    {
      if ( C_[ lcid ].get_target( tid )->get_synaptic_elements( post_synaptic_element ) != 0.0
        and not C_[ lcid ].is_disabled() )
      {
        target_node_ids.push_back( C_[ lcid ].get_target( tid )->get_node_id() );
      }

      if ( not C_[ lcid ].source_has_more_targets() )
      {
        break;
      }

      ++lcid;
    }
  }

  size_t
  get_target_node_id( const size_t tid, const unsigned int lcid ) const override
  {
    return C_[ lcid ].get_target( tid )->get_node_id();
  }

  void
  send_to_all( const size_t tid, const std::vector< ConnectorModel* >& cm, Event& e ) override
  {
    if ( not ConnectionT::supports_flush_event and e.is_flush_event() )
    {
      return;
    }

    auto const& cp = static_cast< GenericConnectorModel< ConnectionT >* >( cm[ syn_id_ ] )->get_common_properties();

    for ( size_t lcid = 0; lcid < C_.size(); ++lcid )
    {
      e.set_port( lcid );
      assert( not C_[ lcid ].is_disabled() );
      C_[ lcid ].send( e, tid, cp );
    }
  }

  size_t
  send( const size_t tid, const size_t lcid, const std::vector< ConnectorModel* >& cm, Event& e ) override
  {
    if ( not ConnectionT::supports_flush_event and e.is_flush_event() )
    {
      return 0;
    }

    typename ConnectionT::CommonPropertiesType const& cp =
      static_cast< GenericConnectorModel< ConnectionT >* >( cm[ syn_id_ ] )->get_common_properties();

    // Non-local sender -> receiver retrieves ID of sender Node from SourceTable based on tid, syn_id, lcid.
    // Required for discrete-state neurons. All connections visited below share the sender, so one call per spike
    // suffices and keeps the call out of the loop over the connections (see #4069). The direct path needs it as
    // well: it hands targets without direct input to the regular Connection::send().
    e.set_sender_node_id_info( tid, syn_id_, lcid );

    if constexpr ( ConnectionT::supports_direct_delivery )
    {
      // send_direct_() sets no sender information per connection, which the axonal-delay correction would need
      static_assert( not ConnectionT::requires_axonal_delay_correction );
      const size_t n_targets = send_direct_( tid, lcid, cp, e );
      if ( n_targets > 0 )
      {
        return n_targets;
      }
    }

    size_t lcid_offset = 0;

    while ( true )
    {
      assert( lcid + lcid_offset < C_.size() );
      ConnectionT& conn = C_[ lcid + lcid_offset ];

      e.set_port( lcid + lcid_offset );
      if ( not conn.is_disabled() )
      {
        if constexpr ( ConnectionT::requires_axonal_delay_correction )
        {
          if ( axonal_delay_correction_required_ )
          {
            // the correction of long axonal delays needs the precise local connection id of each connection
            e.set_sender_node_id_info( tid, syn_id_, lcid + lcid_offset );
          }
        }

        // Some synapses, e.g., bernoulli_synapse, may not send an event after all
        const bool event_sent = conn.send( e, tid, cp );
        if ( event_sent )
        {
          send_weight_event( tid, lcid + lcid_offset, e, cp );
        }
      }
      if ( not conn.source_has_more_targets() )
      {
        break;
      }
      ++lcid_offset;
    }

    return 1 + lcid_offset;  // event was delivered to at least one target
  }

  void correct_weight_stdp_ax_delay( const size_t tid,
    CorrectionEntrySTDPAxDelay& entry,
    const Time& t_spike_critical_interval_end,
    const double t_post_spike ) override;

  /**
   * Deliver a spike to the targets of the segment starting at lcid directly into their input buffers.
   *
   * Adds the weight directly to the input buffer of the target, bypassing Connection::send(),
   * SpikeEvent::operator() and the virtual Node::handle( SpikeEvent& ). Targets whose model does not
   * support this are served by the regular path. Has the same effect as the regular path, see
   * Node::get_direct_spike_input() for the contract.
   *
   * Returns 0 and does nothing unless the kernel parameter direct_spike_delivery is set and the connections
   * have no weight recorder. Otherwise returns the number of connections of the segment (the return value
   * of send()), which is at least 1.
   *
   * @note The event is a plain SpikeEvent of multiplicity 1: for spiking synapse types, deliver_events() is
   * the only caller of send(), and send_remote() unrolls multiplicities. This is asserted, not tested at run
   * time: a test would cost time on every call and suggest to the reader a case that cannot occur.
   *
   * @note The loop over the segment advances the connection index unconditionally and uses
   * source_has_more_targets() only as the loop condition. Do not derive the index from the flag (for
   * example `lcid_offset += more_targets`): the address of the next connection would then depend on data of
   * the current one, the loads of consecutive connections could no longer overlap, and PD14 became 1 to 2 %
   * slower (measured 2026-10-29, 2 x 64 threads, Zen3).
   *
   * Implemented in connector_base_impl.h
   */
  size_t
  send_direct_( const size_t tid, const size_t lcid, const typename ConnectionT::CommonPropertiesType& cp, Event& e );

  void
  clear_direct_spike_table() override
  {
    direct_table_.clear();
  }

  // Implemented in connector_base_impl.h
  void
  send_weight_event( const size_t tid, const unsigned int lcid, Event& e, const CommonSynapseProperties& cp ) override;

  void
  trigger_update_weight( const long vt_node_id,
    const size_t tid,
    const std::vector< spikecounter >& dopa_spikes,
    const double t_trig,
    const std::vector< ConnectorModel* >& cm ) override
  {
    for ( size_t i = 0; i < C_.size(); ++i )
    {
      if ( static_cast< GenericConnectorModel< ConnectionT >* >( cm[ syn_id_ ] )
             ->get_common_properties()
             .get_vt_node_id()
        == vt_node_id )
      {
        C_[ i ].trigger_update_weight( tid,
          dopa_spikes,
          t_trig,
          static_cast< GenericConnectorModel< ConnectionT >* >( cm[ syn_id_ ] )->get_common_properties() );
      }
    }
  }

  void
  sort_connections( BlockVector< Source >& sources ) override
  {
    sort( sources, C_ );
  }

  void
  set_source_has_more_targets( const size_t lcid, const bool has_more_targets ) override
  {
    C_[ lcid ].set_source_has_more_targets( has_more_targets );
  }

  size_t
  find_first_target( const size_t tid, const size_t start_lcid, const size_t target_node_id ) const override
  {
    // TODO: Once #3544 is merged, activate this assertion. It is currently
    //       commented out to avoid circular inclusions.
    // assert( kernel().connection_manager.use_compressed_spikes() );

    size_t lcid = start_lcid;
    while ( true )
    {
      if ( C_[ lcid ].get_target( tid )->get_node_id() == target_node_id and not C_[ lcid ].is_disabled() )
      {
        return lcid;
      }

      if ( not C_[ lcid ].source_has_more_targets() )
      {
        return invalid_index;
      }

      ++lcid;
    }
  }

  size_t
  find_enabled_connection( const size_t tid,
    const size_t syn_id,
    const size_t source_node_id,
    const size_t target_node_id,
    const SourceTable& source_table ) const override
  {
    for ( size_t lcid = 0; lcid < C_.size(); ++lcid )
    {
      if ( source_table.get_node_id( tid, syn_id, lcid ) == source_node_id
        and C_[ lcid ].get_target( tid )->get_node_id() == target_node_id and not C_[ lcid ].is_disabled() )
      {
        return lcid;
      }
    }

    return invalid_index;
  }

  void
  disable_connection( const size_t lcid ) override
  {
    assert( not C_[ lcid ].is_disabled() );
    C_[ lcid ].disable();
  }

  void
  remove_disabled_connections( const size_t first_disabled_index ) override
  {
    assert( C_[ first_disabled_index ].is_disabled() );
    C_.erase( C_.begin() + first_disabled_index, C_.end() );
  }
};

}  // of namespace nest

#endif
