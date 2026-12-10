/*
 *  event_stream_injector.cpp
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

#include "event_stream_injector.h"

// Includes from nestkernel:
#include "event_delivery_manager.h"
#include "genericmodel_impl.h"
#include "kernel_manager.h"
#include "nest_impl.h"
#include "nest_names.h"

namespace nest
{

void
register_event_stream_injector( const std::string& name )
{
  register_node_model< event_stream_injector >( name );
}

event_stream_injector::event_stream_injector()
  : Node()
  , precise_times_( false )
  , events_emitted_( 0 )
{
}

event_stream_injector::event_stream_injector( const event_stream_injector& n )
  : Node( n )
  , precise_times_( n.precise_times_ )
  , events_emitted_( 0 )
{
}

void
event_stream_injector::get_status( Dictionary& d ) const
{
  d[ names::precise_times ] = precise_times_;
  d[ names::events_emitted ] = events_emitted_;
}

void
event_stream_injector::set_status( const Dictionary& d )
{
  d.update_value( names::precise_times, precise_times_ );
}

void
event_stream_injector::init_buffers_()
{
  pending_.clear();
}

void
event_stream_injector::pre_run_hook()
{
  if ( precise_times_ )
  {
    kernel::manager< EventDeliveryManager >.set_off_grid_communication( true );
  }
}

void
event_stream_injector::add_stream_spike( const long stamp, const double offset )
{
  // Events of the same step become one spike with multiplicity, which keeps dense streams cheap.
  if ( not pending_.empty() and pending_.back().stamp == stamp
    and ( not precise_times_ or pending_.back().offset == offset ) )
  {
    ++pending_.back().count;
    return;
  }
  pending_.push_back( { stamp, offset, 1 } );
}

void
event_stream_injector::update( Time const& origin, const long from, const long to )
{
  if ( pending_.empty() )
  {
    return;
  }

  const long first = origin.get_steps() + from;  // spikes must lie in (first, last]
  const long last = origin.get_steps() + to;

  size_t kept = 0;
  for ( const PendingSpike& spike : pending_ )
  {
    if ( spike.stamp > last )
    {
      pending_[ kept++ ] = spike;  // later step
      continue;
    }
    if ( spike.stamp <= first )
    {
      continue;  // too late; the backend never passes these on
    }

    SpikeEvent se;
    se.set_multiplicity( spike.count );
    if ( precise_times_ )
    {
      se.set_offset( spike.offset );
    }
    // send() adds one to the lag
    const long lag = spike.stamp - origin.get_steps() - 1;
    kernel::manager< EventDeliveryManager >.send( *this, se, lag );
    events_emitted_ += spike.count;
  }
  pending_.resize( kept );
}

}  // namespace nest
