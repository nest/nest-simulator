/*
 *  stimulation_backend_event_stream.cpp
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

#include "stimulation_backend_event_stream.h"

// C++ includes:
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>

// Includes from libnestutil:
#include "compose.hpp"

// Includes from nestkernel:
#include "event_stream_target.h"
#include "exceptions.h"
#include "kernel_manager.h"
#include "logging.h"
#include "logging_manager.h"
#include "mpi_manager.h"
#include "nest_names.h"
#include "nest_time.h"
#include "node.h"
#include "node_manager.h"
#include "simulation_manager.h"
#include "vp_manager.h"

#ifdef HAVE_OPENEB
#include <metavision/sdk/base/events/event_cd.h>
#include <metavision/sdk/stream/camera.h>
#include <metavision/sdk/stream/file_config_hints.h>
#endif

namespace nest
{

#ifdef HAVE_OPENEB
/**
 * Pushes events from an OpenEB camera or recording into an EventStream.
 *
 * Callbacks run on OpenEB's threads. Recordings are read as fast as the simulation consumes them (the
 * callback blocks while the queue is full); cameras deliver in real time.
 */
class OpenEBSource
{
public:
  OpenEBSource( EventStream& stream, const std::string& file_path, const std::string& serial_number )
    : stream_( stream )
    , started_( false )
  {
    if ( not file_path.empty() )
    {
      camera_ = Metavision::Camera::from_file(
        file_path, Metavision::FileConfigHints().real_time_playback( false ).time_shift( false ) );
    }
    else if ( not serial_number.empty() )
    {
      camera_ = Metavision::Camera::from_serial( serial_number );
    }
    else
    {
      camera_ = Metavision::Camera::from_first_available();
    }

    camera_.cd().add_callback(
      [ this ]( const Metavision::EventCD* begin, const Metavision::EventCD* end )
      {
        const size_t n = end - begin;
        t_.resize( n );
        x_.resize( n );
        y_.resize( n );
        on_.resize( n );
        for ( size_t i = 0; i < n; ++i )
        {
          t_[ i ] = static_cast< uint64_t >( begin[ i ].t );
          x_[ i ] = begin[ i ].x;
          y_[ i ] = begin[ i ].y;
          on_[ i ] = begin[ i ].p > 0;
        }
        stream_.push( t_.data(), x_.data(), y_.data(), on_.data(), n, -1, /* block */ true );
      } );
    camera_.add_status_change_callback(
      [ this ]( const Metavision::CameraStatus& status )
      {
        if ( status == Metavision::CameraStatus::STOPPED )
        {
          stream_.close();
        }
      } );
    camera_.add_runtime_error_callback(
      [ this ]( const Metavision::CameraException& e )
      {
        LOG( VerbosityLevel::ERROR, "event_stream", String::compose( "OpenEB camera error: %1", e.what() ) );
        stream_.close();
      } );
  }

  ~OpenEBSource()
  {
    stop();
  }

  size_t
  width() const
  {
    return camera_.geometry().get_width();
  }

  size_t
  height() const
  {
    return camera_.geometry().get_height();
  }

  void
  start()
  {
    if ( not started_ )
    {
      started_ = true;
      camera_.start();
    }
  }

  void
  stop()
  {
    if ( started_ )
    {
      started_ = false;
      // Release a callback blocked on a full queue first; camera_.stop() joins OpenEB's threads.
      stream_.close();
      camera_.stop();
    }
  }

private:
  EventStream& stream_;
  Metavision::Camera camera_;
  bool started_;
  std::vector< uint64_t > t_;
  std::vector< uint16_t > x_;
  std::vector< uint16_t > y_;
  std::vector< uint8_t > on_;
};
#endif

/* ----------------------------------------------------------------
 * EventStream
 * ---------------------------------------------------------------- */

EventStream::EventStream( size_t id, const Dictionary& params )
  : id_( id )
  , width_( 0 )
  , height_( 0 )
  , binning_( 1 )
  , grid_width_( 0 )
  , grid_height_( 0 )
  , source_( "push" )
  , origin_( kernel::manager< SimulationManager >.get_time().get_ms() )
  , time_origin_( -1 )
  , timeout_( 10.0 )
  , max_queue_size_( 10000000 )
  , clock_tolerance_( 1000 )
  , queue_head_( 0 )
  , queue_sorted_( true )
  , clock_( -1 )
  , live_( false )
  , closed_( false )
  , events_pushed_( 0 )
  , events_late_( 0 )
  , events_delivered_( 0 )
  , events_dropped_( 0 )
{
  params.update_value( names::source, source_ );
  params.update_value( names::file_path, file_path_ );
  params.update_value( names::serial_number, serial_number_ );

  long tmp;
  if ( params.update_value( names::width, tmp ) )
  {
    width_ = tmp;
  }
  if ( params.update_value( names::height, tmp ) )
  {
    height_ = tmp;
  }
  if ( params.update_value( names::binning, tmp ) )
  {
    if ( tmp < 1 )
    {
      throw BadProperty( "binning must be at least 1." );
    }
    binning_ = tmp;
  }

  if ( source_ == "openeb" )
  {
#ifdef HAVE_OPENEB
    openeb_ = std::make_unique< OpenEBSource >( *this, file_path_, serial_number_ );
    if ( width_ == 0 and height_ == 0 )
    {
      width_ = openeb_->width();
      height_ = openeb_->height();
    }
    else if ( width_ != openeb_->width() or height_ != openeb_->height() )
    {
      throw BadProperty( String::compose( "Camera resolution is %1 x %2, but the stream was configured as %3 x %4.",
        openeb_->width(),
        openeb_->height(),
        width_,
        height_ ) );
    }
#else
    throw BadProperty( "source 'openeb' requires NEST built with -Dwith-openeb." );
#endif
  }
  else if ( source_ != "push" )
  {
    throw BadProperty( String::compose( "Unknown event stream source '%1'; use 'push' or 'openeb'.", source_ ) );
  }

  if ( width_ == 0 or height_ == 0 )
  {
    throw BadProperty( "Event streams require width > 0 and height > 0." );
  }
  grid_width_ = ( width_ + binning_ - 1 ) / binning_;
  grid_height_ = ( height_ + binning_ - 1 ) / binning_;

  if ( not params.known( names::on_nodes ) )
  {
    throw BadProperty( "Event streams require on_nodes, a NodeCollection with one node per pixel (block)." );
  }
  on_nodes_ = params.get< NodeCollectionPTR >( names::on_nodes );
  if ( params.known( names::off_nodes ) )
  {
    off_nodes_ = params.get< NodeCollectionPTR >( names::off_nodes );
  }
  for ( const auto& nc : { on_nodes_, off_nodes_ } )
  {
    if ( nc and nc->size() != grid_width_ * grid_height_ )
    {
      throw BadProperty( String::compose(
        "on_nodes and off_nodes must contain ceil(width / binning) * ceil(height / binning) = %1 nodes, got %2.",
        grid_width_ * grid_height_,
        nc->size() ) );
    }
  }

  set_status( params );
}

EventStream::~EventStream()
{
#ifdef HAVE_OPENEB
  openeb_.reset();
#endif
}

void
EventStream::set_status( const Dictionary& params )
{
  if ( params.known( names::live ) )
  {
    throw BadProperty( "live is read-only: sources inside NEST (OpenEB) make a stream live." );
  }
  std::lock_guard< std::mutex > lock( mtx_ );

  double origin = origin_;
  long time_origin = time_origin_;
  double timeout = timeout_;
  long max_queue_size = max_queue_size_;
  long clock_tolerance = clock_tolerance_;
  bool closed = false;
  params.update_value( names::origin, origin );
  params.update_value( names::time_origin, time_origin );
  if ( params.update_value( names::timeout, timeout ) and ( not std::isfinite( timeout ) or timeout <= 0 ) )
  {
    throw BadProperty( "timeout must be finite and positive." );
  }
  if ( params.update_value( names::max_queue_size, max_queue_size ) and max_queue_size < 1 )
  {
    throw BadProperty( "max_queue_size must be positive." );
  }
  if ( params.update_value( names::clock_tolerance, clock_tolerance ) and clock_tolerance < 0 )
  {
    throw BadProperty( "clock_tolerance must be non-negative." );
  }
  params.update_value( names::closed, closed );

  origin_ = origin;
  time_origin_ = time_origin;
  timeout_ = timeout;
  max_queue_size_ = max_queue_size;
  clock_tolerance_ = clock_tolerance;
  closed_ = closed_ or closed;
  cv_.notify_all();
}

void
EventStream::get_status( Dictionary& d ) const
{
  std::lock_guard< std::mutex > lock( mtx_ );

  d[ names::stream_id ] = static_cast< long >( id_ );
  d[ names::source ] = source_;
  d[ names::width ] = static_cast< long >( width_ );
  d[ names::height ] = static_cast< long >( height_ );
  d[ names::binning ] = static_cast< long >( binning_ );
  d[ names::on_nodes ] = on_nodes_;
  if ( off_nodes_ )
  {
    d[ names::off_nodes ] = off_nodes_;
  }
  d[ names::origin ] = origin_;
  d[ names::time_origin ] = static_cast< long >( time_origin_ );
  d[ names::timeout ] = timeout_;
  d[ names::max_queue_size ] = static_cast< long >( max_queue_size_ );
  d[ names::clock_tolerance ] = static_cast< long >( clock_tolerance_ );
  d[ names::stream_clock ] = static_cast< long >( clock_ );
  d[ names::live ] = live_;
  d[ names::closed ] = closed_;
  d[ names::events_pushed ] = static_cast< long >( events_pushed_ );
  d[ names::events_late ] = static_cast< long >( events_late_ );
  d[ names::events_delivered ] = static_cast< long >( events_delivered_ );
  d[ names::events_dropped ] = static_cast< long >( events_dropped_ );
  d[ names::n_events ] = static_cast< long >( queue_.size() - queue_head_ );
  if ( not file_path_.empty() )
  {
    d[ names::file_path ] = file_path_;
  }
  if ( not serial_number_.empty() )
  {
    d[ names::serial_number ] = serial_number_;
  }
}

void
EventStream::push( const uint64_t* t,
  const uint16_t* x,
  const uint16_t* y,
  const uint8_t* on,
  size_t n,
  int64_t clock,
  bool block )
{
  for ( size_t i = 0; i < n; ++i )
  {
    if ( x[ i ] >= width_ or y[ i ] >= height_ )
    {
      throw BadProperty( String::compose(
        "Event at pixel (%1, %2) lies outside the stream's %3 x %4 pixels.", x[ i ], y[ i ], width_, height_ ) );
    }
  }

  std::unique_lock< std::mutex > lock( mtx_ );
  const auto has_space = [ this ] { return closed_ or queue_.size() - queue_head_ < max_queue_size_; };
  if ( block )
  {
    cv_.wait( lock, has_space );
  }
  else if ( not cv_.wait_for( lock, std::chrono::duration< double >( timeout_ ), has_space ) )
  {
    throw KernelException( String::compose(
      "Event stream %1 stayed full (max_queue_size = %2) for %3 s: the simulation does not consume events "
      "fast enough, or is not running.",
      id_,
      max_queue_size_,
      timeout_ ) );
  }
  if ( closed_ )
  {
    events_dropped_ += n;
    return;
  }

  uint64_t latest = 0;
  uint64_t earliest = std::numeric_limits< uint64_t >::max();
  for ( size_t i = 0; i < n; ++i )
  {
    const uint32_t pixel = ( y[ i ] / binning_ ) * grid_width_ + x[ i ] / binning_;
    if ( queue_sorted_ and queue_.size() > queue_head_ and t[ i ] < queue_.back().t )
    {
      queue_sorted_ = false;
    }
    queue_.push_back( { t[ i ], static_cast< uint32_t >( 2 * pixel + ( on[ i ] != 0 ) ) } );
    latest = std::max( latest, t[ i ] );
    earliest = std::min( earliest, t[ i ] );
  }
  events_pushed_ += n;

  if ( time_origin_ < 0 and ( n > 0 or clock >= 0 ) )
  {
    time_origin_ = n > 0 ? static_cast< int64_t >( earliest ) : clock;
  }
  if ( clock >= 0 )
  {
    clock_ = std::max( clock_, clock );
  }
  else if ( n > 0 )
  {
    clock_ = std::max( clock_, static_cast< int64_t >( latest ) - clock_tolerance_ );
  }
  cv_.notify_all();
}

void
EventStream::close()
{
  std::lock_guard< std::mutex > lock( mtx_ );
  closed_ = true;
  cv_.notify_all();
}

void
EventStream::start()
{
#ifdef HAVE_OPENEB
  if ( openeb_ )
  {
    {
      std::lock_guard< std::mutex > lock( mtx_ );
      live_ = true;
    }
    openeb_->start();
  }
#endif
}

void
EventStream::build_targets()
{
  const size_t n_pixels = grid_width_ * grid_height_;
  targets_.assign( 2 * n_pixels, nullptr );
  target_threads_.assign( 2 * n_pixels, 0 );

  // key 2 * p: OFF node of pixel p, 2 * p + 1: ON node
  for ( const auto& [ nc, polarity ] : { std::make_pair( off_nodes_, 0 ), std::make_pair( on_nodes_, 1 ) } )
  {
    if ( not nc )
    {
      continue;
    }
    for ( size_t pixel = 0; pixel < n_pixels; ++pixel )
    {
      const size_t node_id = ( *nc )[ pixel ];
      if ( not kernel::manager< NodeManager >.is_local_node_id( node_id ) )
      {
        continue;
      }
      const size_t thread =
        kernel::manager< VPManager >.vp_to_thread( kernel::manager< VPManager >.node_id_to_vp( node_id ) );
      Node* node = kernel::manager< NodeManager >.get_node_or_proxy( node_id, thread );
      auto* target = dynamic_cast< EventStreamTarget* >( node );
      if ( not target )
      {
        throw BadProperty(
          String::compose( "Node %1 (model %2) cannot receive stream events; use event_stream_injector nodes.",
            node_id,
            node->get_name() ) );
      }
      targets_[ 2 * pixel + polarity ] = target;
      target_threads_[ 2 * pixel + polarity ] = thread;
    }
  }
}

double
EventStream::to_sim_ms_( uint64_t t_us ) const
{
  return origin_ + 1e-3 * ( static_cast< double >( t_us ) - static_cast< double >( time_origin_ ) );
}

void
EventStream::take_due( long from_step, long to_step, std::vector< uint64_t >& out )
{
  std::unique_lock< std::mutex > lock( mtx_ );

  const double h = Time::get_resolution().get_ms();
  const double end_ms = to_step * h;

  if ( live_ and not closed_ )
  {
    // Wait until no more events for this step can arrive. Future events have t >= clock, so the clock
    // must be strictly past the end of the step.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration< double >( timeout_ );
    const bool ready = cv_.wait_until( lock,
      deadline,
      [ this, end_ms ] { return closed_ or ( time_origin_ >= 0 and clock_ >= 0 and to_sim_ms_( clock_ ) > end_ms ); } );
    if ( not ready )
    {
      throw KernelException( String::compose(
        "Event stream %1 received no camera data up to %2 ms within %3 s. Is the camera producer running?",
        id_,
        end_ms,
        timeout_ ) );
    }
  }

  if ( time_origin_ < 0 or queue_head_ == queue_.size() )
  {
    return;
  }

  // Keep the queue sorted so that each step only scans the due prefix.
  if ( not queue_sorted_ )
  {
    std::stable_sort(
      queue_.begin() + queue_head_, queue_.end(), []( const Event& lhs, const Event& rhs ) { return lhs.t < rhs.t; } );
    queue_sorted_ = true;
  }

  // An event exactly at the origin belongs to the step ending there, which is over. Emit it in the
  // first step instead, like spike_generator with shift_now_spikes.
  const long origin_step = std::lround( origin_ / h );

  for ( ; queue_head_ < queue_.size(); ++queue_head_ )
  {
    const Event& ev = queue_[ queue_head_ ];
    double t_ms = to_sim_ms_( ev.t );
    // step k covers ((k - 1) h, k h]
    long stamp = static_cast< long >( std::ceil( t_ms / h - 1e-9 ) );
    if ( stamp == origin_step and ev.t >= static_cast< uint64_t >( time_origin_ ) )
    {
      stamp = origin_step + 1;
      t_ms = stamp * h;
    }
    if ( stamp > to_step )
    {
      break;
    }
    if ( stamp <= from_step )
    {
      ++events_late_;
    }
    else
    {
      const double offset = std::max( 0.0, stamp * h - t_ms );
      uint64_t offset_bits;
      std::memcpy( &offset_bits, &offset, sizeof( offset ) );
      out.push_back( ev.key );
      out.push_back( static_cast< uint64_t >( stamp ) );
      out.push_back( offset_bits );
    }
  }
  // Compact the queue once most of it has been handed out.
  if ( queue_head_ == queue_.size() )
  {
    queue_.clear();
    queue_head_ = 0;
  }
  else if ( queue_head_ > 4096 and queue_head_ > queue_.size() / 2 )
  {
    queue_.erase( queue_.begin(), queue_.begin() + queue_head_ );
    queue_head_ = 0;
  }
  // wake producers blocked on a full queue
  cv_.notify_all();
}

EventStreamTarget*
EventStream::get_target( uint64_t key, size_t& thread ) const
{
  if ( key >= targets_.size() )
  {
    return nullptr;
  }
  thread = target_threads_[ key ];
  return targets_[ key ];
}

void
EventStream::count_delivered( size_t n )
{
  std::lock_guard< std::mutex > lock( mtx_ );
  events_delivered_ += n;
}

/* ----------------------------------------------------------------
 * StimulationBackendEventStream
 * ---------------------------------------------------------------- */

StimulationBackendEventStream::StimulationBackendEventStream() = default;

StimulationBackendEventStream::~StimulationBackendEventStream() noexcept = default;

void
StimulationBackendEventStream::initialize()
{
}

void
StimulationBackendEventStream::finalize()
{
  std::lock_guard< std::mutex > lock( streams_mtx_ );
  streams_.clear();
  due_.clear();
}

size_t
StimulationBackendEventStream::create_stream( const Dictionary& params )
{
  std::lock_guard< std::mutex > lock( streams_mtx_ );
  streams_.push_back( std::make_unique< EventStream >( streams_.size(), params ) );
  return streams_.size() - 1;
}

EventStream&
StimulationBackendEventStream::get_stream( size_t id )
{
  std::lock_guard< std::mutex > lock( streams_mtx_ );
  if ( id >= streams_.size() )
  {
    throw BadProperty( String::compose( "Event stream %1 does not exist.", id ) );
  }
  return *streams_[ id ];
}

void
StimulationBackendEventStream::prepare()
{
  error_.clear();
  for ( auto& stream : streams_ )
  {
    stream->build_targets();
  }
}

void
StimulationBackendEventStream::cleanup()
{
}

void
StimulationBackendEventStream::pre_run_hook()
{
  for ( auto& stream : streams_ )
  {
    stream->start();
  }
}

void
StimulationBackendEventStream::post_run_hook()
{
}

bool
StimulationBackendEventStream::has_streams() const
{
  std::lock_guard< std::mutex > lock( streams_mtx_ );
  return not streams_.empty();
}

bool
StimulationBackendEventStream::uses_step_hook() const
{
  return has_streams();
}

void
StimulationBackendEventStream::collect_due_events_()
{
  const long from_step =
    kernel::manager< SimulationManager >.get_clock().get_steps() + kernel::manager< SimulationManager >.get_from_step();
  const long to_step =
    kernel::manager< SimulationManager >.get_clock().get_steps() + kernel::manager< SimulationManager >.get_to_step();

  // Three words per event: (stream id << 32 | key), stamp, offset bits. A failing process sends an
  // error marker instead, so all processes throw together rather than deadlock later.
  constexpr uint64_t error_marker = std::numeric_limits< uint64_t >::max();
  std::vector< uint64_t > local;
  std::vector< uint64_t > stream_events;
  std::string local_error;
  for ( auto& stream : streams_ )
  {
    stream_events.clear();
    try
    {
      stream->take_due( from_step, to_step, stream_events );
    }
    catch ( std::exception& e )
    {
      local_error = e.what();
      local.insert( local.end(), { error_marker, 0, 0 } );
      break;
    }
    for ( size_t i = 0; i < stream_events.size(); i += 3 )
    {
      local.push_back( ( static_cast< uint64_t >( stream->get_id() ) << 32 ) | stream_events[ i ] );
      local.push_back( stream_events[ i + 1 ] );
      local.push_back( stream_events[ i + 2 ] );
    }
  }

  std::vector< uint64_t > global;
  if ( kernel::manager< MPIManager >.get_num_processes() > 1 )
  {
    std::vector< unsigned long > send( local.begin(), local.end() );
    std::vector< unsigned long > recv;
    std::vector< int > displacements;
    kernel::manager< MPIManager >.communicate( send, recv, displacements );
    global.assign( recv.begin(), recv.end() );
  }
  else
  {
    global.swap( local );
  }

  due_.resize( kernel::manager< VPManager >.get_num_threads() );
  for ( auto& thread_due : due_ )
  {
    thread_due.clear();
  }
  for ( size_t i = 0; i < global.size(); i += 3 )
  {
    if ( global[ i ] == error_marker )
    {
      throw KernelException(
        local_error.empty() ? std::string( "An event stream failed on another MPI process." ) : local_error );
    }
  }

  std::vector< size_t > delivered( streams_.size(), 0 );
  for ( size_t i = 0; i < global.size(); i += 3 )
  {
    const size_t stream_id = global[ i ] >> 32;
    const uint64_t key = global[ i ] & 0xffffffffULL;
    size_t thread = 0;
    EventStreamTarget* target = streams_.at( stream_id )->get_target( key, thread );
    if ( target )
    {
      double offset;
      std::memcpy( &offset, &global[ i + 2 ], sizeof( offset ) );
      due_[ thread ].push_back( { target, static_cast< long >( global[ i + 1 ] ), offset } );
      ++delivered[ stream_id ];
    }
  }
  for ( size_t s = 0; s < streams_.size(); ++s )
  {
    streams_[ s ]->count_delivered( delivered[ s ] );
  }
}

void
StimulationBackendEventStream::pre_step_hook( const size_t tid )
{
#pragma omp master
  {
    try
    {
      collect_due_events_();
    }
    catch ( std::exception& e )
    {
      error_ = e.what();
      for ( auto& thread_due : due_ )
      {
        thread_due.clear();
      }
    }
  }
#pragma omp barrier

  if ( not error_.empty() )
  {
    throw KernelException( error_ );
  }

  if ( tid < due_.size() )
  {
    for ( const DueSpike& spike : due_[ tid ] )
    {
      spike.target->add_stream_spike( spike.stamp, spike.offset );
    }
  }
}

}  // namespace nest
