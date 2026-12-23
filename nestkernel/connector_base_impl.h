/*
 *  connector_base_impl.h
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

#include "connector_base.h"

// C++ includes:
#include <typeinfo>

// Includes from nestkernel:
#include "axonal_delay_archiving_node.h"
#include "kernel_manager.h"

// Includes from models:
#include "weight_recorder.h"

#ifndef CONNECTOR_BASE_IMPL_H
#define CONNECTOR_BASE_IMPL_H

namespace nest
{

template < typename ConnectionT >
size_t
Connector< ConnectionT >::send_direct_( const size_t tid,
  const size_t lcid,
  const typename ConnectionT::CommonPropertiesType& cp,
  Event& e )
{
  EventDeliveryManager& edm = kernel().event_delivery_manager;
  if ( not edm.get_direct_spike_delivery() or cp.get_weight_recorder() != nullptr )
  {
    return 0;
  }
  // An invariant, not a case to handle: for spiking synapse types, deliver_events() is the only caller of send(),
  // with plain SpikeEvents whose multiplicity send_remote() has unrolled. Do not turn this into a run-time test.
  assert( typeid( e ) == typeid( SpikeEvent ) and static_cast< SpikeEvent& >( e ).get_multiplicity() == 1 );

  const long* const moduli = edm.get_moduli_data();
  // as SpikeEvent::get_rel_delivery_steps(), without the delay
  const long rel0 = e.get_stamp().get_steps() - 1 - kernel().simulation_manager.get_slice_origin().get_steps();

  // The index advances unconditionally and the flag only decides whether the loop continues: the address of the next
  // connection must not depend on data of the current one, so that the loads of consecutive connections can overlap.
  size_t i = lcid;
  bool more_targets = true;
  do
  {
    assert( i < C_.size() );
    ConnectionT& conn = C_[ i ];
    if ( not conn.is_disabled() )
    {
      const DirectSpikeInputAddr& addr = direct_table_.get( conn, tid );
      if ( addr.is_supported() )
      {
        // the table entry is get_modulo(), which checks the range of the slot
        assert( conn.get_delay_steps() > 0
          and moduli[ rel0 + conn.get_delay_steps() ] == edm.get_modulo( rel0 + conn.get_delay_steps() ) );
        addr.add( moduli[ rel0 + conn.get_delay_steps() ], conn.get_weight() );
      }
      else
      {
        e.set_port( i );
        conn.send( e, tid, cp );
      }
    }
    more_targets = conn.source_has_more_targets();
    ++i;
  } while ( more_targets );

  return i - lcid;
}

template < typename ConnectionT >
void
Connector< ConnectionT >::register_axonal_delay_correction_required_( const ConnectionT& c )
{
  if constexpr ( ConnectionT::requires_axonal_delay_correction )
  {
    if ( c.get_axonal_delay_steps() >= c.get_dendritic_delay_steps() )
    {
      axonal_delay_correction_required_ = true;
      kernel().connection_manager.register_predominant_axonal_delay( kernel().vp_manager.get_thread_id() );
    }
  }
}

template < typename ConnectionT >
void
Connector< ConnectionT >::send_weight_event( const size_t tid,
  const unsigned int lcid,
  Event& e,
  const CommonSynapseProperties& cp )
{
  // If the pointer to the receiver node in the event is invalid,
  // the event was not sent, and a WeightRecorderEvent is therefore not created.
  if ( cp.get_weight_recorder() and e.receiver_is_valid() )
  {
    // Create new event to record the weight and copy relevant content.
    WeightRecorderEvent wr_e;
    wr_e.set_port( e.get_port() );
    wr_e.set_rport( e.get_rport() );
    wr_e.set_stamp( e.get_stamp() );
    // Sender is not available for SecondaryEvents, and not needed, so we do not
    // set it to avoid undefined behavior.
    wr_e.set_sender_node_id( kernel().connection_manager.get_source_node_id( tid, syn_id_, lcid ) );
    wr_e.set_weight( e.get_weight() );
    wr_e.set_delay_steps( e.get_delay_steps() );
    wr_e.set_receiver( *static_cast< Node* >( cp.get_weight_recorder() ) );
    // Set the node_id of the postsynaptic node as receiver node ID
    wr_e.set_receiver_node_id( e.get_receiver_node_id() );
    wr_e();
  }
}

template < typename ConnectionT >
void
Connector< ConnectionT >::correct_weight_stdp_ax_delay( const size_t tid,
  CorrectionEntrySTDPAxDelay& entry,
  const Time& t_spike_critical_interval_end,
  const double t_post_spike )
{
  typename ConnectionT::CommonPropertiesType const& cp = static_cast< GenericConnectorModel< ConnectionT >* >(
    kernel().model_manager.get_connection_models( tid )[ entry.get_syn_id() ] )
                                                           ->get_common_properties();
  C_[ entry.get_lcid() ].correct_weight_stdp_ax_delay( tid, entry, t_spike_critical_interval_end, t_post_spike, cp );
}

}  // of namespace nest

#endif
