/*
 *  infection_neuron.h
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

#ifndef INFECTION_NEURON_H
#define INFECTION_NEURON_H

// C++ includes:
#include <cassert>
#include <string>

// Includes from libnestutil:
#include "dict_util.h"

// Includes from nestkernel:
#include "archiving_node.h"
#include "event.h"
#include "event_delivery_manager_impl.h"
#include "exceptions.h"
#include "kernel_manager.h"
#include "nest_timeconverter.h"
#include "nest_types.h"
#include "random_generators.h"
#include "recordables_map.h"
#include "ring_buffer.h"
#include "universal_data_logger.h"

namespace nest
{

/**
 * States of an infection neuron.
 *
 * The numerical values are the values of the status entry and recordable S.
 */
enum class InfectionState
{
  SUSCEPTIBLE = 0,
  INFECTED = 1,
  RECOVERED = 2
};

/**
 * Base implementation for synchronously updated infection neurons.
 *
 * The update function supplies the model-specific transition probabilities,
 * status-dictionary entries, state transition, and event multiplicity. It must
 * provide the following interface:
 *
 *   void get( Dictionary& ) const;
 *   void set( const Dictionary&, Node* );
 *   InfectionState operator()( RngPtr, InfectionState old_state, double h ) const;
 *   size_t get_event_multiplicity( InfectionState new_state ) const;
 *   static constexpr InfectionState MAX_STATE;  // highest state of the model
 *
 * An event multiplicity of zero means that the state transition is silent.
 */
template < class UpdateFunction >
class infection_neuron : public ArchivingNode
{

public:
  infection_neuron();
  infection_neuron( const infection_neuron& );

  /**
   * Import sets of overloaded virtual functions.
   * @see Technical Issues / Virtual Functions: Overriding, Overloading, and
   * Hiding
   */
  using Node::handle;
  using Node::handles_test_event;
  using Node::receives_signal;
  using Node::sends_signal;

  size_t send_test_event( Node&, size_t, synindex, bool ) override;

  void handle( SpikeEvent& ) override;
  void handle( DataLoggingRequest& ) override;

  size_t handles_test_event( SpikeEvent&, size_t ) override;
  size_t handles_test_event( DataLoggingRequest&, size_t ) override;

  SignalType sends_signal() const override;
  SignalType receives_signal() const override;

  void get_status( Dictionary& ) const override;
  void set_status( const Dictionary& ) override;

  void calibrate_time( const TimeConverter& tc ) override;


private:
  void init_buffers_() override;
  void pre_run_hook() override;

  void update( Time const&, const long, const long ) override;

  // The next two classes need to be friends to access State_ and its members.
  friend class RecordablesMap< infection_neuron< UpdateFunction > >;
  friend class UniversalDataLogger< infection_neuron< UpdateFunction > >;

  // ----------------------------------------------------------------

  /**
   * Independent parameters shared by all infection models.
   */
  struct Parameters_
  {
    //! Inter-update interval in ms (acts like a membrane time constant).
    double tau_m_;

    Parameters_();  //!< Sets default parameter values

    void get( Dictionary& ) const;              //!< Store current values in dictionary
    void set( const Dictionary&, Node* node );  //!< Set values from dictionary
  };

  // ----------------------------------------------------------------

  /**
   * State variables shared by all infection models.
   */
  struct State_
  {
    InfectionState y_;  //!< infection state of the neuron
    double h_;          //!< number of infected presynaptic neurons

    State_();  //!< Default initialization

    void get( Dictionary&, const Parameters_& ) const;
    void set( const Dictionary&, Node* );
  };

  // ----------------------------------------------------------------

  /**
   * Buffers shared by all infection models.
   */
  struct Buffers_
  {
    Buffers_( infection_neuron& );
    Buffers_( const Buffers_&, infection_neuron& );

    /** buffers and sums up incoming spikes */
    RingBuffer spikes_;

    Time t_next_;  //!< time point of next update (the update clock, not part of the model)

    //! Sender and time stamp of the last incoming spike, used to recognise a
    //! multiplicity-2 event that arrives split into two unit-multiplicity events
    size_t last_in_node_id_;  //!< node ID of the last spike being received
    Time t_last_in_spike_;    //!< time point of last input spike seen

    //! Logger for all analog data
    UniversalDataLogger< infection_neuron > logger_;
  };

  // ----------------------------------------------------------------

  /**
   * Internal variables shared by all infection models.
   */
  struct Variables_
  {
    RngPtr rng_;        //!< random number generator of my own thread
    long tau_m_steps_;  //!< inter-update interval tau_m in simulation steps
  };

  // Access functions for UniversalDataLogger -------------------------------

  //! Read out the infection state of the neuron.
  double
  get_output_state_() const
  {
    return static_cast< double >( to_underlying( S_.y_ ) );
  }

  //! Read out the number of infected presynaptic neurons.
  double
  get_input_() const
  {
    return S_.h_;
  }

  // ----------------------------------------------------------------

  /**
   * Instances of private data structures for the different types
   * of data pertaining to the model.
   * @note The order of definitions is important for speed.
   * @{
   */
  Parameters_ P_;
  State_ S_;
  Variables_ V_;
  Buffers_ B_;

  UpdateFunction update_function_;
  /** @} */

  //! Mapping of recordable names to access functions
  static RecordablesMap< infection_neuron< UpdateFunction > > recordablesMap_;
};


template < class UpdateFunction >
inline size_t
infection_neuron< UpdateFunction >::send_test_event( Node& target, size_t receptor_type, synindex, bool )
{
  SpikeEvent e;
  e.set_sender( *this );

  return target.handles_test_event( e, receptor_type );
}

template < class UpdateFunction >
inline size_t
infection_neuron< UpdateFunction >::handles_test_event( SpikeEvent&, size_t receptor_type )
{
  if ( receptor_type != 0 )
  {
    throw UnknownReceptorType( receptor_type, get_name() );
  }
  return 0;
}

template < class UpdateFunction >
inline size_t
infection_neuron< UpdateFunction >::handles_test_event( DataLoggingRequest& dlr, size_t receptor_type )
{
  if ( receptor_type != 0 )
  {
    throw UnknownReceptorType( receptor_type, get_name() );
  }
  return B_.logger_.connect_logging_device( dlr, recordablesMap_ );
}


template < class UpdateFunction >
inline SignalType
infection_neuron< UpdateFunction >::sends_signal() const
{
  return BINARY;
}

template < class UpdateFunction >
inline SignalType
infection_neuron< UpdateFunction >::receives_signal() const
{
  return BINARY;
}


template < class UpdateFunction >
inline void
infection_neuron< UpdateFunction >::get_status( Dictionary& d ) const
{
  P_.get( d );
  S_.get( d, P_ );
  update_function_.get( d );
  ArchivingNode::get_status( d );
  d[ names::recordables ] = recordablesMap_.get_list();
}

template < class UpdateFunction >
inline void
infection_neuron< UpdateFunction >::set_status( const Dictionary& d )
{
  Parameters_ ptmp = P_;  // temporary copy in case of errors
  ptmp.set( d, this );    // throws if BadProperty
  State_ stmp = S_;       // temporary copy in case of errors
  stmp.set( d, this );    // throws if BadProperty
  UpdateFunction update_tmp = update_function_;
  update_tmp.set( d, this );  // throws if BadProperty

  // We now know that all temporary properties are internally consistent. Do
  // not write them back before the parent properties have also been checked.
  ArchivingNode::set_status( d );

  P_ = ptmp;
  S_ = stmp;
  update_function_ = update_tmp;
}

template < class UpdateFunction >
RecordablesMap< nest::infection_neuron< UpdateFunction > > nest::infection_neuron< UpdateFunction >::recordablesMap_;

/* ----------------------------------------------------------------
 * Default constructors defining default parameters and state
 * ---------------------------------------------------------------- */

template < class UpdateFunction >
infection_neuron< UpdateFunction >::Parameters_::Parameters_()
  : tau_m_( 10.0 )  // ms
{
}

template < class UpdateFunction >
infection_neuron< UpdateFunction >::State_::State_()
  : y_( InfectionState::SUSCEPTIBLE )
  , h_( 0.0 )
{
}

/* ----------------------------------------------------------------
 * Parameter and state extraction and manipulation functions
 * ---------------------------------------------------------------- */

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::Parameters_::get( Dictionary& d ) const
{
  d[ names::tau_m ] = tau_m_;
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::Parameters_::set( const Dictionary& d, Node* node )
{
  update_value_param( d, names::tau_m, tau_m_, node );
  if ( tau_m_ <= 0 )
  {
    throw BadProperty( "All time constants must be strictly positive." );
  }
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::State_::get( Dictionary& d, const Parameters_& ) const
{
  d[ names::h ] = h_;                                          // summed input
  d[ names::S ] = static_cast< long >( to_underlying( y_ ) );  // infection state
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::State_::set( const Dictionary& d, Node* node )
{
  update_value_param( d, names::h, h_, node );

  long y = static_cast< long >( to_underlying( y_ ) );
  if ( update_value_param( d, names::S, y, node ) )
  {
    const long max_state = to_underlying( UpdateFunction::MAX_STATE );
    if ( y < 0 or y > max_state )
    {
      throw BadProperty(
        "The infection state S must be an integer between 0 and " + std::to_string( max_state ) + "." );
    }
    y_ = static_cast< InfectionState >( y );
  }
}

template < class UpdateFunction >
infection_neuron< UpdateFunction >::Buffers_::Buffers_( infection_neuron& n )
  : t_next_( Time::neg_inf() )  // mark as not initialized
  , last_in_node_id_( 0 )
  , t_last_in_spike_( Time::neg_inf() )  // mark as not initialized
  , logger_( n )
{
}

template < class UpdateFunction >
infection_neuron< UpdateFunction >::Buffers_::Buffers_( const Buffers_&, infection_neuron& n )
  : t_next_( Time::neg_inf() )  // mark as not initialized
  , last_in_node_id_( 0 )
  , t_last_in_spike_( Time::neg_inf() )  // mark as not initialized
  , logger_( n )
{
}


/* ----------------------------------------------------------------
 * Default and copy constructor for node
 * ---------------------------------------------------------------- */

template < class UpdateFunction >
infection_neuron< UpdateFunction >::infection_neuron()
  : ArchivingNode()
  , P_()
  , S_()
  , B_( *this )
  , update_function_()
{
  recordablesMap_.create();
}

template < class UpdateFunction >
infection_neuron< UpdateFunction >::infection_neuron( const infection_neuron& n )
  : ArchivingNode( n )
  , P_( n.P_ )
  , S_( n.S_ )
  , B_( *this )
  , update_function_( n.update_function_ )
{
}

/* ----------------------------------------------------------------
 * Node initialization functions
 * ---------------------------------------------------------------- */

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::init_buffers_()
{
  B_.spikes_.clear();            // includes resize
  B_.t_next_ = Time::neg_inf();  // set to the first update time in pre_run_hook()
  B_.last_in_node_id_ = 0;
  B_.t_last_in_spike_ = Time::neg_inf();
  B_.logger_.reset();
  ArchivingNode::clear_history();
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::pre_run_hook()
{
  // Ensures initialization in case a multimeter is connected after Simulate.
  B_.logger_.init();
  V_.rng_ = get_vp_specific_rng( get_thread() );

  // Convert tau_m to simulation steps once per run instead of at every update.
  V_.tau_m_steps_ = Time( Time::ms( P_.tau_m_ ) ).get_steps();
  if ( V_.tau_m_steps_ < 1 )
  {
    throw BadProperty( "tau_m must be at least one simulation step." );
  }

  if ( B_.t_next_.is_neg_inf() )
  {
    B_.t_next_ = Time::step( V_.tau_m_steps_ );
  }
}


/* ----------------------------------------------------------------
 * Update and event-handling functions
 * ---------------------------------------------------------------- */

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::update( Time const& origin, const long from, const long to )
{
  for ( long lag = from; lag < to; ++lag )
  {
    // Incoming spike events contain the change in the number of infected
    // presynaptic neurons, so accumulate them into h.
    S_.h_ += B_.spikes_.get_value( lag );

    if ( Time::step( origin.get_steps() + lag ) > B_.t_next_ )
    {
      const InfectionState new_y = update_function_( V_.rng_, S_.y_, S_.h_ );

      if ( new_y != S_.y_ )
      {
        const size_t multiplicity = update_function_.get_event_multiplicity( new_y );

        if ( multiplicity > 0 )
        {
          SpikeEvent se;
          se.set_multiplicity( multiplicity );
          kernel().event_delivery_manager.send( *this, se, lag );

          // Multiplicity only conveys internal state information, so record
          // the spike time once regardless of multiplicity.
          set_spiketime( Time::step( origin.get_steps() + lag + 1 ) );
        }

        S_.y_ = new_y;
      }

      B_.t_next_ += Time::step( V_.tau_m_steps_ );
    }

    B_.logger_.record_data( origin.get_steps() + lag );
  }
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::handle( SpikeEvent& e )
{
  assert( e.get_delay_steps() > 0 );

  // A single spike signals a transition into the infected state. A doublet
  // signals a transition out of the infected state. When doublets are
  // delivered as two consecutive unit-multiplicity events, the first adds one
  // and the second subtracts two, giving the required net change of minus one.
  const long m = e.get_multiplicity();
  const size_t node_id = e.retrieve_sender_node_id_from_source_table();
  const Time& t_spike = e.get_stamp();

  if ( m == 1 )
  {
    if ( node_id == B_.last_in_node_id_ and t_spike == B_.t_last_in_spike_ )
    {
      B_.spikes_.add_value(
        e.get_rel_delivery_steps( kernel().simulation_manager.get_slice_origin() ), -2.0 * e.get_weight() );
    }
    else
    {
      B_.spikes_.add_value(
        e.get_rel_delivery_steps( kernel().simulation_manager.get_slice_origin() ), e.get_weight() );
    }
  }
  else if ( m == 2 )
  {
    B_.spikes_.add_value( e.get_rel_delivery_steps( kernel().simulation_manager.get_slice_origin() ), -e.get_weight() );
  }

  B_.last_in_node_id_ = node_id;
  B_.t_last_in_spike_ = t_spike;
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::handle( DataLoggingRequest& e )
{
  B_.logger_.handle( e );
}

template < class UpdateFunction >
void
infection_neuron< UpdateFunction >::calibrate_time( const TimeConverter& tc )
{
  B_.t_next_ = tc.from_old_tics( B_.t_next_.get_tics() );
  B_.t_last_in_spike_ = tc.from_old_tics( B_.t_last_in_spike_.get_tics() );
}

}  // namespace nest

#endif /* #ifndef INFECTION_NEURON_H */
