#include "module_manager.h"

#include <algorithm>
#include <set>
#include <utility>

#include "builtin_stubs.h"
#include "pal/path/path.h"
#include "services/config/config.h"

namespace avm {

const char* module_role_name(ModuleRole role) noexcept
{
    switch (role) {
    case ModuleRole::Input: return "input";
    case ModuleRole::StateMachine: return "state_machine";
    case ModuleRole::Calibration: return "calibration";
    case ModuleRole::Stitcher: return "stitcher";
    case ModuleRole::Renderer: return "renderer";
    case ModuleRole::UiOverlay: return "ui";
    case ModuleRole::Output: return "output";
    case ModuleRole::Extension: return "extension";
    }
    return "unknown";
}

bool parse_module_role(const char* name, ModuleRole* out) noexcept
{
    if (name == nullptr || out == nullptr) {
        return false;
    }
    const std::string value(name);
    if (value == "input") { *out = ModuleRole::Input; return true; }
    if (value == "state_machine") { *out = ModuleRole::StateMachine; return true; }
    if (value == "calibration") { *out = ModuleRole::Calibration; return true; }
    if (value == "stitcher") { *out = ModuleRole::Stitcher; return true; }
    if (value == "renderer") { *out = ModuleRole::Renderer; return true; }
    if (value == "ui" || value == "ui_overlay") { *out = ModuleRole::UiOverlay; return true; }
    if (value == "output") { *out = ModuleRole::Output; return true; }
    if (value == "extension") { *out = ModuleRole::Extension; return true; }
    return false;
}

namespace {

bool read_bool(const ConfigNode* node, const std::string& key, bool default_value)
{
    std::string value;
    bool parsed = false;
    bool result = false;
    if (node != nullptr && node->scalar(key, value) && config_value_to_bool(value, &parsed)) {
        result = parsed;
        return result;
    }
    return default_value;
}

} // namespace

ModuleManager::ModuleManager(ILogger* logger)
    : logger_(logger)
{
}

ModuleManager::~ModuleManager()
{
    stop_all();
}

void ModuleManager::destroy_entry(Entry& entry)
{
    if (entry.module != nullptr) {
        if (entry.destroy != nullptr) {
            entry.destroy(entry.module);
        } else {
            delete entry.module;
        }
        entry.module = nullptr;
    }
    entry.library_handle.reset();
}

ModuleManager::Entry* ModuleManager::find_entry(const std::string& id)
{
    for (auto& entry : entries_) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

Status ModuleManager::load(const ConfigNode& root, const std::string& base_dir)
{
    std::string plugin_dir = "plugins";
    root.scalar("plugin_dir", plugin_dir);
    plugin_dir_ = pal::join_path(base_dir, plugin_dir);

    std::vector<ModuleSpec> specs;

    const ConfigNode* modules_node = root.child("modules");
    if (modules_node != nullptr) {
        if (!modules_node->is_list()) {
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Fatal, "module_manager", "'modules' must be a list");
            }
            return Status::InvalidArgument;
        }
        for (std::size_t i = 0; i < modules_node->list_size(); ++i) {
            const ConfigNode* node = modules_node->list_item(i);
            if (node == nullptr) {
                continue;
            }
            ModuleSpec spec;
            if (!node->scalar("id", spec.id) || spec.id.empty()) {
                if (logger_ != nullptr) {
                    logger_->log(LogLevel::Fatal, "module_manager", "module entry %zu is missing 'id'", i);
                }
                return Status::InvalidArgument;
            }
            node->scalar("library", spec.library);
            node->scalar("provides", spec.provides);
            spec.enabled = read_bool(node, "enabled", true);
            spec.required = read_bool(node, "required", true);
            if (const ConfigNode* deps = node->child("depends_on"); deps != nullptr && deps->is_list()) {
                for (std::size_t d = 0; d < deps->list_size(); ++d) {
                    const std::string* dep = deps->find_item_scalar(d);
                    if (dep != nullptr && !dep->empty()) {
                        spec.depends_on.push_back(*dep);
                    }
                }
            }
            spec.config = node->child("config");
            if (!spec.enabled) {
                if (logger_ != nullptr) {
                    logger_->log(LogLevel::Info, "module_manager", "module '%s' disabled by configuration, skipped", spec.id.c_str());
                }
                continue;
            }
            specs.push_back(std::move(spec));
        }
    }

    // Input selection: keep only the input module chosen by `input.selected`.
    const ConfigNode* input_node = root.child("input");
    std::string selected_input;
    if (input_node != nullptr) {
        input_node->scalar("selected", selected_input);
    }
    if (!selected_input.empty()) {
        bool selected_found = false;
        std::vector<ModuleSpec> filtered;
        filtered.reserve(specs.size());
        for (auto& spec : specs) {
            if (spec.provides == "input") {
                if (spec.id == selected_input) {
                    selected_found = true;
                    filtered.push_back(std::move(spec));
                } else if (logger_ != nullptr) {
                    logger_->log(LogLevel::Info, "module_manager", "input module '%s' not selected ('%s'), skipped", spec.id.c_str(), selected_input.c_str());
                }
            } else {
                filtered.push_back(std::move(spec));
            }
        }
        if (!selected_found) {
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Fatal, "module_manager", "selected input module '%s' not found", selected_input.c_str());
            }
            return Status::InvalidArgument;
        }
        specs = std::move(filtered);
    }

    // Synthesize output module entries from the `outputs` section.
    const ConfigNode* outputs_node = root.child("outputs");
    if (outputs_node != nullptr) {
        const ConfigNode* window_node = outputs_node->child("window");
        if (window_node != nullptr && read_bool(window_node, "enabled", true)) {
            ModuleSpec spec;
            spec.id = "output_window";
            spec.library = "avm_output_window";
            spec.provides = "output";
            spec.required = false;
            specs.push_back(std::move(spec));
        }
        const ConfigNode* image_node = outputs_node->child("image");
        if (image_node != nullptr && read_bool(image_node, "enabled", false)) {
            ModuleSpec spec;
            spec.id = "output_image";
            spec.library = "avm_output_image";
            spec.provides = "output";
            spec.required = false;
            specs.push_back(std::move(spec));
        }
    }

    // Duplicate id check.
    {
        std::set<std::string> ids;
        for (const auto& spec : specs) {
            if (!ids.insert(spec.id).second) {
                if (logger_ != nullptr) {
                    logger_->log(LogLevel::Fatal, "module_manager", "duplicate module id '%s'", spec.id.c_str());
                }
                return Status::InvalidArgument;
            }
        }
    }

    // Topological sort by depends_on.
    std::vector<ModuleSpec> sorted;
    sorted.reserve(specs.size());
    std::set<std::string> resolved;
    while (sorted.size() < specs.size()) {
        bool progress = false;
        for (auto& spec : specs) {
            if (resolved.count(spec.id) > 0) {
                continue;
            }
            bool ready = true;
            for (const auto& dep : spec.depends_on) {
                if (resolved.count(dep) == 0) {
                    ready = false;
                    const bool dep_known = std::any_of(specs.begin(), specs.end(),
                                                      [&dep](const ModuleSpec& s) { return s.id == dep; });
                    if (!dep_known && logger_ != nullptr) {
                        logger_->log(LogLevel::Fatal, "module_manager", "module '%s' depends on unknown module '%s'", spec.id.c_str(), dep.c_str());
                        return Status::InvalidArgument;
                    }
                    break;
                }
            }
            if (ready) {
                resolved.insert(spec.id);
                sorted.push_back(std::move(spec));
                progress = true;
            }
        }
        if (!progress) {
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Fatal, "module_manager", "cyclic module dependencies detected");
            }
            return Status::InvalidArgument;
        }
    }

    for (auto& spec : sorted) {
        Entry entry;
        entry.id = spec.id;
        entry.required = spec.required;
        entry.library = spec.library;
        entry.config_node = spec.config;

        std::string role_name = spec.provides.empty() ? spec.id : spec.provides;
        ModuleRole role = ModuleRole::Extension;
        parse_module_role(role_name.c_str(), &role);
        entry.role = role;

        const Status status = create_entry(spec, entry);
        if (status != Status::Ok) {
            return status;
        }
        entries_.push_back(std::move(entry));
    }
    return Status::Ok;
}

Status ModuleManager::create_entry(const ModuleSpec& spec, Entry& entry)
{
    if (!spec.library.empty()) {
        const std::string file_name = pal::module_library_file(spec.library);
        const std::string path = pal::join_path(plugin_dir_, file_name);
        std::string error;
        auto lib = pal::DynLib::open(path, error);
        if (lib != nullptr) {
            auto query = reinterpret_cast<avm_module_query_fn>(lib->symbol(AVM_MODULE_QUERY_SYM, error));
            auto create = reinterpret_cast<avm_module_create_fn>(lib->symbol(AVM_MODULE_CREATE_SYM, error));
            auto destroy = reinterpret_cast<avm_module_destroy_fn>(lib->symbol(AVM_MODULE_DESTROY_SYM, error));
            if (query != nullptr && create != nullptr && destroy != nullptr) {
                const ModuleDescription* description = query();
                if (description != nullptr && description->api_version == kModuleApiVersion) {
                    IModule* module = create();
                    if (module != nullptr) {
                        entry.module = module;
                        entry.destroy = destroy;
                        entry.library_handle = std::move(lib);
                        if (logger_ != nullptr) {
                            logger_->log(LogLevel::Info, "module_manager", "module '%s' loaded from '%s' (version %s)", spec.id.c_str(), file_name.c_str(), description->version != nullptr ? description->version : "?");
                        }
                        return Status::Ok;
                    }
                    if (logger_ != nullptr) {
                        logger_->log(LogLevel::Error, "module_manager", "module '%s': create failed in '%s'", spec.id.c_str(), file_name.c_str());
                    }
                } else if (logger_ != nullptr) {
                    logger_->log(LogLevel::Error, "module_manager", "module '%s': incompatible api version in '%s'", spec.id.c_str(), file_name.c_str());
                }
            } else if (logger_ != nullptr) {
                logger_->log(LogLevel::Error, "module_manager", "module '%s': missing entry symbols in '%s' (%s)", spec.id.c_str(), file_name.c_str(), error.c_str());
            }
        } else if (logger_ != nullptr) {
            logger_->log(LogLevel::Debug, "module_manager", "module '%s': library '%s' not loadable (%s)", spec.id.c_str(), path.c_str(), error.c_str());
        }
    }

    entry.module = create_stub_module(spec.id, spec.provides.empty() ? spec.id : spec.provides);
    entry.is_stub = true;
    if (logger_ != nullptr) {
        logger_->log(LogLevel::Warn, "module_manager", "module '%s' using builtin placeholder (plugin '%s' not available)", spec.id.c_str(), spec.library.c_str());
    }
    return Status::Ok;
}

Status ModuleManager::configure_and_initialize()
{
    for (auto& entry : entries_) {
        entry.config_view = std::make_unique<ConfigView>(entry.config_node);

        Status status = entry.module->configure(logger_, entry.config_view.get());
        if (status == Status::Ok) {
            status = entry.module->initialize();
        }
        if (status != Status::Ok) {
            if (entry.required) {
                if (logger_ != nullptr) {
                    logger_->log(LogLevel::Fatal, "module_manager", "required module '%s' failed to initialize (%s), rolling back", entry.id.c_str(), status_name(status));
                }
                stop_all();
                return status;
            }
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Error, "module_manager", "optional module '%s' failed to initialize (%s), removed", entry.id.c_str(), status_name(status));
            }
            destroy_entry(entry);
            entry.config_view.reset();
        }
    }

    // Drop removed optional modules.
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(), [](const Entry& e) { return e.module == nullptr; }),
        entries_.end());
    return Status::Ok;
}

Status ModuleManager::start_all()
{
    for (auto& entry : entries_) {
        const Status status = entry.module->start();
        if (status != Status::Ok) {
            if (entry.required) {
                if (logger_ != nullptr) {
                    logger_->log(LogLevel::Fatal, "module_manager", "required module '%s' failed to start (%s)", entry.id.c_str(), status_name(status));
                }
                return status;
            }
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Error, "module_manager", "optional module '%s' failed to start (%s), removed", entry.id.c_str(), status_name(status));
            }
            entry.module->stop();
            destroy_entry(entry);
            entry.config_view.reset();
        }
    }
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(), [](const Entry& e) { return e.module == nullptr; }),
        entries_.end());
    return Status::Ok;
}

void ModuleManager::stop_all()
{
    if (entries_.empty()) {
        return;
    }
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->module == nullptr) {
            continue;
        }
        const Status status = it->module->stop();
        if (status != Status::Ok && logger_ != nullptr) {
            logger_->log(LogLevel::Warn, "module_manager", "module '%s' stop reported %s", it->id.c_str(), status_name(status));
        }
    }
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        destroy_entry(*it);
    }
    entries_.clear();
}

IInputSource* ModuleManager::input_source()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::Input && entry.module != nullptr) {
            return dynamic_cast<IInputSource*>(entry.module);
        }
    }
    return nullptr;
}

IStateMachine* ModuleManager::state_machine()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::StateMachine && entry.module != nullptr) {
            return dynamic_cast<IStateMachine*>(entry.module);
        }
    }
    return nullptr;
}

ICalibrationProvider* ModuleManager::calibration_provider()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::Calibration && entry.module != nullptr) {
            return dynamic_cast<ICalibrationProvider*>(entry.module);
        }
    }
    return nullptr;
}

IStitcher* ModuleManager::stitcher()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::Stitcher && entry.module != nullptr) {
            return dynamic_cast<IStitcher*>(entry.module);
        }
    }
    return nullptr;
}

IRenderer* ModuleManager::renderer()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::Renderer && entry.module != nullptr) {
            return dynamic_cast<IRenderer*>(entry.module);
        }
    }
    return nullptr;
}

IUiOverlay* ModuleManager::ui_overlay()
{
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::UiOverlay && entry.module != nullptr) {
            return dynamic_cast<IUiOverlay*>(entry.module);
        }
    }
    return nullptr;
}

std::vector<IOutputSink*> ModuleManager::output_sinks()
{
    std::vector<IOutputSink*> sinks;
    for (auto& entry : entries_) {
        if (entry.role == ModuleRole::Output && entry.module != nullptr) {
            if (auto* sink = dynamic_cast<IOutputSink*>(entry.module)) {
                sinks.push_back(sink);
            }
        }
    }
    return sinks;
}

} // namespace avm
