/*
 *  logging_manager.h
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

#ifndef LOGGING_MANAGER_H
#define LOGGING_MANAGER_H

// C++ includes:
#include <string>
#include <vector>

// Includes from libnestutil:
#include "dictionary.h"
#include "logging.h"
#include "manager_interface.h"


// Includes from nestkernel:
#include "kernel_status.h"
#include "nest_names.h"

namespace nest
{

class LoggingEvent;

class LoggingManager : public ManagerInterface
{
public:
  LoggingManager();
  ~LoggingManager() override;

  void initialize( const bool ) override;
  void finalize( const bool ) override;

  static constexpr auto
  status_entries()
  {
    return concat(
      status_entry< &LoggingManager::dict_miss_is_error_ >( names::dict_miss_is_error, StatusAccess::ReadWrite ),
      status_entry< &LoggingManager::logging_level_ >( names::verbosity, StatusAccess::ReadWrite ) );
  }

  /**
   * Register a logging client.
   *
   * Register a callback function that will receive all subsequent
   * LoggingEvents. For the method signature see logging.h .
   */
  void register_logging_client( const deliver_logging_event_ptr callback );

  /**
   * Create a LoggingEvent.
   *
   * This function creates a LoggingEvent that will be delivered to
   * all registered logging clients, if the severity is above the set
   * logging level. Do not use this function to do actual logging in
   * the source code, instead use the LOG() function provided by the
   * logging.h header in libnestutil.
   *
   */
  void
  publish_log( const VerbosityLevel, const std::string&, const std::string&, const std::string&, const size_t ) const;

  /**
   * Return true if missing access to dictionary should be considered an error.
   *
   * @note Located here for historic reasons.
   */
  bool dict_miss_is_error() const;

  VerbosityLevel verbosity() const;

private:
  /**
   * Delivers a LoggingEvent to all registered clients.
   *
   * It iterates all callback from the client_callbacks_ and calls it with the
   * LoggingEvent as argument.
   */
  void deliver_logging_event_( const LoggingEvent& event ) const;

  void default_logging_callback_( const LoggingEvent& event ) const;

private:
  std::vector< deliver_logging_event_ptr > client_callbacks_;
  VerbosityLevel logging_level_;
  bool dict_miss_is_error_;  //!< whether to throw exception on missed dictionary entries
};

inline bool
LoggingManager::dict_miss_is_error() const
{
  return dict_miss_is_error_;
}

inline VerbosityLevel
LoggingManager::verbosity() const
{
  return logging_level_;
}

}  // namespace nest

#endif /* ifndef LOGGING_MANAGER_H */
