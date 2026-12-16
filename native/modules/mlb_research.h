// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// Research actions (dev manifest only): reflection scans and queries, logged as "MLB DSMod".
#pragma once

#include <string_view>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_ue.h"

#ifndef MLB_DEV
#define MLB_DEV 0
#endif

namespace MlbResearch {

// ue_scan: find FNamePool and GUObjectArray in main's data.
// ue_query: run the lines of user:ue_query.txt:
//   find <text>        objects whose class or object name contains <text> (at most 200)
//   props <class>      the properties of a class (exact class object name) and its supers
//   dump <hex> <len>   guest bytes as hex words
//   name <index>       an FName
bool Run(const EdenDsmodHostApi& host, std::string_view action, MlbUe::Reflection& ue, MlbUe::Reflection::Roots& roots);

} // namespace MlbResearch
