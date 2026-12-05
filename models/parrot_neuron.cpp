/*
 *  parrot_neuron.cpp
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


#include "parrot_neuron.h"

// Includes from nestkernel:
#include "axonal_delay_archiving_node_impl.h"
#include "event_delivery_manager.h"
#include "genericmodel_impl.h"
#include "kernel_manager.h"
#include "nest_impl.h"
#include "simulation_manager.h"

class Dictionary;

namespace nest
{
void
register_parrot_neuron( const std::string& name )
{
  register_node_model< parrot_neuron >( name );
}


parrot_neuron::parrot_neuron()
  : ArchivingNode()
  , FlushEventMechanism()
{
}

void
parrot_neuron::init_buffers_()
{
  B_.n_spikes_.clear();  // includes resize
  ArchivingNode::clear_history();
}

void
parrot_neuron::update( Time const& origin, const long from, const long to )
{
  for ( long lag = from; lag < to; ++lag )
  {
    const long t = origin.get_steps() + lag;
    const unsigned long current_spikes_n = static_cast< unsigned long >( B_.n_spikes_.get_value( lag ) );
    if ( current_spikes_n > 0 )
    {
      // create a new SpikeEvent, set its multiplicity and send it
      SpikeEvent se;
      se.set_multiplicity( current_spikes_n );
      kernel::manager< EventDeliveryManager >.send( *this, se, lag );

      // set the spike times, respecting the multiplicity
      set_spiketime( Time::step( t + 1 ), 0.0, current_spikes_n );
      set_last_event_time( t );
    }
    else if ( flush_event_is_due( t ) )
    {
      SpikeEvent se;
      se.set_flush_event_flag( true );
      kernel::manager< EventDeliveryManager >.send( *this, se, lag );
      set_last_event_time( t );
    }

    clear_expired_correction_entries_stdp_ax_delay_( lag );
  }
}

void
parrot_neuron::get_status( Dictionary& d ) const
{
  ArchivingNode::get_status( d );
  FlushEventMechanism::get_status( d );
}

void
parrot_neuron::set_status( const Dictionary& d )
{
  ArchivingNode::set_status( d );
  FlushEventMechanism::set_status( d, this );
}

void
parrot_neuron::handle( SpikeEvent& e )
{
  // Repeat only spikes incoming on port 0, port 1 will be ignored
  if ( 0 == e.get_rport() )
  {
    B_.n_spikes_.add_value( e.get_rel_delivery_steps( kernel::manager< SimulationManager >.get_slice_origin() ),
      static_cast< double >( e.get_multiplicity() ) );
  }
}

void
parrot_neuron::handle( WeightCorrectionEvent& )
{
  // Weights of incoming connections are ignored by the parrot neuron, so correcting a weight has no effect on
  // the spikes it repeats.
}

}  // namespace nest
