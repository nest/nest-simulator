/*
 *  layer.cpp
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

#include "layer.h"

// Includes from nestkernel:
#include "exceptions.h"
#include "kernel_manager.h"
#include "nest_names.h"
#include "node_collection.h"
#include "parameter.h"


// Includes from spatial:
#include "connection_creator_impl.h"
#include "free_layer.h"
#include "grid_layer.h"
#include "layer_impl.h"
#include "mask_impl.h"
#include "spatial.h"

namespace nest
{

NodeCollectionMetadataPTR AbstractLayer::cached_ntree_md_ = NodeCollectionMetadataPTR( nullptr );
NodeCollectionMetadataPTR AbstractLayer::cached_vector_md_ = NodeCollectionMetadataPTR( nullptr );

AbstractLayer::~AbstractLayer()
{
}

NodeCollectionPTR
AbstractLayer::create_layer( const Dictionary& layer_dict )
{
  size_t length = 0;
  AbstractLayer* layer_local = nullptr;

  auto element_name = layer_dict.get< std::string >( names::elements );
  auto element_id = kernel().model_manager.get_node_model_id( element_name );

  if ( layer_dict.known( names::positions ) )
  {
    if ( layer_dict.known( names::shape ) )
    {
      throw BadProperty( "Cannot specify both positions and shape." );
    }
    int num_dimensions = 0;

    const auto positions = layer_dict.at( names::positions );
    if ( std::holds_alternative< std::vector< std::vector< double > > >( positions ) )
    {
      const auto pos = layer_dict.get< std::vector< std::vector< double > > >( names::positions );
      length = pos.size();
      num_dimensions = pos[ 0 ].size();

      if ( length > 1 and ( num_dimensions == 2 or num_dimensions == 3 ) and not layer_dict.known( names::extent )
        and layer_dict.known( names::edge_wrap ) and layer_dict.get< bool >( names::edge_wrap )
        and std::all_of( pos.begin(), pos.end(), [ num_dimensions ]( const auto& point ) {
          return point.size() == static_cast< size_t >( num_dimensions );
        } ) )
      {
        for ( size_t dim = 0; dim < pos.front().size(); ++dim )
        {
          if ( std::all_of( pos.begin(), pos.end(), [ &pos, dim ]( const auto& point ) {
            return point[ dim ] == pos.front()[ dim ];
          } ) )
          {
            throw BadProperty( "A wrapped spatial extent must be positive in every dimension. Specify a positive extent." );
          }
        }
      }
    }
    else if ( std::holds_alternative< std::shared_ptr< Parameter > >( positions ) )
    {
      auto pd = layer_dict.get< ParameterPTR >( names::positions );
      auto pos = dynamic_cast< DimensionParameter* >( pd.get() );
      // To avoid nasty segfaults, we check that the parameter is indeed a DimensionParameter.
      if ( not std::is_same< std::remove_reference< decltype( *pos ) >::type, DimensionParameter >::value )
      {
        throw KernelException( "When 'positions' is a Parameter, it must be a DimensionParameter." );
      }
      length = layer_dict.get< long >( names::n );
      num_dimensions = pos->get_num_dimensions();
    }
    else
    {
      throw KernelException( "'positions' must be an array or a DimensionParameter." );
    }

    if ( length == 0 )
    {
      throw BadProperty( "Empty positions array." );
    }

    if ( num_dimensions == 2 )
    {
      layer_local = new FreeLayer< 2 >();
    }
    else if ( num_dimensions == 3 )
    {
      layer_local = new FreeLayer< 3 >();
    }
    else
    {
      throw BadProperty( "Positions must have 2 or 3 coordinates." );
    }
  }
  else if ( layer_dict.known( names::shape ) )
  {
    std::vector< long > shape = layer_dict.get< std::vector< long > >( names::shape );

    if ( not std::all_of( shape.begin(), shape.end(), []( long x ) { return x > 0; } ) )
    {
      throw BadProperty( "All shape entries must be positive." );
    }

    int num_dimensions = shape.size();
    length = std::accumulate( std::begin( shape ), std::end( shape ), 1, std::multiplies< long >() );

    if ( num_dimensions == 2 )
    {
      layer_local = new GridLayer< 2 >();
    }
    else if ( num_dimensions == 3 )
    {
      layer_local = new GridLayer< 3 >();
    }
    else
    {
      throw BadProperty( "Shape must be of length 2 or 3." );
    }
  }
  else
  {
    throw BadProperty( "Unknown layer type." );
  }

  assert( layer_local );
  std::shared_ptr< AbstractLayer > layer_safe( layer_local );
  NodeCollectionMetadataPTR layer_meta( new LayerMetadata( layer_safe ) );

  // We have at least one element, create a NodeCollection for it
  NodeCollectionPTR node_collection = kernel().node_manager.add_node( element_id, length );

  node_collection->set_metadata( layer_meta );

  get_layer( node_collection )->node_collection_ = node_collection;

  layer_meta->set_first_node_id( node_collection->operator[]( 0 ) );

  layer_local->set_status( layer_dict );

  return node_collection;
}

NodeCollectionMetadataPTR
AbstractLayer::get_metadata() const
{
  return node_collection_->get_metadata();
}

}  // namespace nest
