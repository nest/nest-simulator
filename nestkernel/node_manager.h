/*
 *  node_manager.h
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

#ifndef NODE_MANAGER_H
#define NODE_MANAGER_H

#include <assert.h>
#include <math.h>
// C++ includes:
#include <exception>
#include <iosfwd>
#include <vector>

// Includes from libnestutil:
#include "manager_interface.h"
#include "stopwatch_impl.h"
// Includes from nestkernel:
#include "conn_builder.h"
#include "dictionary.h"
#include "kernel_manager.h"
#include "nest_types.h"
#include "node.h"
#include "node_collection.h"
#include "sparse_node_array.h"
#include "stopwatch.h"
#include "vp_manager.h"


namespace nest
{

class AxonalDelayArchivingNode;
class Node;
class Model;

class NodeManager : public ManagerInterface
{
public:
  NodeManager();
  ~NodeManager() override;

  void initialize( const bool ) override;
  void finalize( const bool ) override;
  void set_status( const Dictionary& ) override;
  void get_status( Dictionary& ) override;

  /**
   * Get properties of a node.
   *
   * The specified node must exist.
   * @throws nest::UnknownNode       Target does not exist in the network.
   */
  Dictionary get_status( size_t );

  /**
   * Set properties of a Node.
   *
   * The specified node must exist.
   * @throws nest::UnknownNode Target does not exist in the network.
   * @throws nest::UnaccessedDictionaryEntry  Non-proxy target did not read dict
   *                                          entry.
   * @throws TypeMismatch   Array is not a flat & homogeneous array of integers.
   */
  void set_status( size_t, const Dictionary& );

  /**
   * Add a number of nodes to the network.
   *
   * This function creates n Node objects of Model m and adds them
   * to the Network at the current position.
   * @param m valid Model ID.
   * @param n Number of Nodes to be created. Defaults to 1 if not
   * specified.
   * @returns NodeCollection as lock pointer
   */
  NodeCollectionPTR add_node( size_t m, long n = 1 );

  /**
   * Get node ID's of all nodes with the given properties.
   *
   * Only node ID's of nodes matching the properties given in the dictionary
   * exactly will be returned. If the dictionary is empty, all nodes will be
   * returned. If the local_only bool is true, only node IDs of nodes simulated on
   * the local MPI process will be returned.
   *
   * @param dict parameter dictionary of selection properties
   * @param local_only bool indicating whether all nodes, or just mpi local nodes
   * should be returned.
   *
   * @returns NodeCollection as lock pointer
   */
  NodeCollectionPTR get_nodes( const Dictionary& dict, const bool local_only );

  /**
   * Return total number of network nodes.
   */
  size_t size() const;

  /**
   * Returns the maximal number of nodes per virtual process.
   */
  size_t get_max_num_local_nodes() const;

  /**
   * Returns the number of devices per thread.
   */
  size_t get_num_thread_local_devices( size_t t ) const;

  /**
   * Print network information.
   */
  void print( std::ostream& ) const;

  /**
   * Return true, if the given Node is on the local machine
   */
  bool is_local_node( Node* ) const;

  /**
   * Return true, if the given node ID is on the local machine
   */
  bool is_local_node_id( size_t node_id ) const;

  /**
   * Return pointer to the specified Node.
   *
   * The function expects that
   * the given node ID and thread are valid. If they are not, an assertion
   * will fail. In case the given Node does not exist on the given
   * thread, a proxy is returned instead.
   *
   * @param node_id index of the Node
   * @param tid local thread index of the Node
   *
   */
  Node* get_node_or_proxy( size_t node_id, size_t tid );

  /**
   * Return pointer of the specified Node.
   * @param i Index of the specified Node.
   */
  Node* get_node_or_proxy( size_t );

  /**
   * Return pointer of Node on the thread we are on.
   *
   * If the node has proxies, it returns the node on the first thread (used by
   * recorders).
   *
   * @params node_id Index of the Node.
   */
  Node* get_mpi_local_node_or_device_head( size_t );

  /**
   * Return a vector that contains the thread siblings.
   *
   * @param i Index of the specified Node.
   *
   * @throws nest::NoThreadSiblingsAvailable Node does not have thread siblings.
   *
   */
  std::vector< Node* > get_thread_siblings( size_t n ) const;

  /**
   * Rebuild per-thread vectors of local nodes and of local nodes needing WFR and set thread-local ID on nodes.
   *
   * @note This method must be called from a serial context before connection creation or simulation.
   */
  void update_thread_local_node_data();

  /**
   * Return true if thread-local data structures and thread-local node IDs are up to date.
   *
   * @note The decision is based on whether new nodes have been created since update_thread_local_node_data()
   * was run last.
   */
  bool thread_local_data_is_up_to_date() const;

  /**
   * Return node on thread t with given local node id.
   */
  Node* thread_lid_to_node( size_t t, targetindex thread_local_id ) const;

  /**
   * Get list of nodes on given thread.
   */
  const std::vector< Node* >& get_wfr_nodes_on_thread( size_t ) const;

  /**
   * Register a node for retirement of expired correction entries.
   * Called on the node's thread by AxonalDelayArchivingNode::pre_run_hook_() during prepare_nodes().
   */
  void register_axonal_delay_node( AxonalDelayArchivingNode& node );

  /**
   * Get all nodes registered for correction entry retirement on this thread, including frozen nodes.
   */
  const std::vector< AxonalDelayArchivingNode* >& get_axonal_delay_nodes_on_thread( size_t ) const;

  /**
   * Whether any thread registered a node during prepare_nodes().
   */
  bool has_axonal_delay_nodes() const;

  /**
   * Prepare nodes for simulation and register nodes in node_list.
   *
   * Calls prepare_node_() for each pertaining Node.
   * @see prepare_node_()
   */
  void prepare_nodes();

  /**
   * Get the number of nodes created by last prepare_nodes() call
   * @see prepare_nodes()
   * @return number of active nodes
   */
  size_t get_num_active_nodes();

  /**
   * Invoke post_run_cleanup() on all nodes.
   */
  void post_run_cleanup();

  /**
   * Invoke finalize() on all nodes.
   *
   * This function is called only if the thread data structures are properly set
   * up.
   */
  void finalize_nodes();

  /**
   * Returns whether any node uses waveform relaxation
   */
  bool wfr_is_used() const;

  /**
   * Checks whether waveform relaxation is used by any node
   */
  void check_wfr_use();

  /**
   * Return a reference to the thread-local nodes of thread t.
   */
  const SparseNodeArray& get_local_nodes( size_t ) const;

  bool have_nodes_changed() const;
  void set_have_nodes_changed( const bool changed );

  /**
   * @brief Map the node ID to its original primitive NodeCollection object.
   * @param node_id  The node ID
   * @return The primitive NodeCollection object containing the node ID that falls in [first, last)
   */
  NodeCollectionPTR node_id_to_node_collection( const size_t node_id ) const;

  /**
   * @brief Map the node to its original primitive NodeCollection object.
   * @param node  Node instance
   * @return The primitive NodeCollection object containing the node with node ID  falls in [first, last)
   */
  NodeCollectionPTR node_id_to_node_collection( Node* node ) const;

private:
  /**
   * Initialize the network data structures.
   *
   * init_() is used by the constructor and by reset().
   * @see reset()
   */
  void init_();
  void destruct_nodes_();

  /**
   * Helper function to set properties on single node.
   *
   * @param node to set properties for
   * @param dictionary containing properties
   * @param if true (default), access flags are called before
   *        each call so Node::set_status_()
   * @throws UnaccessedDictionaryEntry
   */
  void set_status_single_node_( Node&, const Dictionary&, bool clear_flags = true );

  /**
   * Initialized buffers, register in list of nodes to update/finalize.
   *
   * @see prepare_nodes_()
   */
  void prepare_node_( Node* );

  /**
   * Add normal neurons.
   *
   * Each neuron is added to exactly one virtual process. On all other
   * VPs, it is represented by a proxy.
   *
   * @param model Model of neuron to create.
   * @param min_node_id node ID of first neuron to create.
   * @param max_node_id node ID of last neuron to create (inclusive).
   */
  void add_neurons_( Model& model, size_t min_node_id, size_t max_node_id );

  /**
   * Add device nodes.
   *
   * For device nodes, a clone of the node is added to every virtual process.
   *
   * @param model Model of neuron to create.
   * @param min_node_id node ID of first neuron to create.
   * @param max_node_id node ID of last neuron to create (inclusive).
   */
  void add_devices_( Model& model, size_t min_node_id, size_t max_node_id );

  /**
   * Add MUSIC nodes.
   *
   * Nodes for MUSIC communication are added once per MPI process and are
   * always placed on thread 0.
   *
   * @param model Model of neuron to create.
   * @param min_node_id node ID of first neuron to create.
   * @param max_node_id node ID of last neuron to create (inclusive).
   */
  void add_music_nodes_( Model& model, size_t min_node_id, size_t max_node_id );

  /**
   * @brief Append the NodeCollection instance into the NodeManager::nodeCollection_container.
   * @param ncp  The NodeCollection instance.
   */
  void append_node_collection_( NodeCollectionPTR ncp );

  void clear_node_collection_container();

private:
  /**
   * The network as sparse array of local nodes. One entry per thread,
   * which contains only the thread-local nodes.
   */
  std::vector< SparseNodeArray > local_nodes_;

  std::vector< NodeCollectionPTR > node_collection_container_;  //!< a vector of the original/primitive NodeCollection

  std::vector< size_t >
    node_collection_last_;  //!< Store the ID of the last element in each NodeCollection instance.
                            //!<  Mainly, the node_collection_last_ must be the same size as node_collection_container,
                            //!< where each  element at position i in the nodeCollection_last_ is the last node ID
                            //!< stored in the node_collection_container_ at position i.

  std::vector< std::vector< Node* > > wfr_nodes_vec_;  //!< Nodelists for unfrozen nodes that
                                                       //!< use the waveform relaxation method
  bool wfr_is_used_;                                   //!< there is at least one node that uses
                                                       //!< waveform relaxation

  //! Nodes registered for correction entry retirement, grouped by thread.
  std::vector< std::vector< AxonalDelayArchivingNode* > > axonal_delay_nodes_vec_;
  bool has_axonal_delay_nodes_;  //!< whether any list in axonal_delay_nodes_vec_ is not empty

  size_t size_last_local_data_update_;  //! Network size when local node data was last updated
  size_t num_active_nodes_;             //!< number of nodes created by prepare_nodes

  std::vector< size_t > num_thread_local_devices_;  //!< stores number of thread local devices

  bool have_nodes_changed_;  //!< true if new nodes have been created
                             //!< since startup or last call to simulate

  //! Store exceptions raised in thread-parallel sections for later handling
  std::vector< std::exception_ptr > exceptions_raised_;

  // private stop watch for benchmarking purposes
  Stopwatch< StopwatchGranularity::Normal, StopwatchParallelism::MasterOnly > sw_construction_create_;
};


inline bool
NodeManager::thread_local_data_is_up_to_date() const
{
  // Our logic assumes that we never delete nodes from a network
  assert( size() >= size_last_local_data_update_ );

  return size() == size_last_local_data_update_;
}

inline bool
NodeManager::is_local_node( Node* n ) const
{
  return kernel::manager< VPManager >.is_local_vp( n->get_vp() );
}

inline bool
NodeManager::is_local_node_id( size_t node_id ) const
{
  const size_t vp = kernel::manager< VPManager >.node_id_to_vp( node_id );
  return kernel::manager< VPManager >.is_local_vp( vp );
}

inline size_t
NodeManager::get_max_num_local_nodes() const
{
  return static_cast< size_t >(
    ceil( static_cast< double >( size() ) / kernel::manager< VPManager >.get_num_virtual_processes() ) );
}

inline size_t
NodeManager::get_num_thread_local_devices( size_t t ) const
{
  return num_thread_local_devices_[ t ];
}

inline void
NodeManager::prepare_node_( Node* n )
{
  // Frozen nodes are initialized and calibrated, so that they
  // have ring buffers and can accept incoming spikes.
  n->init();
  n->pre_run_hook();
}

inline bool
NodeManager::have_nodes_changed() const
{
  return have_nodes_changed_;
}

inline const SparseNodeArray&
NodeManager::get_local_nodes( size_t t ) const
{
  return local_nodes_[ t ];
}

inline bool
NodeManager::wfr_is_used() const
{
  return wfr_is_used_;
}

inline const std::vector< Node* >&
NodeManager::get_wfr_nodes_on_thread( size_t t ) const
{
  return wfr_nodes_vec_.at( t );
}

inline const std::vector< AxonalDelayArchivingNode* >&
NodeManager::get_axonal_delay_nodes_on_thread( size_t t ) const
{
  return axonal_delay_nodes_vec_.at( t );
}

inline bool
NodeManager::has_axonal_delay_nodes() const
{
  return has_axonal_delay_nodes_;
}

inline Node*
NodeManager::thread_lid_to_node( size_t t, targetindex thread_local_id ) const
{
  return local_nodes_[ t ].get_node_by_index( thread_local_id );
}

inline size_t
NodeManager::size() const
{
  return local_nodes_[ 0 ].get_max_node_id();
}

inline size_t
NodeManager::get_num_active_nodes()
{
  return num_active_nodes_;
}

}  // namespace

#endif /* NODE_MANAGER_H */
