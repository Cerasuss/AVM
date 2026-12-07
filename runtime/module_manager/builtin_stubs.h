#pragma once

#include <string>

#include "avm/module_api.h"

namespace avm {

// Creates a builtin placeholder module for the given role. Used when a
// configured plugin library is not available yet.
IModule* create_stub_module(const std::string& id, const std::string& role_name);

} // namespace avm
