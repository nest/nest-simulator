/*
 *  kernel_status.h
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

#ifndef KERNEL_STATUS_H
#define KERNEL_STATUS_H

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dictionary.h"

namespace nest
{

enum class StatusAccess : uint8_t
{
  ReadOnly,
  ReadWrite,
  WriteOnly
};

enum class DelaySync : uint8_t
{
  None,
  Required
};

struct KernelSelfTag
{
};

inline constexpr KernelSelfTag kernel_self_tag {};

template < typename T >
any_type
to_any_type( T&& value )
{
  using DecayT = std::remove_cvref_t< T >;
  if constexpr ( std::is_same_v< DecayT, any_type > )
  {
    return std::forward< T >( value );
  }
  else if constexpr ( std::is_same_v< DecayT, bool > )
  {
    return any_type( value );
  }
  else if constexpr ( std::is_integral_v< DecayT > )
  {
    return any_type( static_cast< long >( value ) );
  }
  else if constexpr ( std::is_same_v< DecayT, std::string_view > )
  {
    return any_type( std::string( value ) );
  }
  else
  {
    return any_type( std::forward< T >( value ) );
  }
}

namespace detail
{

template < typename T >
struct MemberPointerTraits;

template < typename C, typename R >
struct MemberPointerTraits< R ( C::* )() const >
{
  using Owner = C;
  static constexpr bool is_method = true;
};

template < typename C, typename M >
struct MemberPointerTraits< M C::* >
{
  using Owner = C;
  static constexpr bool is_method = false;
};

template < typename KernelT, auto MgrPtr >
struct ManagerAdapter
{
  static consteval auto
  owner_identity()
  {
    if constexpr ( std::is_same_v< std::remove_cv_t< decltype( MgrPtr ) >, KernelSelfTag > )
    {
      return std::type_identity< KernelT > {};
    }
    else
    {
      return std::type_identity< std::remove_cvref_t< decltype( std::declval< const KernelT& >().*MgrPtr ) > > {};
    }
  }

  using Owner = typename decltype( owner_identity() )::type;

  static Owner&
  mutable_owner( KernelT& km )
  {
    if constexpr ( std::is_same_v< std::remove_cv_t< decltype( MgrPtr ) >, KernelSelfTag > )
    {
      return km;
    }
    else
    {
      return km.*MgrPtr;
    }
  }

  static const Owner&
  const_owner( const KernelT& km )
  {
    if constexpr ( std::is_same_v< std::remove_cv_t< decltype( MgrPtr ) >, KernelSelfTag > )
    {
      return km;
    }
    else
    {
      return km.*MgrPtr;
    }
  }
};

constexpr uint64_t
fnv1a_64( const std::string_view sv ) noexcept
{
  uint64_t h = 14695981039346656037ULL;
  for ( const unsigned char c : sv )
  {
    h ^= c;
    h *= 1099511628211ULL;
  }
  return h;
}

template < auto GetterPtr, typename Owner >
any_type
invoke_getter( const Owner& owner )
{
  if constexpr ( MemberPointerTraits< decltype( GetterPtr ) >::is_method )
  {
    return to_any_type( ( owner.*GetterPtr )() );
  }
  else
  {
    return to_any_type( owner.*GetterPtr );
  }
}

template < auto MemberPtr, typename Owner >
void
update_member_from_dict( Owner& owner, const Dictionary& dict, const std::string_view key )
{
  dict.update_value( key, owner.*MemberPtr );
}

template < auto SetterPtr, typename Owner >
void
invoke_custom_setter( Owner& owner, const Dictionary& dict, const std::string_view )
{
  ( owner.*SetterPtr )( dict );
}

}  // namespace detail

template < typename Owner >
struct ManagerStatusEntry
{
  std::string_view key {};
  any_type ( *getter )( const Owner& ) = nullptr;
  void ( *setter )( Owner&, const Dictionary&, std::string_view ) = nullptr;
  StatusAccess access = StatusAccess::ReadOnly;
  DelaySync delay_sync = DelaySync::None;
  bool shares_setter_with_prev = false;
};

template < auto GetterPtr >
consteval auto
status_entry( const std::string_view key, const DelaySync delay_sync = DelaySync::None )
{
  using Traits = detail::MemberPointerTraits< decltype( GetterPtr ) >;
  using Owner = typename Traits::Owner;
  return std::array< ManagerStatusEntry< Owner >, 1 > { ManagerStatusEntry< Owner > {
    key,
    &detail::invoke_getter< GetterPtr, Owner >,
    nullptr,
    StatusAccess::ReadOnly,
    delay_sync,
    false,
  } };
}

template < auto MemberPtr >
consteval auto
status_entry( const std::string_view key, const StatusAccess access, const DelaySync delay_sync = DelaySync::None )
{
  using Traits = detail::MemberPointerTraits< decltype( MemberPtr ) >;
  using Owner = typename Traits::Owner;
  static_assert( not Traits::is_method, "ReadWrite member status_entry requires a data member pointer" );
  if ( access == StatusAccess::ReadOnly )
  {
    return std::array< ManagerStatusEntry< Owner >, 1 > { ManagerStatusEntry< Owner > {
      key,
      &detail::invoke_getter< MemberPtr, Owner >,
      nullptr,
      StatusAccess::ReadOnly,
      delay_sync,
      false,
    } };
  }
  return std::array< ManagerStatusEntry< Owner >, 1 > { ManagerStatusEntry< Owner > {
    key,
    &detail::invoke_getter< MemberPtr, Owner >,
    &detail::update_member_from_dict< MemberPtr, Owner >,
    StatusAccess::ReadWrite,
    delay_sync,
    false,
  } };
}

template < auto GetterPtr, auto SetterPtr >
consteval auto
status_entry( const std::string_view key, const DelaySync delay_sync = DelaySync::None )
{
  using Traits = detail::MemberPointerTraits< decltype( GetterPtr ) >;
  using Owner = typename Traits::Owner;
  return std::array< ManagerStatusEntry< Owner >, 1 > { ManagerStatusEntry< Owner > {
    key,
    &detail::invoke_getter< GetterPtr, Owner >,
    &detail::invoke_custom_setter< SetterPtr, Owner >,
    StatusAccess::ReadWrite,
    delay_sync,
    false,
  } };
}

template < typename Owner, auto SetterPtr >
consteval auto
write_only_entry( const std::string_view key )
{
  return std::array< ManagerStatusEntry< Owner >, 1 > { ManagerStatusEntry< Owner > {
    key,
    nullptr,
    &detail::invoke_custom_setter< SetterPtr, Owner >,
    StatusAccess::WriteOnly,
    DelaySync::None,
    false,
  } };
}

template < auto GetterA, auto GetterB, auto SetterPtr >
consteval auto
status_pair( const std::string_view key_a, const std::string_view key_b, const DelaySync delay_sync = DelaySync::None )
{
  using TraitsA = detail::MemberPointerTraits< decltype( GetterA ) >;
  using Owner = typename TraitsA::Owner;
  using TraitsB = detail::MemberPointerTraits< decltype( GetterB ) >;
  static_assert( std::is_same_v< Owner, typename TraitsB::Owner >, "Paired getters must belong to the same manager" );
  return std::array< ManagerStatusEntry< Owner >, 2 > {
    ManagerStatusEntry< Owner > {
      key_a,
      &detail::invoke_getter< GetterA, Owner >,
      &detail::invoke_custom_setter< SetterPtr, Owner >,
      StatusAccess::ReadWrite,
      delay_sync,
      false,
    },
    ManagerStatusEntry< Owner > {
      key_b,
      &detail::invoke_getter< GetterB, Owner >,
      &detail::invoke_custom_setter< SetterPtr, Owner >,
      StatusAccess::ReadWrite,
      delay_sync,
      true,
    },
  };
}

template < auto MemberPtr >
consteval auto
stopwatch_entries( const std::string_view wall_key, const std::string_view cpu_key )
{
  using Traits = detail::MemberPointerTraits< decltype( MemberPtr ) >;
  using Owner = typename Traits::Owner;
  using StopwatchT = std::remove_cvref_t< decltype( std::declval< const Owner& >().*MemberPtr ) >;

  if constexpr ( StopwatchT::is_enabled )
  {
    return std::array< ManagerStatusEntry< Owner >, 2 > {
      ManagerStatusEntry< Owner > {
        wall_key,
        +[]( const Owner& owner ) -> any_type { return ( owner.*MemberPtr ).get_walltime_any(); },
        nullptr,
        StatusAccess::ReadOnly,
        DelaySync::None,
        false,
      },
      ManagerStatusEntry< Owner > {
        cpu_key,
        +[]( const Owner& owner ) -> any_type { return ( owner.*MemberPtr ).get_cputime_any(); },
        nullptr,
        StatusAccess::ReadOnly,
        DelaySync::None,
        false,
      },
    };
  }
  else
  {
    return std::array< ManagerStatusEntry< Owner >, 0 > {};
  }
}

template < typename T, size_t... Ns >
consteval auto
concat( const std::array< T, Ns >&... arrays )
{
  constexpr size_t total = ( Ns + ... + 0 );
  std::array< T, total > out {};
  size_t pos = 0;
  auto append_one = [ & ]( const auto& arr )
  {
    for ( const auto& elem : arr )
    {
      out[ pos++ ] = elem;
    }
  };
  ( append_one( arrays ), ... );
  return out;
}

template < typename KernelT >
struct KernelStatusEntry
{
  static constexpr uint16_t kNoSetter = 0xFFFF;

  std::string_view key {};
  any_type ( *getter )( const KernelT& ) = nullptr;
  StatusAccess access = StatusAccess::ReadOnly;
  DelaySync delay_sync = DelaySync::None;
  uint16_t set_slot = kNoSetter;
};

template < typename KernelT >
struct KernelSetterSlot
{
  void ( *fn )( KernelT&, const Dictionary&, std::string_view ) = nullptr;
  std::string_view key {};
};

template < typename KernelT, size_t N, size_t NumSetters, size_t Cap >
struct KernelStatusTable
{
  static constexpr uint16_t kEmptySlot = 0xFFFF;
  static constexpr size_t num_words = ( NumSetters + 63 ) / 64;

  std::array< KernelStatusEntry< KernelT >, N > entries {};
  std::array< KernelSetterSlot< KernelT >, NumSetters > setters {};
  std::array< uint16_t, Cap > hash_table {};

  constexpr const KernelStatusEntry< KernelT >*
  find( const std::string_view key ) const noexcept
  {
    constexpr size_t mask = Cap - 1;
    size_t idx = static_cast< size_t >( detail::fnv1a_64( key ) ) & mask;
    while ( hash_table[ idx ] != kEmptySlot )
    {
      const auto& entry = entries[ hash_table[ idx ] ];
      if ( entry.key == key )
      {
        return &entry;
      }
      idx = ( idx + 1 ) & mask;
    }
    return nullptr;
  }
};

namespace detail
{

template < typename KernelT >
struct LiftedStatusEntry
{
  std::string_view key {};
  any_type ( *getter )( const KernelT& ) = nullptr;
  void ( *setter )( KernelT&, const Dictionary&, std::string_view ) = nullptr;
  StatusAccess access = StatusAccess::ReadOnly;
  DelaySync delay_sync = DelaySync::None;
  bool shares_setter_with_prev = false;
};

template < typename KernelT, auto MgrPtr, size_t I >
struct LiftedEntryBuilder
{
  using Adapter = ManagerAdapter< KernelT, MgrPtr >;
  using Owner = typename Adapter::Owner;
  static constexpr auto raw = Owner::status_entries()[ I ];

  static any_type
  get( const KernelT& km )
  {
    return raw.getter( Adapter::const_owner( km ) );
  }

  static void
  set( KernelT& km, const Dictionary& dict, const std::string_view key )
  {
    raw.setter( Adapter::mutable_owner( km ), dict, key );
  }

  static consteval LiftedStatusEntry< KernelT >
  build()
  {
    any_type ( *g )( const KernelT& ) = nullptr;
    if constexpr ( raw.getter != nullptr )
    {
      g = &LiftedEntryBuilder::get;
    }
    void ( *s )( KernelT&, const Dictionary&, std::string_view ) = nullptr;
    if constexpr ( raw.setter != nullptr )
    {
      s = &LiftedEntryBuilder::set;
    }
    return LiftedStatusEntry< KernelT > {
      raw.key,
      g,
      s,
      raw.access,
      raw.delay_sync,
      raw.shares_setter_with_prev,
    };
  }
};

template < typename KernelT, auto MgrPtr >
consteval auto
lift_manager_entries()
{
  using Adapter = ManagerAdapter< KernelT, MgrPtr >;
  using Owner = typename Adapter::Owner;
  constexpr size_t M = Owner::status_entries().size();
  return []< size_t... Is >( std::index_sequence< Is... > ) consteval
  {
    return std::array< LiftedStatusEntry< KernelT >, sizeof...( Is ) > {
      LiftedEntryBuilder< KernelT, MgrPtr, Is >::build()...,
    };
  }( std::make_index_sequence< M > {} );
}

template < typename KernelT, auto... MgrPtrs >
consteval size_t
count_setter_slots()
{
  constexpr auto raw = concat( lift_manager_entries< KernelT, MgrPtrs >()... );
  size_t count = 0;
  for ( const auto& e : raw )
  {
    if ( e.setter != nullptr and not e.shares_setter_with_prev )
    {
      ++count;
    }
  }
  return count;
}

}  // namespace detail

template < typename KernelT, auto... MgrPtrs >
consteval auto
build_kernel_status_table()
{
  constexpr auto raw = concat( detail::lift_manager_entries< KernelT, MgrPtrs >()... );
  constexpr size_t N = raw.size();
  constexpr size_t NumSetters = detail::count_setter_slots< KernelT, MgrPtrs... >();
  constexpr size_t Cap = std::bit_ceil( N == 0 ? 1 : N * 2 );

  KernelStatusTable< KernelT, N, NumSetters, Cap > table {};
  table.hash_table.fill( KernelStatusTable< KernelT, N, NumSetters, Cap >::kEmptySlot );

  size_t next_slot = 0;
  for ( size_t i = 0; i < N; ++i )
  {
    uint16_t slot = KernelStatusEntry< KernelT >::kNoSetter;
    if ( raw[ i ].setter != nullptr )
    {
      if ( raw[ i ].shares_setter_with_prev )
      {
        if ( next_slot == 0 )
        {
          throw "shares_setter_with_prev used without preceding setter";
        }
        slot = static_cast< uint16_t >( next_slot - 1 );
      }
      else
      {
        slot = static_cast< uint16_t >( next_slot );
        table.setters[ next_slot ] = KernelSetterSlot< KernelT > { raw[ i ].setter, raw[ i ].key };
        ++next_slot;
      }
    }

    table.entries[ i ] = KernelStatusEntry< KernelT > {
      raw[ i ].key,
      raw[ i ].getter,
      raw[ i ].access,
      raw[ i ].delay_sync,
      slot,
    };
  }

  std::sort( table.entries.begin(), table.entries.end(), []( const auto& a, const auto& b ) { return a.key < b.key; } );

  for ( size_t i = 1; i < N; ++i )
  {
    if ( table.entries[ i - 1 ].key == table.entries[ i ].key )
    {
      throw "Duplicate kernel status key";
    }
  }

  constexpr size_t mask = Cap - 1;
  for ( size_t i = 0; i < N; ++i )
  {
    size_t idx = static_cast< size_t >( detail::fnv1a_64( table.entries[ i ].key ) ) & mask;
    while ( table.hash_table[ idx ] != table.kEmptySlot )
    {
      idx = ( idx + 1 ) & mask;
    }
    table.hash_table[ idx ] = static_cast< uint16_t >( i );
  }

  return table;
}

}  // namespace nest

#endif  // KERNEL_STATUS_H
