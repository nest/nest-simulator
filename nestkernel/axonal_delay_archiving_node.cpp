/*
 *  axonal_delay_archiving_node.cpp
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

#include "axonal_delay_archiving_node.h"

// Includes from nestkernel:
#include "kernel_manager.h"

namespace nest
{

AxonalDelayArchivingNode::AxonalDelayArchivingNode()
  : StructuralPlasticityNode()
  , has_predominant_stdp_ax_delay_( false )
{
}

AxonalDelayArchivingNode::AxonalDelayArchivingNode( const AxonalDelayArchivingNode& n )
  : StructuralPlasticityNode( n )
  , has_predominant_stdp_ax_delay_( false )
{
}

void
AxonalDelayArchivingNode::pre_run_hook_()
{
  if ( has_predominant_stdp_ax_delay_ )
  {
    const size_t num_time_slots =
      kernel().connection_manager.get_min_delay() + kernel().connection_manager.get_max_delay();
    if ( correction_entries_stdp_ax_delay_.size() != num_time_slots )
    {
      correction_entries_stdp_ax_delay_.resize( num_time_slots );
    }
    kernel().node_manager.register_axonal_delay_node( *this );
  }
}

void
AxonalDelayArchivingNode::register_axonal_delay_connection( const double dendritic_delay, const double axonal_delay )
{
  if ( axonal_delay >= dendritic_delay )
  {
    has_predominant_stdp_ax_delay_ = true;
  }
}

void
AxonalDelayArchivingNode::add_correction_entry_stdp_ax_delay( SpikeEvent& spike_event,
  const double t_last_pre_spike,
  const double weight_revert,
  const double new_weight,
  const double K_plus_revert,
  const double time_while_critical )
{
  assert( correction_entries_stdp_ax_delay_.size()
    == static_cast< size_t >(
      kernel().connection_manager.get_min_delay() + kernel().connection_manager.get_max_delay() ) );

  const long lag = static_cast< long >( time_while_critical - 1 );
  const long idx = kernel().event_delivery_manager.get_modulo( lag );
  assert( static_cast< size_t >( idx ) < correction_entries_stdp_ax_delay_.size() );

  const size_t lcid = spike_event.get_sender_spike_data().get_lcid();
  const synindex syn_id = spike_event.get_sender_spike_data().get_syn_id();

  // The slot of a spike is stamp + axonal - dendritic - 1 relative to the slice origin, a pure function
  // of its own emission time, so the slot of the previous spike on this connection is this spike's slot
  // minus the interval between the two.  A negative result means that slot has already been cleared:
  // slots are only cleared during the update phase (see retire_correction_entries_stdp_ax_delay()), which follows
  // delivery, so every slot from the current origin onwards is still live.
  const long offset_to_previous = Time::delay_ms_to_steps( spike_event.get_stamp().get_ms() - t_last_pre_spike );
  const long previous_lag = lag - offset_to_previous;
  if ( previous_lag >= 0 )
  {
    const size_t previous_idx = kernel().event_delivery_manager.get_modulo( previous_lag );
    // Simultaneous spikes share a slot. Only the last spike on this connection can be the predecessor.
    auto& previous_slot = correction_entries_stdp_ax_delay_[ previous_idx ];
    for ( auto entry = previous_slot.rbegin(); entry != previous_slot.rend(); ++entry )
    {
      if ( entry->is_from_connection( syn_id, lcid ) )
      {
        entry->set_next_offset( offset_to_previous );
        break;
      }
    }
  }

  correction_entries_stdp_ax_delay_[ idx ].emplace_back(
    lcid, syn_id, t_last_pre_spike, weight_revert, new_weight, K_plus_revert );
}

void
AxonalDelayArchivingNode::retire_correction_entries_stdp_ax_delay( const long from, const long to )
{
  assert( has_predominant_stdp_ax_delay_ );

  assert( correction_entries_stdp_ax_delay_.size()
    == static_cast< size_t >(
      kernel().connection_manager.get_min_delay() + kernel().connection_manager.get_max_delay() ) );

  for ( long lag = from; lag < to; ++lag )
  {
    retire_correction_slot_stdp_ax_delay_( lag );
  }
}

void
AxonalDelayArchivingNode::retire_correction_slot_stdp_ax_delay_( const long lag )
{
  const size_t idx = kernel().event_delivery_manager.get_modulo( lag );
  assert( static_cast< size_t >( idx ) < correction_entries_stdp_ax_delay_.size() );

  for ( auto& corr_entry : correction_entries_stdp_ax_delay_[ idx ] )
  {
    // Simultaneous spikes expire together. Only the last one passes its final weight to a later slot.
    if ( corr_entry.has_next() and corr_entry.get_next_offset() > 0 )
    {
      const size_t next_idx = kernel().event_delivery_manager.get_modulo( lag + corr_entry.get_next_offset() );
      for ( auto& next_entry : correction_entries_stdp_ax_delay_[ next_idx ] )
      {
        if ( next_entry.is_from_connection( corr_entry.get_syn_id(), corr_entry.get_lcid() ) )
        {
          next_entry.set_weight_revert( corr_entry.get_new_weight() );
          break;
        }
      }
    }
  }

  correction_entries_stdp_ax_delay_[ idx ].clear();
}

void
AxonalDelayArchivingNode::update_weight_revert( const synindex syn_id, const size_t lcid, const double weight_revert )
{
  for ( auto& correction_entries_for_timestep : correction_entries_stdp_ax_delay_ )
  {
    for ( auto& corr_entry : correction_entries_for_timestep )
    {
      if ( corr_entry.is_from_connection( syn_id, lcid ) )
      {
        corr_entry.set_weight_revert( weight_revert );
      }
    }
  }
}

size_t
AxonalDelayArchivingNode::correct_synapses_stdp_ax_delay_( const Time& t_spike )
{
  size_t num_corrected_connections = 0;

  if ( has_predominant_stdp_ax_delay_ )
  {
    const Time& ori = kernel().simulation_manager.get_slice_origin();
    const Time& t_spike_rel = t_spike - ori;
    const long maxdelay_steps = kernel().connection_manager.get_max_delay();
    assert( correction_entries_stdp_ax_delay_.size()
      == static_cast< size_t >( kernel().connection_manager.get_min_delay() + maxdelay_steps ) );

    // Later entries need the final weights from earlier slots. The current slot can still be corrected by this spike.
    const long spike_lag = t_spike_rel.get_steps() - 1;
    retire_correction_entries_stdp_ax_delay( kernel().simulation_manager.get_from_step(), spike_lag );

    for ( long lag = spike_lag; lag < maxdelay_steps + 1; ++lag )
    {
      const long idx = kernel().event_delivery_manager.get_modulo( lag );
      assert( static_cast< size_t >( idx ) < correction_entries_stdp_ax_delay_.size() );

      for ( auto& corr_entry : correction_entries_stdp_ax_delay_[ idx ] )
      {
        kernel().connection_manager.correct_weight_stdp_ax_delay(
          get_thread(), corr_entry, ( ori + Time::step( lag + 1 ) ).get_ms(), t_spike.get_ms() );

        // Count one history read per connection, even if several of its spikes are still in flight.
        if ( not corr_entry.has_next() )
        {
          ++num_corrected_connections;
        }
      }
    }
  }

  return num_corrected_connections;
}

}  // of namespace nest
