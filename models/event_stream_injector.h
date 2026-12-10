/*
 *  event_stream_injector.h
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

#ifndef EVENT_STREAM_INJECTOR_H
#define EVENT_STREAM_INJECTOR_H

// C++ includes:
#include <vector>

// Includes from nestkernel:
#include "event.h"
#include "event_stream_target.h"
#include "nest_types.h"
#include "node.h"

namespace nest
{

/* BeginUserDocs: device, generator, spike

Short description
+++++++++++++++++

Emit the events of one event-camera pixel as spikes

Description
+++++++++++

An ``event_stream_injector`` stands for one pixel and polarity of an event-based camera. It gets its
events from the ``event_stream`` stimulation backend while the simulation runs and emits each one as a
spike in the step that contains its time. Events of the same step (and, with ``precise_times``, the same
offset) are sent as one spike with multiplicity, so targets receive the summed weight and recorders
record every event; this keeps dense streams with millions of events per second affordable. Sent events
are discarded, so memory stays bounded in long live runs.

Like ``spike_train_injector``, it is a node with proxies: it exists once, on its virtual process,
not on every thread like a stimulation device. This keeps one node per pixel affordable and allows all
connection rules.

Create one population per polarity, one node per pixel in row-major order, and pass them to
``nest.EventStream``:

.. code-block:: python

    on = nest.Create("event_stream_injector", width * height)
    off = nest.Create("event_stream_injector", width * height)
    stream = nest.EventStream(width, height, on_nodes=on, off_nodes=off)

With ``precise_times``, spikes carry the event time as an offset within the step (see
:ref:`sim_precise_spike_times`); otherwise they are emitted at the end of the step.

Parameters
++++++++++

precise_times
    Send spikes with precise offsets within the step (default: false).

events_emitted
    Number of events emitted so far, counting each event of a merged spike (read only).

Sends
+++++

SpikeEvent

See also
++++++++

spike_train_injector, spike_generator

Examples using this model
+++++++++++++++++++++++++

.. listexamples:: event_stream_injector

EndUserDocs */

void register_event_stream_injector( const std::string& name );

class event_stream_injector : public Node, public EventStreamTarget
{
public:
  event_stream_injector();
  event_stream_injector( const event_stream_injector& );

  size_t send_test_event( Node&, size_t, synindex, bool ) override;
  void get_status( Dictionary& ) const override;
  void set_status( const Dictionary& ) override;

  bool
  is_off_grid() const override
  {
    return precise_times_;
  }

  void add_stream_spike( long stamp, double offset ) override;

private:
  void init_buffers_() override;
  void pre_run_hook() override;
  void update( Time const&, const long, const long ) override;

  struct PendingSpike
  {
    long stamp;
    double offset;
    long count;  //!< events merged into this spike (same step and offset)
  };

  bool precise_times_;
  std::vector< PendingSpike > pending_;  //!< received, not yet sent
  long events_emitted_;
};

inline size_t
event_stream_injector::send_test_event( Node& target, size_t receptor_type, synindex, bool )
{
  SpikeEvent e;
  e.set_sender( *this );
  return target.handles_test_event( e, receptor_type );
}

}  // namespace nest

#endif /* #ifndef EVENT_STREAM_INJECTOR_H */
