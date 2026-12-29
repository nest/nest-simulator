/*
 *  sp_manager.h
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

#ifndef SP_MANAGER_H
#define SP_MANAGER_H

// C++ includes:
#include <map>
#include <memory>
#include <vector>

// Includes from libnestutil:
#include "manager_interface.h"

// Includes from nestkernel:
#include "growth_curve_factory.h"
#include "mask.h"
#include "nest_time.h"
#include "nest_types.h"
#include "node_collection.h"
#include "parameter.h"


namespace nest
{
class Node;

class SPBuilder;

class AbstractLayer;

/**
 * The SPManager class is in charge of managing the dynamic creation and
 * deletion of synapses in the simulation when structural plasticity is enabled.
 *
 * Otherwise it behaves as the normal ConnectionManager.
 * @param
 */
class SPManager : public ManagerInterface
{

public:
  SPManager();
  ~SPManager() override;

  void initialize( const bool ) override;
  void finalize( const bool ) override;

  void get_status( Dictionary& ) override;

  /**
   * Set status of synaptic plasticity variables: synaptic update interval,
   * synapses and synaptic elements.
   *
   * @param d dictionary containing the values to be set
   */
  void set_status( const Dictionary& ) override;

  /**
   * Create a new Growth Curve object using the GrowthCurve Factory
   *
   * @param name which defines the type of NC to be created
   * @return a new Growth Curve object of the type indicated by name
   */
  GrowthCurve* new_growth_curve( std::string name );

  /**
   * Add a growth curve for MSP
   */
  template < typename GrowthCurve >
  void register_growth_curve( const std::string& name );

  /**
   * Disconnect two collections of nodes.
   *
   * The connection is established on the thread/process that owns the target node.
   *
   * Obtains the right connection builder and performs a synapse deletion
   * according to the specified connection specs.
   *
   * \param sources Node collection of the source Nodes.
   * \param targets Node collection of the target Nodes.
   * \param connectivity Params connectivity Dictionary
   * \param synapse Params synapse parameters Dictionary
   *  conn_spec disconnection specs. For now only all to all and one to one
   * rules are implemented.
   */
  void disconnect( NodeCollectionPTR sources,
    NodeCollectionPTR targets,
    const Dictionary& conn_spec,
    const std::vector< Dictionary >& syn_specs );

  /**
   * Disconnect two nodes.
   *
   * The source node is defined by its global ID.
   * The target node is defined by the node. The connection is
   * established on the thread/process that owns the target node.
   *
   * \param snode_id node ID of the sending Node.
   * \param target Pointer to target Node.
   * \param target_thread Thread that hosts the target node.
   * \param syn_id The synapse model to use.
   */
  void disconnect( const size_t snode_id, Node* target, size_t target_thread, const size_t syn_id );

  void update_structural_plasticity();
  void update_structural_plasticity( SPBuilder* );

  /**
   * Enable structural plasticity.
   *
   * @param spatial_kernel  Weights candidates by their positions; zero excludes. Null: uniform matching.
   * @param spatial_mask    Excludes candidates whose source-target displacement lies outside it.
   */
  void enable_structural_plasticity( ParameterPTR spatial_kernel, MaskPTR spatial_mask );

  /**
   * Disable structural plasticity
   */
  void disable_structural_plasticity();

  bool is_structural_plasticity_enabled() const;

  double get_structural_plasticity_update_interval() const;

  // Whether a spatial kernel or mask restricts the matching of vacant synaptic elements.
  bool uses_spatial_matching() const;

  /**
   * Returns the minimum delay of all SP builders.
   *
   * This influences the min_delay of the kernel, as the connections
   * are build during the simulation. Hence, the
   * ConnectionManager::min_delay() methods have to respect this delay
   * as well.
   */
  long builder_min_delay() const;

  /**
   * Returns the maximum delay of all SP builders.
   *
   * This influences the max_delay of the kernel, as the connections
   * are build during the simulation. Hence, the
   * ConnectionManager::max_delay() methods have to respect this delay
   * as well.
   */
  long builder_max_delay() const;

  // Creation of synapses
  bool create_synapses( std::vector< size_t >& pre_vacant_id,
    std::vector< int >& pre_vacant_n,
    std::vector< size_t >& post_vacant_id,
    std::vector< int >& post_vacant_n,
    SPBuilder* sp_conn_builder );
  // Deletion of synapses on the pre synaptic side
  void delete_synapses_from_pre( const std::vector< size_t >& pre_deleted_id,
    std::vector< int >& pre_deleted_n,
    const size_t synapse_model,
    const std::string& se_pre_name,
    const std::string& se_post_name );
  // Deletion of synapses on the postsynaptic side
  void delete_synapses_from_post( std::vector< size_t >& post_deleted_id,
    std::vector< int >& post_deleted_n,
    size_t synapse_model,
    std::string se_pre_name,
    std::string se_post_name );
  // Deletion of synapses
  void delete_synapse( size_t source, size_t target, long syn_id, std::string se_pre_name, std::string se_post_name );

  void get_synaptic_elements( std::string se_name,
    std::vector< size_t >& se_vacant_id,
    std::vector< int >& se_vacant_n,
    std::vector< size_t >& se_deleted_id,
    std::vector< int >& se_deleted_n );

  void serialize_id( std::vector< size_t >& id, std::vector< int >& n, std::vector< size_t >& res );

  /**
   * Match vacant pre- to post-synaptic elements using the configured spatial kernel and mask.
   *
   * Sequential weighted sampling without replacement, not a shuffle: each pre-synaptic element in
   * turn draws a partner from those remaining. Elements with no admissible candidate stay unmatched.
   *
   * @param pre_ids Pre-synaptic neuron IDs; emptied by this call.
   * @param post_ids Post-synaptic neuron IDs; matched entries are removed.
   * @param pre_ids_results Matched pre-synaptic IDs.
   * @param post_ids_results Matched post-synaptic IDs.
   * @param allow_autapses Whether a neuron may connect to itself.
   */
  void match_vacant_elements_spatially( std::vector< size_t >& pre_ids,
    std::vector< size_t >& post_ids,
    std::vector< size_t >& pre_ids_results,
    std::vector< size_t >& post_ids_results,
    bool allow_autapses );

  /**
   * Select a node ID at random, with probability proportional to its weight.
   *
   * @param ids Candidate node IDs.
   * @param weights Weight of each candidate in ids; non-negative, need not be normalised; at least one must be
   *                strictly positive.
   * @param rng Random number generator to draw from.
   * @return Selected node ID; never one with zero weight.
   */
  size_t roulette_wheel_selection( const std::vector< size_t >& ids, const std::vector< double >& weights, RngPtr rng );

private:
  //! Position of a spatially distributed node and the layer it belongs to.
  struct SpatialNode
  {
    std::vector< double > position;
    std::shared_ptr< AbstractLayer > layer;
  };

  /**
   * Collect the positions of all spatially distributed nodes from their layers.
   *
   * Exchanges positions between MPI ranks, so it must be called on all ranks.
   *
   * @return Position and layer of every spatially distributed node, by node ID.
   * @throws KernelException if there are no spatially distributed nodes.
   */
  std::map< size_t, SpatialNode > gather_spatial_nodes_() const;

  /**
   * Add the positions of the nodes of one D-dimensional layer to nodes.
   *
   * @param layer_nc Node collection of the layer.
   * @param layer The layer itself.
   * @param nodes Map to add the positions to.
   */
  template < int D >
  static void add_layer_positions_( NodeCollectionPTR layer_nc,
    const std::shared_ptr< AbstractLayer >& layer,
    std::map< size_t, SpatialNode >& nodes );

  /**
   * Return the position and layer of a node.
   *
   * @throws KernelException if the node is not spatially distributed.
   */
  const SpatialNode& get_spatial_node_( size_t node_id ) const;

  /**
   * Time interval for structural plasticity update (creation/deletion of
   * synapses).
   */
  double structural_plasticity_update_interval_;

  /**
   * Indicates whether the Structrual Plasticity functionality is On (True) of
   * Off (False).
   */
  bool structural_plasticity_enabled_;

  //! Optional spatial kernel weighting candidate partners; null means uniform matching.
  ParameterPTR spatial_kernel_;

  //! Optional spatial mask excluding candidate partners; null means no spatial restriction.
  MaskPTR spatial_mask_;

  //! Spatially distributed nodes by node ID; filled when a spatial kernel or mask is enabled.
  std::map< size_t, SpatialNode > spatial_nodes_;

  std::vector< SPBuilder* > sp_conn_builders_;

  /**
   * GrowthCurve factories, indexed by growthcurvedict_ elements.
   */
  std::vector< GenericGrowthCurveFactory* > growthcurve_factories_;

  Dictionary growthcurvedict_;  //!< Dictionary for growth rules.
};

inline GrowthCurve*
SPManager::new_growth_curve( std::string name )
{
  const long nc_id = growthcurvedict_.get< long >( name );
  return growthcurve_factories_.at( nc_id )->create();
}

inline bool
SPManager::is_structural_plasticity_enabled() const
{
  return structural_plasticity_enabled_;
}

inline double
SPManager::get_structural_plasticity_update_interval() const
{
  return structural_plasticity_update_interval_;
}

inline bool
SPManager::uses_spatial_matching() const
{
  return static_cast< bool >( spatial_kernel_ ) or static_cast< bool >( spatial_mask_ );
}

}  // namespace nest

#endif /* #ifndef SP_MANAGER_H */
