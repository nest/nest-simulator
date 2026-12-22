/*
 *  nest_format.h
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

#ifndef NEST_FORMAT_H
#define NEST_FORMAT_H

#include <version>

#ifdef __cpp_lib_format
#include <format>
namespace nest
{
using std::format;
}
#else
// GCC 11 and 12 lack std::format. Keep the fallback header-only for extension modules.
#define FMT_HEADER_ONLY
#include <fmt/format.h>
namespace nest
{
using fmt::format;
}
#endif

#endif
