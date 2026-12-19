/*
 *  connection_manager.h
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

#ifndef CONNECTION_MANAGER_H
#define CONNECTION_MANAGER_H

// C++ includes:
#include <string>

// Includes from libnestutil:
#include "config.h"
#include "manager_interface.h"
#include "stopwatch.h"

// Includes from nestkernel:
#include "axonal_delay_archiving_node.h"
#include "conn_builder.h"
#include "connection_id.h"
#include "connector_base.h"
#include "nest_time.h"
#include "nest_timeconverter.h"
#include "nest_types.h"
#include "node_collection.h"
#include "per_thread_bool_indicator.h"
#include "send_buffer_position.h"
#include "source_table.h"
#include "spike_data.h"
#include "target_table.h"
#include "target_table_devices.h"


namespace nest
{
class GenericBipartiteConnBuilderFactory;
class GenericThirdConnBuilderFactory;
class spikecounter;
class Node;
class Event;
class SecondaryEvent;
class DelayChecker;
class GrowthCurve;
class SpikeData;

class ConnectionManager : public ManagerInterface
{
  friend class SimulationManager;  // update_delay_extrema_
public:
  enum ConnectionType
  {
    CONNECT,
    CONNECT_FROM_DEVICE,
    CONNECT_TO_DEVICE,
    NO_CONNECTION
  };

  ConnectionManager();
  ~ConnectionManager() override;

  void initialize( const bool ) override;
  void finalize( const bool ) override;
  void set_status( const Dictionary& ) override;
  void get_status( Dictionary& ) override;

  bool valid_connection_rule( std::string );

  void compute_target_data_buffer_size();
#ifdef HAVE_MORPH
  //! Compute the size of the MPI buffer for the target data of the long path of morph.
  void compute_target_data_buffer_size_long_delay();
#endif
  void compute_compressed_secondary_recv_buffer_positions( const size_t tid );
  void collect_compressed_spike_data( const size_t tid );
  void clear_compressed_spike_data_map();

  /**
   * Add a connectivity rule, i.e. the respective ConnBuilderFactory.
   */
  template < typename ConnBuilder >
  void register_conn_builder( const std::string& name );

  /**
   * Add a connectivity rule, i.e. the respective ConnBuilderFactory.
   */
  template < typename ThirdConnBuilder >
  void register_third_conn_builder( const std::string& name );

  //! Obtain builder for bipartite connections
  BipartiteConnBuilder* get_conn_builder( const std::string& name,
    NodeCollectionPTR sources,
    NodeCollectionPTR targets,
    ThirdOutBuilder* third_out,
    const Dictionary& conn_spec,
    const std::vector< Dictionary >& syn_specs );

  //! Obtain builder for bipartite connections
  ThirdOutBuilder* get_third_conn_builder( const std::string& name,
    NodeCollectionPTR sources,
    NodeCollectionPTR targets,
    ThirdInBuilder* third_in,
    const Dictionary& conn_spec,
    const std::vector< Dictionary >& syn_specs );

  /**
   * Create connections.
   */
  void connect( NodeCollectionPTR sources,
    NodeCollectionPTR targets,
    const Dictionary& conn_spec,
    const std::vector< Dictionary >& syn_specs );

  /**
   * Connect two nodes.
   *
   * The source node is defined by its global ID.
   * The target node is defined by the node. The connection is
   * established on the thread/process that owns the target node.
   *
   * The parameters delay and weight have the default value numerics::nan.
   * numerics::nan is a special value, which describes double values that
   * are not a number. If delay or weight is omitted in a connect call,
   * numerics::nan indicates this and weight/delay are set only, if they are
   * valid.
   *
   * \param snode_id node ID of the sending Node.
   * \param target Pointer to target Node.
   * \param target_thread Thread that hosts the target node.
   * \param syn_id The synapse model to use.
   * \param params Parameter dictionary to configure the synapse.
   * \param delay Total delay of the connection (in ms).
   * \param dendritic_delay Dendritic delay of the connection (in ms).
   * \param axonal_delay Axonal delay of the connection (in ms).
   * \param weight Weight of the connection.
   * \param long_range Store the connection on the long path of morph; requires a build with morph.
   */
  void connect( const size_t snode_id,
    Node* target,
    size_t target_thread,
    const synindex syn_id,
    const Dictionary& params,
    const double delay = numerics::nan,
    const double dendritic_delay = numerics::nan,
    const double axonal_delay = numerics::nan,
    const double weight = numerics::nan,
    const bool long_range = false );

  /**
   * Connect two nodes.
   *
   * The source and target nodes are defined by their
   * global ID. The connection is established on the thread/process that owns
   * the target node.
   *
   * \param snode_id node ID of the sending Node.
   * \param target node ID of the target Node.
   * \param params Parameter dictionary to configure the synapse.
   * \param syn_id The synapse model to use.
   */
  bool connect( const size_t snode_id, const size_t target, const Dictionary& params, const synindex syn_id );

  void connect_arrays( const long* sources,
    const long* targets,
    const double* weights,
    const double* delays,
    const double* dendritic_delays,
    const double* axonal_delays,
    const std::vector< std::string >& p_keys,
    const double* p_values,
    size_t n,
    const std::string& syn_model );

  /**
   * @brief Connect nodes from SONATA specification.
   *
   * This function instantiates the `SonataConnector` class and calls the class member
   * function `connect`.
   *
   * @param graph_specs Specification dictionary, see PyNEST `SonataNetwork._create_graph_specs` for details.
   * @param hyberslab_size Size of the hyperslab to read in one read operation, applies to all HDF5 datasets.
   */
  void connect_sonata( const Dictionary& graph_specs, const long hyberslab_size );

  /**
   * @brief Create tripartite connections
   *
   * @note `synapse_specs` is dictionary `{"primary": <syn_spec>, "third_in": <syn_spec>, "third_out": <syn_spec>}`; all
   * keys are optional
   */
  void connect_tripartite( NodeCollectionPTR sources,
    NodeCollectionPTR targets,
    NodeCollectionPTR third,
    const Dictionary& connectivity,
    const Dictionary& third_connectivity,
    const std::map< std::string, std::vector< Dictionary > >& synapse_specs );

  /**
   * Find first non-disabled thread-local connection of given synapse type with given source and target node.
   *
   * @returns Local connection id (lcid) or `invalid_index`
   */
  size_t find_connection( const size_t tid, const synindex syn_id, const size_t snode_id, const size_t tnode_id );

#ifdef HAVE_MORPH
  /**
   * Find first non-disabled thread-local connection on the long path of morph.
   *
   * @returns Local connection id (lcid) in the long-path tables or `invalid_index`
   */
  size_t
  find_connection_long_delay( const size_t tid, const synindex syn_id, const size_t snode_id, const size_t tnode_id );
#endif

  /**
   * Disable the first enabled connection of given synapse type from snode_id to tnode_id on thread tid.
   *
   * The flag is_long_delay selects the tables of the long path of morph; it has no effect in builds without morph.
   */
  void disconnect( const size_t tid,
    const synindex syn_id,
    const size_t snode_id,
    const size_t tnode_id,
    const bool is_long_delay = false );

  /**
   * Check whether a connection between the given source and target
   * nodes can be established on the given thread with id tid.
   *
   * \returns The type of connection as ConnectionType if the connection should
   * be made, ConnectionType::NO_CONNECTION otherwise.
   */
  ConnectionType connection_required( Node*& source, Node*& target, size_t tid );

  /**
   * Return the status of a connection (aka conndatum GetStatus).
   *
   * The flag is_long_delay selects the tables of the long path of morph (see ConnectionID::is_long_delay()); it has
   * no effect in builds without morph.
   */
  Dictionary get_synapse_status( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const synindex syn_id,
    const size_t lcid,
    const bool is_long_delay = false ) const;

  /**
   * Set the status of a connection (aka conndatum SetStatus).
   *
   * The flag is_long_delay selects the tables of the long path of morph (see ConnectionID::is_long_delay()); it has
   * no effect in builds without morph.
   */
  void set_synapse_status( const size_t source_node_id,
    const size_t target_node_id,
    const size_t tid,
    const synindex syn_id,
    const size_t lcid,
    const Dictionary& dict,
    const bool is_long_delay = false );

  /**
   * Return connections between pairs of neurons.
   *
   * The params dictionary can have the following entries:
   * 'source' a token array with node IDs of source neurons.
   * 'target' a token array with node IDs of target neuron.
   * If either of these does not exist, all neuron are used for the respective
   * entry.
   * 'synapse_model' name of the synapse model, or all synapse models are
   * searched.
   * 'synapse_label' label (long) of the synapse, or all synapses are
   * searched.
   * The function then iterates all entries in source and collects the
   * connection IDs to all neurons in target.
   *
   * @returns Vector of deques, each containing connections from one thread. May have fewer entries than threads if some
   * threads have no connections.
   */
  std::vector< std::deque< ConnectionID > > get_connections( const Dictionary& params );

  void get_connections( std::vector< std::deque< ConnectionID > >& connectome,
    NodeCollectionPTR source,
    NodeCollectionPTR target,
    synindex syn_id,
    long synapse_label ) const;

  /**
   * Returns the number of connections in the network.
   */
  size_t get_num_connections() const;

  /**
   * Returns the number of connections of this synapse type.
   */
  size_t get_num_connections( const synindex syn_id ) const;

  void get_sources( const std::vector< size_t >& targets,
    const size_t syn_id,
    std::vector< std::vector< size_t > >& sources );

  void get_targets( const std::vector< size_t >& sources,
    const size_t syn_id,
    const std::string& post_synaptic_element,
    std::vector< std::vector< size_t > >& targets );

  const std::vector< Target >&
  get_remote_targets_of_local_node( const size_t tid, const size_t lid, const bool is_long_delay = false ) const;

  size_t get_target_node_id( const size_t tid, const synindex syn_id, const size_t lcid ) const;

  bool get_device_connected( size_t tid, size_t lcid ) const;
  /**
   * Triggered by volume transmitter in update.
   *
   * Triggeres updates for all connectors of dopamine synapses that
   * are registered with the volume transmitter with node_id vt_node_id.
   */
  void
  trigger_update_weight( const long vt_node_id, const std::vector< spikecounter >& dopa_spikes, const double t_trig );

  /**
   * Return minimal connection delay, which is precomputed by
   * update_delay_extrema_().
   */
  long get_min_delay() const;

  /**
   * Return maximal connection delay, which is precomputed by
   * update_delay_extrema_().
   */
  long get_max_delay() const;

#ifdef HAVE_MORPH
  /**
   * Return the threshold delay of morph in steps.
   *
   * Connections created with the conn_spec property long_range must have a delay of at least this value. The value
   * delay_max means that morph is not active.
   */
  long get_threshold_delay() const;

  //! Return true if morph is active, that is, if the threshold delay is set.
  bool is_morph_active() const;

  /**
   * Check the configuration of morph before a simulation.
   *
   * Throws if the threshold delay is not a multiple of the minimal delay or too large for the lag field of SpikeData,
   * or if long_range connections changed between Simulate calls while spikes of the long path are in flight.
   */
  void check_morph_configuration() const;

  //! Record that the tables of the long path reflect its connections (see check_morph_configuration()).
  void unset_long_delay_connections_have_changed();
#endif

  bool get_user_set_delay_extrema() const;

  void send( const size_t tid,
    const synindex syn_id,
    const size_t lcid,
    const std::vector< ConnectorModel* >& cm,
    Event& e,
    const bool is_long_delay = false );

  /**
   * On occurrence of a post-synaptic spike, correct the weight update of a previous pre-synaptic spike which was
   * processed before the current post-synaptic spike, but had to be processed after it, if it was known at this point
   * in time. The new weight of the synapse is recorded in the correction entry.
   *
   * @param tid The thread storing the synapse.
   * @param entry Correction entry of the pre-synaptic spike which needs a correction. It identifies the synapse
   * (synapse type and local connection index) and holds the data required for the correction.
   * @param t_spike_critical_interval_end End of the critical interval of the pre-synaptic spike which needs a
   * correction.
   * @param t_post_spike Time of the current post-synaptic spike.
   */
  void correct_weight_stdp_ax_delay( size_t tid,
    CorrectionEntrySTDPAxDelay& entry,
    const Time& t_spike_critical_interval_end,
    double t_post_spike );

  /**
   * Send event e to all device targets of source source_node_id
   */
  void send_to_devices( const size_t tid, const size_t source_node_id, Event& e );
  void send_to_devices( const size_t tid, const size_t source_node_id, SecondaryEvent& e );

  /**
   * Send event e to all targets of source device ldid (local device id)
   */
  void send_from_device( const size_t tid, const size_t ldid, Event& e );

  /**
   * Resize the structures for the Connector objects if necessary.
   *
   * This function should be called after number of threads, min_delay,
   * max_delay, and time representation have been changed in the scheduler.
   * The TimeConverter is used to convert times from the old to the new
   * representation. It is also forwarding the calibration request to all
   * ConnectorModel objects.
   */
  void calibrate( const TimeConverter& );

  //! Returns the delay checker for the current thread.
  DelayChecker& get_delay_checker();

  //! Removes processed entries from source table
  void clean_source_table( const size_t tid, const bool is_long_delay = false );

  //! Clears all entries in source table
  void clear_source_table( const size_t tid, const bool is_long_delay = false );

  //! Returns true if source table is kept after building network
  bool get_keep_source_table() const;

  //! Returns true if source table was cleared
  bool is_source_table_cleared( const bool is_long_delay = false ) const;

  void prepare_target_table( const size_t tid, const bool is_long_delay = false );

  void resize_target_table_devices_to_number_of_neurons();

  void resize_target_table_devices_to_number_of_synapse_types();

  bool get_next_target_data( const size_t tid,
    const size_t rank_start,
    const size_t rank_end,
    size_t& target_rank,
    TargetData& next_target_data,
    const bool is_long_delay = false );

  bool fill_target_buffer( const size_t tid,
    const size_t rank_start,
    const size_t rank_end,
    std::vector< TargetData >& send_buffer_target_data,
    TargetSendBufferPosition& send_buffer_position,
    const bool is_long_delay = false );

  void reject_last_target_data( const size_t tid, const bool is_long_delay = false );

  void save_source_table_entry_point( const size_t tid, const bool is_long_delay = false );

  void reset_source_table_entry_point( const size_t tid, const bool is_long_delay = false );

  void restore_source_table_entry_point( const size_t tid, const bool is_long_delay = false );

  void add_target( const size_t tid, const size_t target_rank, const TargetData& target_data );
#ifdef HAVE_MORPH
  //! Add a target to the target table of the long path of morph; see add_target().
  void add_target_long_delay( const size_t tid, const size_t target_rank, const TargetData& target_data );
#endif

  /**
   * Returns whether spikes should be compressed.
   *
   * Implies that connections will be sorted by source.
   */
  bool use_compressed_spikes() const;

  //! Returns the current version of the connection tables.
  size_t get_connection_table_version() const;

  //! Increments the version of the connection tables to invalidate existing SynapseCollections.
  void increment_connection_table_version();

  /**
   * Sorts connections in the presynaptic infrastructure by increasing
   * source node ID.
   */
  void sort_connections( const size_t tid );

  /**
   * Returns true if connection information needs to be communicated. False otherwise.
   */
  bool connections_have_changed() const;

  /**
   * Sets flag indicating whether connection information needs to be communicated to true.
   */
  void set_connections_have_changed();

  /**
   * Sets flag indicating whether connection information needs to be communicated to false.
   */
  void unset_connections_have_changed();

  bool have_predominant_axonal_delays() const;

  void register_predominant_axonal_delay( const size_t tid );

  /**
   * Deletes TargetTable and resets processed flags of SourceTable.
   *
   * This function must be called if connections are created after connections have been communicated previously. It
   * basically restores the connection infrastructure to a state where all information only exists on the postsynaptic
   * side.
   */
  void restructure_connection_tables( const size_t tid );

  void set_source_has_more_targets( const size_t tid,
    const synindex syn_id,
    const size_t lcid,
    const bool more_targets,
    const bool is_long_delay = false );

  void no_targets_to_process( const size_t tid, const bool is_long_delay = false );

  const std::vector< size_t >&
  get_secondary_send_buffer_positions( const size_t tid, const size_t lid, const synindex syn_id ) const;

  /**
   * Returns read position in MPI receive buffer for secondary connections.
   */
  size_t get_secondary_recv_buffer_position( const size_t tid, const synindex syn_id, const size_t lcid ) const;

  bool deliver_secondary_events( const size_t tid,
    const bool called_from_wfr_update,
    std::vector< unsigned int >& recv_buffer );

  void compress_secondary_send_buffer_pos( const size_t tid );

  void resize_connections();

  void sync_has_primary_connections();

  void check_secondary_connections_exist();

  bool has_primary_connections() const;

  bool secondary_connections_exist() const;

  /**
   * Return the node ID of the source of a connection.
   *
   * The flag is_long_delay selects the source table of the long path of morph; it has no effect in builds without
   * morph.
   */
  size_t
  get_source_node_id( const size_t tid, const synindex syn_id, const size_t lcid, const bool is_long_delay = false );

  double get_stdp_eps() const;

  void set_stdp_eps( const double stdp_eps );

  // public stop watch for benchmarking purposes
  // start and stop in high-level connect functions in nestmodule.cpp and nest.cpp
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > sw_construction_connect;

  const std::vector< SpikeData >&
  get_compressed_spike_data( const synindex syn_id, const size_t idx, const bool is_long_delay = false );

  //! Set iteration_state_ entries for all threads to beginning of compressed_spike_data_map_.
  void initialize_iteration_state();

private:
  size_t get_num_target_data( const size_t tid, const bool is_long_delay = false ) const;

  size_t get_num_connections_( const size_t tid, const synindex syn_id ) const;

  //! See get_connections()
  void get_connections_( const size_t tid,
    std::deque< ConnectionID >& conns_in_thread,
    NodeCollectionPTR source,
    NodeCollectionPTR target,
    synindex syn_id,
    long synapse_label ) const;
  void get_connections_to_targets_( const size_t tid,
    std::deque< ConnectionID >& conns_in_thread,
    NodeCollectionPTR source,
    NodeCollectionPTR target,
    synindex syn_id,
    long synapse_label ) const;
  void get_connections_from_sources_( const size_t tid,
    std::deque< ConnectionID >& conns_in_thread,
    NodeCollectionPTR source,
    NodeCollectionPTR target,
    synindex syn_id,
    long synapse_label ) const;

#ifdef HAVE_MORPH
  /**
   * Collect connections on the long path of morph, optionally filtered by source and target.
   *
   * The ConnectionID objects are marked as long-path connections.
   */
  void get_connections_long_delay_( const size_t tid,
    std::deque< ConnectionID >& conns_in_thread,
    NodeCollectionPTR source,
    NodeCollectionPTR target,
    synindex syn_id,
    long synapse_label ) const;
#endif

  void get_source_node_ids_( const size_t tid,
    const synindex syn_id,
    const size_t tnode_id,
    std::vector< size_t >& sources );

  /**
   * Removes disabled connections (of structural plasticity)
   */
  void remove_disabled_connections_( const size_t tid );

  /**
   * Update delay extrema to current values.
   *
   * @param communicate_anew Recompute and communicate the extrema even if they have been communicated since the
   *                         last change of connections.
   * @note This entails MPI communication.
   */
  void update_delay_extrema_( const bool communicate_anew = false );

  /**
   * This method queries and finds the minimum delay
   * of all local connections
   */
  const Time get_min_delay_time_() const;

  /**
   * This method queries and finds the maximum delay
   * of all local connections
   */
  const Time get_max_delay_time_() const;

  /**
   * Deletes all connections.
   */
  void delete_connections_();

#ifdef HAVE_MORPH
  /**
   * Check a new connection on the long path of morph.
   *
   * Throws if the connection does not transmit spikes, if its delay is split into a dendritic and an axonal part, or
   * if its delay is smaller than the threshold delay.
   */
  void check_long_range_connection_( const ConnectorModel& conn_model,
    const bool is_primary,
    const Dictionary& params,
    const double delay,
    const double dendritic_delay,
    const double axonal_delay ) const;

  //! Throw if the delay (in ms) is smaller than the threshold delay.
  void check_long_range_delay_( const double delay ) const;

  /**
   * Record that a long_range connection was created or removed.
   *
   * Only a change after the simulation started matters (see check_morph_configuration()); before, the threads do
   * not write the shared flag for every connection.
   */
  void set_long_delay_connections_have_changed_();

  /**
   * Check a new connection on the short path.
   *
   * If morph is active, throws if the source is outside the local group of processes of this process.
   */
  void check_short_range_connection_( const size_t s_node_id ) const;
#endif

  /**
   * connect_ is used to establish a connection between a sender and
   * receiving node which both have proxies.
   *
   * The parameters delay and weight have the default value numerics::nan.
   * numerics::nan is a special value, which describes double values that
   * are not a number. If delay or weight is omitted in an connect call,
   * numerics::nan indicates this and weight/delay are set only, if they are
   * valid.
   *
   * \param source A reference to the sending Node.
   * \param target A reference to the receiving Node.
   * \param s_node_id The node ID of the sending Node.
   * \param tid The thread of the target node.
   * \param syn_id The synapse model to use.
   * \param params The parameters for the connection.
   * \param delay Total delay of the connection (in ms).
   * \param dendritic_delay Dendritic delay of the connection (in ms).
   * \param axonal_delay Axonal delay of the connection (in ms).
   * \param weight The weight of the connection (optional).
   */
  void connect_( Node& source,
    Node& target,
    const size_t s_node_id,
    const size_t tid,
    const synindex syn_id,
    const Dictionary& params,
    const double delay = numerics::nan,
    const double dendritic_delay = numerics::nan,
    const double axonal_delay = numerics::nan,
    const double weight = numerics::nan,
    const bool long_range = false );

  /**
   * connect_to_device_ is used to establish a connection between a sender and
   * receiving node if the sender has proxies, and the receiver does not.
   *
   * The parameters delay and weight have the default value NAN.
   * NAN is a special value in cmath, which describes double values that
   * are not a number. If delay or weight is omitted in an connect call,
   * NAN indicates this and weight/delay are set only, if they are valid.
   *
   * \param source A reference to the sending Node.
   * \param target A reference to the receiving Node.
   * \param s_node_id The node ID of the sending Node.
   * \param tid The thread of the target node.
   * \param syn_id The synapse model to use.
   * \param params The parameters for the connection.
   * \param delay The delay of the connection (optional).
   * \param weight The weight of the connection (optional).
   */
  void connect_to_device_( Node& source,
    Node& target,
    const size_t s_node_id,
    const size_t tid,
    const synindex syn_id,
    const Dictionary& params,
    const double delay = numerics::nan,
    const double weight = numerics::nan );

  /**
   * connect_from_device_ is used to establish a connection between a sender and
   * receiving node if the sender does not have proxies.
   *
   * The parameters delay and weight have the default value numerics::nan.
   * numerics::nan is a special value in C++, which describes double values that
   * are not a number. If delay or weight is omitted in an connect call,
   * numerics::nan indicates this and weight/delay are set only, if they are valid.
   *
   * \param source A reference to the sending Node.
   * \param target A reference to the receiving Node.
   * \param s_node_id The node ID of the sending Node.
   * \param tid The thread of the target node.
   * \param syn_id The synapse model to use.
   * \param params The parameters for the connection.
   * \param delay The delay of the connection (optional).
   * \param weight The weight of the connection (optional).
   */
  void connect_from_device_( Node& source,
    Node& target,
    const size_t tid,
    const synindex syn_id,
    const Dictionary& params,
    const double delay = numerics::nan,
    const double weight = numerics::nan );

  /**
   * Increases the connection count.
   */
  void increase_connection_count( const size_t tid, const synindex syn_id );

  /**
   * A structure to hold the Connector objects which in turn hold the
   * connection information. Corresponds to a three dimensional
   * structure: threads|synapses|connections
   */
  std::vector< std::vector< ConnectorBase* > > connections_;

#ifdef HAVE_MORPH
  //! Connections on the long path of morph; same structure as connections_
  std::vector< std::vector< ConnectorBase* > > connections_long_delay_;
#endif

  /**
   * A structure to hold the node IDs of presynaptic neurons during
   * postsynaptic connection creation, before the connection
   * information has been transferred to the presynaptic side.
   * Internally arranged in a 3d structure: threads|synapses|node IDs
   */
  SourceTable source_table_;

#ifdef HAVE_MORPH
  SourceTable source_table_long_delay_;  //!< sources of the connections on the long path of morph
#endif

  /**
   * A structure to hold "unpacked" spikes on the postsynaptic side if
   * spike compression is enabled. Internally arranged in a 3d
   * structure: synapses|sources|target_threads
   */
  std::vector< std::vector< std::vector< SpikeData > > > compressed_spike_data_;

#ifdef HAVE_MORPH
  //! compressed spike data of the long path of morph
  std::vector< std::vector< std::vector< SpikeData > > > compressed_spike_data_long_delay_;
#endif

  /**
   * Stores absolute position in receive buffer of secondary events.
   * structure: threads|synapses|position
   */
  std::vector< std::vector< std::vector< size_t > > > secondary_recv_buffer_pos_;

  std::map< size_t, size_t > buffer_pos_of_source_node_id_syn_id_;

  /**
   * A structure to hold the information about targets for each
   * neuron on the presynaptic side. Internally arranged in a 3d
   * structure: threads|localnodes|targets
   */
  TargetTable target_table_;

#ifdef HAVE_MORPH
  TargetTable target_table_long_delay_;  //!< targets of the connections on the long path of morph
#endif

  TargetTableDevices target_table_devices_;

  std::vector< DelayChecker > delay_checkers_;

  /**
   * A structure to count the number of synapses of a specific
   * type. Arranged in a 2d structure: threads|synapsetypes.
   */
  std::vector< std::vector< size_t > > num_connections_;

  Dictionary connruledict_;  //!< Dictionary for connection rules.

  //! ConnBuilder factories, indexed by connruledict_ elements.
  std::vector< GenericBipartiteConnBuilderFactory* > connbuilder_factories_;

  Dictionary thirdconnruledict_;  //!< Dictionary for third-factor connection rules.

  //! Third-factor ConnBuilder factories, indexed by thirdconnruledict_ elements.
  std::vector< GenericThirdConnBuilderFactory* > thirdconnbuilder_factories_;

  long min_delay_;  //!< Value of the smallest delay in the network.

  long max_delay_;  //!< Value of the largest delay in the network in steps.

#ifdef HAVE_MORPH
  long threshold_delay_;  //!< threshold delay of morph in steps; delay_max if morph is not active

  //! True if long_range connections were created or removed on this process after the simulation started, since
  //! the last update of the tables
  bool long_delay_connections_have_changed_;
#endif

  //! Whether to keep source table after connection setup is complete.
  bool keep_source_table_;

  //! True if new connections have been created since startup or last call to
  //! simulate.
  bool connections_have_changed_;

  //! True if any connection has a predominantly axonal delay, i.e., an axonal delay at least as long as its dendritic
  //! delay.
  bool have_predominant_axonal_delays_;

  PerThreadBoolIndicator check_axonal_delays_;

  //! true if GetConnections has been called.
  bool get_connections_has_been_called_;

  /**
   * True once update_delay_extrema_() has communicated the extrema after the last change of connections.
   *
   * connections_have_changed_ stays true until the connection infrastructure is rebuilt in the next Simulate(). The
   * extrema are communicated by the first call after a change, GetKernelStatus() or Prepare(), and kept by later
   * calls, so that GetKernelStatus() on a subset of ranks does not enter a collective. Prepare() communicates anew,
   * to include delays changed by SetStatus() on synapses.
   */
  bool delay_extrema_communicated_;

  /**
   *  Whether to use spike compression; if a neuron has targets on
   *  multiple threads of a process, this switch makes sure that only
   *  a single packet is sent to the process instead of one packet per
   *  target thread; implies sort_connections_by_source_ = true; for
   *  more details see the discussion and sketch in
   *  https://github.com/nest/nest-simulator/pull/1338
   */
  bool use_compressed_spikes_;

  //! Monotonic version counter bumped whenever connection table indices may change or on kernel reset.
  size_t connection_table_version_;

  //! Whether primary connections (spikes) exist.
  bool has_primary_connections_;

  //! Check for primary connections (spikes) on each thread.
  PerThreadBoolIndicator check_primary_connections_;

  //! Whether secondary connections (e.g., gap junctions) exist.
  bool secondary_connections_exist_;

  //! Check for secondary connections (e.g., gap junctions) on each thread.
  PerThreadBoolIndicator check_secondary_connections_;

  //! Maximum distance between (double) spike times in STDP that is
  //! still considered 0. See issue #894
  double stdp_eps_;

  //! For each thread, store (syn_id, compressed_spike_data_map_::iterator) pair for next iteration while filling target
  //! buffers
  std::vector< std::pair< size_t, std::map< size_t, CSDMapEntry >::const_iterator > > iteration_state_;
#ifdef HAVE_MORPH
  //! iteration state of fill_target_buffer() for the long path of morph
  std::vector< std::pair< size_t, std::map< size_t, CSDMapEntry >::const_iterator > > iteration_state_long_delay_;
#endif

  /**
   * Number of weight corrections required for STDP synapses with predominant axonal delays during the whole
   * simulation, counted per thread.
   *
   * Corrections are triggered from inside the OpenMP parallel region, so a single shared counter would be a data
   * race and would undercount by a nondeterministic amount. One entry per thread, summed on read, in the same way
   * EventDeliveryManager keeps local_spike_counter_.
   */
  std::vector< size_t > num_corrections_;
};

inline bool
ConnectionManager::valid_connection_rule( std::string rule_name )
{
  return connruledict_.known( rule_name );
}

inline long
ConnectionManager::get_min_delay() const
{
  return min_delay_;
}

inline long
ConnectionManager::get_max_delay() const
{
  return max_delay_;
}

#ifdef HAVE_MORPH
inline long
ConnectionManager::get_threshold_delay() const
{
  return threshold_delay_;
}

inline bool
ConnectionManager::is_morph_active() const
{
  return threshold_delay_ < delay_max;
}

#endif

inline void
ConnectionManager::clean_source_table( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
  if ( not keep_source_table_ )
  {
#ifdef HAVE_MORPH
    if ( is_long_delay )
    {
      source_table_long_delay_.clean( tid );
    }
    else
#endif
    {
      source_table_.clean( tid );
    }
  }
}

inline void
ConnectionManager::clear_source_table( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
  if ( not keep_source_table_ )
  {
#ifdef HAVE_MORPH
    if ( is_long_delay )
    {
      source_table_long_delay_.clear( tid );
    }
    else
#endif
    {
      source_table_.clear( tid );
    }
  }
}

inline bool
ConnectionManager::get_keep_source_table() const
{
  return keep_source_table_;
}

inline bool
ConnectionManager::is_source_table_cleared( [[maybe_unused]] const bool is_long_delay ) const
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    return source_table_long_delay_.is_cleared();
  }
  else
#endif
  {
    return source_table_.is_cleared();
  }
}

inline void
ConnectionManager::resize_target_table_devices_to_number_of_neurons()
{
  target_table_devices_.resize_to_number_of_neurons();
}

inline void
ConnectionManager::resize_target_table_devices_to_number_of_synapse_types()
{
  target_table_devices_.resize_to_number_of_synapse_types();
}

inline void
ConnectionManager::reject_last_target_data( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    source_table_long_delay_.reject_last_target_data( tid );
  }
  else
#endif
  {
    source_table_.reject_last_target_data( tid );
  }
}

inline void
ConnectionManager::save_source_table_entry_point( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    source_table_long_delay_.save_entry_point( tid );
  }
  else
#endif
  {
    source_table_.save_entry_point( tid );
  }
}

inline void
ConnectionManager::no_targets_to_process( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    source_table_long_delay_.no_targets_to_process( tid );
  }
  else
#endif
  {
    source_table_.no_targets_to_process( tid );
  }
}

inline void
ConnectionManager::reset_source_table_entry_point( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    source_table_long_delay_.reset_entry_point( tid );
  }
  else
#endif
  {
    source_table_.reset_entry_point( tid );
  }
}

inline void
ConnectionManager::restore_source_table_entry_point( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    source_table_long_delay_.restore_entry_point( tid );
  }
  else
#endif
  {
    source_table_.restore_entry_point( tid );
  }
}

inline void
ConnectionManager::prepare_target_table( const size_t tid, [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    target_table_long_delay_.prepare( tid );
  }
  else
#endif
  {
    target_table_.prepare( tid );
  }
}

inline const std::vector< Target >&
ConnectionManager::get_remote_targets_of_local_node( const size_t tid,
  const size_t lid,
  [[maybe_unused]] const bool is_long_delay ) const
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    return target_table_long_delay_.get_targets( tid, lid );
  }
  else
#endif
  {
    return target_table_.get_targets( tid, lid );
  }
}

inline bool
ConnectionManager::connections_have_changed() const
{
  return connections_have_changed_;
}

inline bool
ConnectionManager::have_predominant_axonal_delays() const
{
  return have_predominant_axonal_delays_;
}

inline void
ConnectionManager::register_predominant_axonal_delay( const size_t tid )
{
  if ( check_axonal_delays_[ tid ].is_false() )
  {
#pragma omp atomic write
    have_predominant_axonal_delays_ = true;
    check_axonal_delays_.set_true( tid );
  }
}

inline void
ConnectionManager::add_target( const size_t tid, const size_t target_rank, const TargetData& target_data )
{
  target_table_.add_target( tid, target_rank, target_data );
}

#ifdef HAVE_MORPH
inline void
ConnectionManager::add_target_long_delay( const size_t tid, const size_t target_rank, const TargetData& target_data )
{
  target_table_long_delay_.add_target( tid, target_rank, target_data );
}
#endif

inline bool
ConnectionManager::get_next_target_data( const size_t tid,
  const size_t rank_start,
  const size_t rank_end,
  size_t& target_rank,
  TargetData& next_target_data,
  const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    return source_table_long_delay_.get_next_target_data(
      tid, rank_start, rank_end, target_rank, next_target_data, is_long_delay );
  }
  else
#endif
  {
    return source_table_.get_next_target_data(
      tid, rank_start, rank_end, target_rank, next_target_data, is_long_delay );
  }
}

inline const std::vector< size_t >&
ConnectionManager::get_secondary_send_buffer_positions( const size_t tid,
  const size_t lid,
  const synindex syn_id ) const
{
  return target_table_.get_secondary_send_buffer_positions( tid, lid, syn_id );
}

inline size_t
ConnectionManager::get_secondary_recv_buffer_position( const size_t tid,
  const synindex syn_id,
  const size_t lcid ) const
{
  return secondary_recv_buffer_pos_[ tid ][ syn_id ][ lcid ];
}

inline size_t
ConnectionManager::get_num_connections_( const size_t tid, const synindex syn_id ) const
{
  return connections_[ tid ][ syn_id ]->size();
}

inline size_t
ConnectionManager::get_source_node_id( const size_t tid,
  const synindex syn_index,
  const size_t lcid,
  [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    return source_table_long_delay_.get_node_id( tid, syn_index, lcid );
  }
#endif
  return source_table_.get_node_id( tid, syn_index, lcid );
}

inline bool
ConnectionManager::has_primary_connections() const
{
  return has_primary_connections_;
}

inline bool
ConnectionManager::secondary_connections_exist() const
{
  return secondary_connections_exist_;
}

inline bool
ConnectionManager::use_compressed_spikes() const
{
  return use_compressed_spikes_;
}

inline size_t
ConnectionManager::get_connection_table_version() const
{
  return connection_table_version_;
}

inline void
ConnectionManager::increment_connection_table_version()
{
  ++connection_table_version_;
}

inline double
ConnectionManager::get_stdp_eps() const
{
  return stdp_eps_;
}

inline size_t
ConnectionManager::get_target_node_id( const size_t tid, const synindex syn_id, const size_t lcid ) const
{
  return connections_[ tid ][ syn_id ]->get_target_node_id( tid, lcid );
}

inline bool
ConnectionManager::get_device_connected( const size_t tid, const size_t lcid ) const
{
  return target_table_devices_.is_device_connected( tid, lcid );
}

inline void
ConnectionManager::send( const size_t tid,
  const synindex syn_id,
  const size_t lcid,
  const std::vector< ConnectorModel* >& cm,
  Event& e,
  [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    connections_long_delay_[ tid ][ syn_id ]->send( tid, lcid, cm, e );
  }
  else
#endif
  {
    connections_[ tid ][ syn_id ]->send( tid, lcid, cm, e );
  }
}

inline void
ConnectionManager::correct_weight_stdp_ax_delay( const size_t tid,
  CorrectionEntrySTDPAxDelay& entry,
  const Time& t_spike_critical_interval_end,
  const double t_post_spike )
{
  ++num_corrections_[ tid ];
  connections_[ tid ][ entry.get_syn_id() ]->correct_weight_stdp_ax_delay(
    tid, entry, t_spike_critical_interval_end, t_post_spike );
}

inline void
ConnectionManager::restructure_connection_tables( const size_t tid )
{
  assert( not source_table_.is_cleared() );
  target_table_.clear( tid );
  source_table_.reset_processed_flags( tid );
#ifdef HAVE_MORPH
  assert( not source_table_long_delay_.is_cleared() );
  target_table_long_delay_.clear( tid );
  source_table_long_delay_.reset_processed_flags( tid );
#endif
}

inline void
ConnectionManager::set_source_has_more_targets( const size_t tid,
  const synindex syn_id,
  const size_t lcid,
  const bool more_targets,
  [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    connections_long_delay_[ tid ][ syn_id ]->set_source_has_more_targets( lcid, more_targets );
  }
  else
#endif
  {
    connections_[ tid ][ syn_id ]->set_source_has_more_targets( lcid, more_targets );
  }
}

inline const std::vector< SpikeData >&
ConnectionManager::get_compressed_spike_data( const synindex syn_id,
  const size_t idx,
  [[maybe_unused]] const bool is_long_delay )
{
#ifdef HAVE_MORPH
  if ( is_long_delay )
  {
    return compressed_spike_data_long_delay_[ syn_id ][ idx ];
  }
  else
#endif
  {
    return compressed_spike_data_[ syn_id ][ idx ];
  }
}

inline void
ConnectionManager::clear_compressed_spike_data_map()
{
  source_table_.clear_compressed_spike_data_map();
#ifdef HAVE_MORPH
  source_table_long_delay_.clear_compressed_spike_data_map();
#endif
}

}  // namespace nest

#endif /* CONNECTION_MANAGER_H */
