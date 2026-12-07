#pragma once

#include <memory>
#include <string>
#include <vector>

#include "avm/module_api.h"
#include "avm/module_roles.h"
#include "pal/dynlib/dynlib.h"

namespace avm {

class ConfigNode;
class ConfigView;

class ModuleManager {
public:
    explicit ModuleManager(ILogger* logger);
    ~ModuleManager();

    ModuleManager(const ModuleManager&) = delete;
    ModuleManager& operator=(const ModuleManager&) = delete;

    // Reads the `modules`, `outputs` and `input` sections and creates module
    // entries. Missing plugin libraries fall back to builtin placeholder
    // modules so the scaffold keeps running; the fallback is always logged.
    Status load(const ConfigNode& root, const std::string& base_dir);

    // configure + initialize in dependency order with rollback on required failure.
    Status configure_and_initialize();
    Status start_all();
    void stop_all();

    IInputSource* input_source();
    IStateMachine* state_machine();
    ICalibrationProvider* calibration_provider();
    IStitcher* stitcher();
    IRenderer* renderer();
    IUiOverlay* ui_overlay();
    std::vector<IOutputSink*> output_sinks();

    std::size_t module_count() const { return entries_.size(); }

private:
    struct ModuleSpec {
        std::string id;
        std::string library;
        std::string provides;
        bool enabled = true;
        bool required = true;
        std::vector<std::string> depends_on;
        const ConfigNode* config = nullptr;
    };

    struct Entry {
        std::string id;
        ModuleRole role = ModuleRole::Extension;
        bool required = true;
        bool is_stub = false;
        std::string library;
        IModule* module = nullptr;
        avm_module_destroy_fn destroy = nullptr;
        std::unique_ptr<pal::DynLib> library_handle;
        std::unique_ptr<ConfigView> config_view;
        const ConfigNode* config_node = nullptr;
    };

    void destroy_entry(Entry& entry);
    Status create_entry(const ModuleSpec& spec, Entry& entry);
    Entry* find_entry(const std::string& id);

    ILogger* logger_ = nullptr;
    std::string plugin_dir_;
    std::vector<Entry> entries_;
};

} // namespace avm
