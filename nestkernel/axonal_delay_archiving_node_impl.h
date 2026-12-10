/*
 *  axonal_delay_archiving_node_impl.h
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

#ifndef AXONAL_DELAY_ARCHIVING_NODE_IMPL_H
#define AXONAL_DELAY_ARCHIVING_NODE_IMPL_H

#include "axonal_delay_archiving_node.h"

// Includes from nestkernel:
#include "connection_manager.h"
#include "kernel_manager.h"

namespace nest
{

/**
 * The flag of the connection manager is read first: it stays in cache, whereas the per-node flag lies on a cache
 * line that update() otherwise does not touch, so that reading it would cost a cache line per node and step.
 */
inline void
AxonalDelayArchivingNode::clear_expired_correction_entries_stdp_ax_delay_( const size_t lag )
{
  if ( kernel::manager< ConnectionManager >.have_predominant_axonal_delays() and has_predominant_stdp_ax_delay_ )
  {
    retire_correction_entries_stdp_ax_delay_( lag );
  }
}

}  // namespace nest

#endif /* AXONAL_DELAY_ARCHIVING_NODE_IMPL_H */
