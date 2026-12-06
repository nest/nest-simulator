/*
 *  stimulation_backend_event_stream.h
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

#ifndef STIMULATION_BACKEND_EVENT_STREAM_H
#define STIMULATION_BACKEND_EVENT_STREAM_H

// Generated includes:
#include "config.h"

// C++ includes:
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Includes from libnestutil:
#include "dictionary.h"

// Includes from nestkernel:
#include "node_collection.h"
#include "stimulation_backend.h"

/* BeginUserDocs: stimulation backend

Short description
+++++++++++++++++

Stimulation backend `event_stream` - Feed event-camera input into a running simulation

Description
+++++++++++

The ``event_stream`` backend delivers the polarity events of an event-based camera to
``event_stream_injector`` nodes, one node per pixel and polarity. Events can be pushed while the
simulation runs. Before each update step, the backend passes the events of that step to their nodes.
A live stream makes the simulation wait until the camera clock has passed the end of the step, so the
simulation never runs ahead of the camera.

No camera SDK is required. Events come from

- ``source="push"``: Python, e.g. a camera read with
  `neuromorphic-drivers <https://github.com/neuromorphicsystems/neuromorphic-drivers>`_, a recording,
  or any NumPy source (see ``nest.EventStream``).
- ``source="openeb"``: a camera or recording that NEST reads itself through
  `OpenEB <https://github.com/prophesee-ai/openeb>`_. Requires NEST built with ``-Dwith-openeb``.

Pixel ``(x, y)`` (origin top left) maps to element ``y * width + x`` of ``on_nodes`` and ``off_nodes``,
independent of the number of processes and threads. With ``binning`` b > 1, each node gets the events
of a b x b pixel block and the collections hold ``ceil(width / b) * ceil(height / b)`` nodes. Camera
time ``t`` (us) maps to simulation time ``origin + (t - time_origin) / 1000`` ms.

With MPI, events can be pushed on any process and are gathered on all of them.

EndUserDocs */

namespace nest
{

class EventStreamTarget;

#ifdef HAVE_OPENEB
class OpenEBSource;
#endif

/**
 * One camera or recording mapped onto two node collections.
 *
 * Producers (Python threads, OpenEB callbacks) call push(); the master thread reads the stream in
 * StimulationBackendEventStream::pre_step_hook(). Shared state is guarded by mtx_.
 */
class EventStream
{
public:
  EventStream( size_t id, const Dictionary& params );
  ~EventStream();

  EventStream( const EventStream& ) = delete;
  EventStream& operator=( const EventStream& ) = delete;

  /**
   * Add events. Thread-safe.
   *
   * t is in us (camera clock); on is non-zero for ON events. No later push may contain events before
   * `clock`. If clock is negative, it follows the latest event time minus clock_tolerance, because
   * camera events are not strictly ordered. While max_queue_size events are queued, wait for space:
   * with `block` indefinitely (OpenEB), otherwise for up to timeout seconds, then throw. Events pushed
   * to a closed stream are dropped and counted.
   */
  void push( const uint64_t* t,
    const uint16_t* x,
    const uint16_t* y,
    const uint8_t* on,
    size_t n,
    int64_t clock,
    bool block = false );

  void set_status( const Dictionary& params );
  void get_status( Dictionary& d ) const;

  //! No more events will come, stop waiting for them. Thread-safe.
  void close();

  //! Map pixels to local target nodes; called in prepare().
  void build_targets();

  //! Start the OpenEB source, if any; called in pre_run_hook().
  void start();

  /**
   * Move events with stamps up to to_step into out as (key, stamp, offset bits) triples.
   *
   * Events at or before from_step are late and dropped. A live stream first waits until its clock has
   * passed the end of to_step. Master thread only.
   */
  void take_due( long from_step, long to_step, std::vector< uint64_t >& out );

  //! Target and owning thread for key = pixel * 2 + on; nullptr if the node is not local.
  EventStreamTarget* get_target( uint64_t key, size_t& thread ) const;

  void count_delivered( size_t n );

  size_t
  get_id() const
  {
    return id_;
  }

private:
  //! Simulation time (ms) of camera time t_us
  double to_sim_ms_( uint64_t t_us ) const;

  const size_t id_;
  size_t width_;
  size_t height_;
  size_t binning_;      //!< pixel block side length
  size_t grid_width_;   //!< ceil(width / binning)
  size_t grid_height_;  //!< ceil(height / binning)
  NodeCollectionPTR on_nodes_;
  NodeCollectionPTR off_nodes_;
  std::string source_;
  std::string file_path_;
  std::string serial_number_;
  double origin_;            //!< simulation time (ms) of time_origin_
  int64_t time_origin_;      //!< camera time (us) of origin_; < 0 until the first push
  double timeout_;           //!< seconds to wait for the camera
  size_t max_queue_size_;    //!< pushes wait while this many events are queued
  int64_t clock_tolerance_;  //!< us subtracted from clocks derived from event times

  struct Event
  {
    uint64_t t;
    uint32_t key;  //!< pixel * 2 + on
  };

  mutable std::mutex mtx_;
  std::condition_variable cv_;
  std::vector< Event > queue_;  //!< pending events start at queue_head_
  size_t queue_head_;
  bool queue_sorted_;  //!< sorted by time from queue_head_ on
  int64_t clock_;      //!< camera clock (us); < 0 before the first push
  bool live_;          //!< a producer on this process feeds the stream during the run
  bool closed_;
  size_t events_pushed_;
  size_t events_late_;
  size_t events_delivered_;
  size_t events_dropped_;  //!< pushed after close()

  //! Target node per key (nullptr if not local) and its thread
  std::vector< EventStreamTarget* > targets_;
  std::vector< size_t > target_threads_;

#ifdef HAVE_OPENEB
  std::unique_ptr< OpenEBSource > openeb_;
#endif
};

//! Feeds event streams into event_stream_injector nodes.
class StimulationBackendEventStream : public StimulationBackend
{
public:
  StimulationBackendEventStream();
  ~StimulationBackendEventStream() noexcept override;

  void initialize() override;
  void finalize() override;
  void prepare() override;
  void cleanup() override;
  void pre_run_hook() override;
  void post_run_hook() override;

  bool uses_step_hook() const override;
  void pre_step_hook( size_t tid ) override;

  //! Create a stream and return its id.
  size_t create_stream( const Dictionary& params );

  bool has_streams() const;

  //! Throws if the stream does not exist.
  EventStream& get_stream( size_t id );

private:
  //! Gather the events of the next update step from all processes. Master thread only.
  void collect_due_events_();

  std::vector< std::unique_ptr< EventStream > > streams_;
  mutable std::mutex streams_mtx_;  //!< guards streams_ against concurrent create/lookup

  struct DueSpike
  {
    EventStreamTarget* target;
    size_t thread;
    long stamp;
    double offset;
  };
  std::vector< DueSpike > due_;
  std::string error_;  //!< set on the master thread, rethrown on all threads
};

}  // namespace nest

#endif /* #ifndef STIMULATION_BACKEND_EVENT_STREAM_H */
