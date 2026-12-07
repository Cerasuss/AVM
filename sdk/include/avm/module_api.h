#pragma once

#include <cstdint>

#include "services.h"
#include "status.h"

namespace avm {

inline constexpr std::uint32_t kModuleApiVersion = 1;

enum class ModuleRole : std::uint8_t {
    Input,
    StateMachine,
    Calibration,
    Stitcher,
    Renderer,
    UiOverlay,
    Output,
    Extension
};

const char* module_role_name(ModuleRole role) noexcept;
bool parse_module_role(const char* name, ModuleRole* out) noexcept;

struct ModuleDescription {
    std::uint32_t api_version = 0;
    const char* id = "";
    const char* version = "";
    ModuleRole role = ModuleRole::Extension;
};

// Unified module lifecycle:
//   configure -> initialize -> start -> stop -> destroy
class IModule {
public:
    virtual ~IModule() = default;
    virtual const ModuleDescription& description() const = 0;
    virtual Status configure(ILogger* logger, IConfigView* config) = 0;
    virtual Status initialize() = 0;
    virtual Status start() = 0;
    virtual Status stop() = 0;
};

} // namespace avm

// C entry points exported by dynamic plugin libraries.
extern "C" {
    typedef const avm::ModuleDescription* (*avm_module_query_fn)();
    typedef avm::IModule* (*avm_module_create_fn)();
    typedef void (*avm_module_destroy_fn)(avm::IModule*);
}

#define AVM_MODULE_QUERY_SYM "avm_module_query"
#define AVM_MODULE_CREATE_SYM "avm_module_create"
#define AVM_MODULE_DESTROY_SYM "avm_module_destroy"
