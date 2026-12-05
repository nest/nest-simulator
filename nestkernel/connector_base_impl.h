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

// Includes from nestkernel:
#include "axonal_delay_archiving_node.h"
#include "delay_checker.h"
#include "delay_types.h"
#include "event.h"
#include "exceptions.h"
#include "kernel_manager.h"
#include "nest_time.h"

// Includes from models:
#include "weight_recorder.h"

#ifndef CONNECTOR_BASE_IMPL_H
#define CONNECTOR_BASE_IMPL_H

namespace nest
{

template < typename ConnectionT >
void
Connector< ConnectionT >::register_axonal_delay_correction_required_( const ConnectionT& c )
{
  register_axonal_delay_correction_required_( kernel().vp_manager.get_thread_id(), c );
}

template < typename ConnectionT >
void
Connector< ConnectionT >::register_axonal_delay_correction_required_( const size_t tid, const ConnectionT& c )
{
  if constexpr ( ConnectionT::requires_axonal_delay_correction )
  {
    if ( c.get_axonal_delay_steps() >= c.get_dendritic_delay_steps() )
    {
      axonal_delay_correction_required_ = true;
      kernel().connection_manager.register_predominant_axonal_delay( tid );
    }
  }
}

template < typename ConnectionT >
void
Connector< ConnectionT >::set_axonal_delay_synapse_status_( const size_t tid,
  const size_t lcid,
  const Dictionary& dict,
  ConnectorModel& cm )
{
  const bool delay_key_present = dict.known( names::axonal_delay ) or dict.known( names::dendritic_delay );
  if ( delay_key_present
    and ( kernel().simulation_manager.has_been_simulated() or kernel().simulation_manager.has_ever_been_prepared() ) )
  {
    throw BadProperty( "Dendritic and axonal delays cannot be changed after Prepare or Simulate has been called." );
  }

  if ( delay_key_present and not dict.known( names::delay ) )
  {
    long new_dendritic_steps = C_[ lcid ].get_dendritic_delay_steps();
    long new_axonal_steps = C_[ lcid ].get_axonal_delay_steps();
    AxonalDendriticDelay::parse_delay_updates( dict, new_dendritic_steps, new_axonal_steps );

    // Validate target compatibility before set_status() mutates DelayChecker.
    if ( new_axonal_steps + new_dendritic_steps > 0 and new_axonal_steps >= new_dendritic_steps )
    {
      Node* target = C_[ lcid ].get_target( tid );
      if ( not target->supports_axonal_delay_corrections() )
      {
        throw IllegalConnection(
          "Target model does not support synapses with predominantly axonal delay, i.e., with an axonal "
          "delay of at least the dendritic delay." );
      }

      WeightCorrectionEvent e;
      target->handles_test_event( e, C_[ lcid ].get_rport() );
    }
  }

  const DelayChecker saved_delay_checker = kernel().connection_manager.get_delay_checker();
  ConnectionT updated = C_[ lcid ];
  try
  {
    updated.set_status( dict, static_cast< GenericConnectorModel< ConnectionT >& >( cm ) );
  }
  catch ( ... )
  {
    kernel().connection_manager.get_delay_checker() = saved_delay_checker;
    throw;
  }

  if ( delay_key_present )
  {
    updated.on_delay_changed();
    C_[ lcid ] = updated;
    C_[ lcid ].get_target( tid )->update_stdp_connection_delay(
      C_[ lcid ].get_dendritic_delay_ms(), C_[ lcid ].get_axonal_delay_ms() );
    register_axonal_delay_correction_required_( tid, C_[ lcid ] );
  }
  else
  {
    C_[ lcid ] = updated;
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
  const double t_spike_critical_interval_end,
  const double t_post_spike )
{
  typename ConnectionT::CommonPropertiesType const& cp = static_cast< GenericConnectorModel< ConnectionT >* >(
    kernel().model_manager.get_connection_models( tid )[ entry.get_syn_id() ] )
                                                           ->get_common_properties();
  C_[ entry.get_lcid() ].correct_weight_stdp_ax_delay( tid, entry, t_spike_critical_interval_end, t_post_spike, cp );
}

}  // of namespace nest

#endif
