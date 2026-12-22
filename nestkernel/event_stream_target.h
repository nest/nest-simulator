/*
 *  event_stream_target.h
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

#ifndef EVENT_STREAM_TARGET_H
#define EVENT_STREAM_TARGET_H

namespace nest
{

/**
 * Nodes that receive events from the event_stream backend.
 *
 * add_stream_spike() is called on the node's own thread before its update, so no locking is needed.
 */
class EventStreamTarget
{
public:
  virtual ~EventStreamTarget() = default;

  /**
   * Queue a spike in step `stamp`, i.e. in (stamp - 1, stamp] * h.
   *
   * @param offset ms before the end of the step, in [0, h)
   */
  virtual void add_stream_spike( long stamp, double offset ) = 0;
};

}  // namespace nest

#endif /* #ifndef EVENT_STREAM_TARGET_H */
