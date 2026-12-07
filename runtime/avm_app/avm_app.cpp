#include "avm_app.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "avm/module_api.h"
#include "avm/services.h"
#include "avm/status.h"
#include "pal/path/path.h"
#include "pal/signal/signal.h"
#include "pal/sysinfo/sysinfo.h"
#include "runtime/module_manager/module_manager.h"
#include "runtime/pipeline/pipeline.h"
#include "services/config/config.h"
#include "services/logging/async_logger.h"

namespace avm {

namespace {

constexpr char kAvmVersion[] = "0.1.0";

std::atomic<bool> g_interrupted{false};

void on_interrupt()
{
    g_interrupted.store(true);
}

void print_usage()
{
    std::puts("AVM - 360 degree around view monitor");
    std::puts("Usage: avm [options]");
    std::puts("  -c, --config <path>    configuration file (default: configs/static_demo.yaml)");
    std::puts("  -n, --frames <count>    frames to process (0 = run until interrupted, default: 30)");
    std::puts("  -h, --help             show this help");
}

bool resolve_default_config(std::string& out)
{
    const std::string exe_dir = pal::exe_dir();
    const std::string candidates[] = {
        "configs/static_demo.yaml",
        exe_dir.empty() ? std::string() : pal::join_path(exe_dir, "../../../configs/static_demo.yaml"),
        exe_dir.empty() ? std::string() : pal::join_path(exe_dir, "../../configs/static_demo.yaml"),
    };
    for (const std::string& candidate : candidates) {
        if (!candidate.empty() && pal::file_exists(candidate)) {
            out = candidate;
            return true;
        }
    }
    return false;
}

} // namespace

int AvmApp::run(int argc, char** argv)
{
    std::string config_path;
    std::uint64_t frame_limit = 30;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i] != nullptr ? argv[i] : "";
        if ((arg == "-c" || arg == "--config") && i + 1 < argc) {
            config_path = argv[++i];
        } else if ((arg == "-n" || arg == "--frames") && i + 1 < argc) {
            frame_limit = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "-h" || arg == "--help") {
            print_usage();
            return 0;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
            print_usage();
            return 2;
        }
    }

    if (config_path.empty() && !resolve_default_config(config_path)) {
        std::fprintf(stderr, "error: no configuration file found (tried configs/static_demo.yaml)\n");
        return 2;
    }

    std::string error;
    const std::string normalized_config = pal::normalize_path(config_path);
    auto config = ConfigService::load_file(normalized_config, error);
    if (config == nullptr) {
        std::fprintf(stderr, "error: failed to load config '%s': %s\n", normalized_config.c_str(), error.c_str());
        return 2;
    }
    const std::string base_dir = pal::parent_dir(pal::parent_dir(normalized_config));

    // Logging setup.
    AsyncLogger::Settings log_settings;
    std::vector<std::pair<std::string, LogLevel>> module_levels;
    if (const ConfigNode* logging = config->child("logging")) {
        std::string level = "info";
        logging->scalar("level", level);
        if (!parse_log_level(level.c_str(), &log_settings.global_level)) {
            log_settings.global_level = LogLevel::Info;
        }
        std::string value;
        if (logging->scalar("queue_size", value) && !value.empty()) {
            const unsigned long long size = std::strtoull(value.c_str(), nullptr, 10);
            if (size >= 16 && size <= 1048576) {
                log_settings.queue_size = static_cast<std::size_t>(size);
            }
        }
        if (logging->scalar("console", value) && !value.empty()) {
            bool enabled = true;
            if (config_value_to_bool(value, &enabled)) {
                log_settings.console_enabled = enabled;
            }
        }
        if (logging->scalar("file", value) && !value.empty()) {
            const std::string normalized = pal::normalize_path(value);
            if (normalized.rfind(base_dir, 0) == 0 || value.front() == '/' || (value.size() > 1 && value[1] == ':')) {
                log_settings.file_path = normalized;
            } else {
                log_settings.file_path = pal::normalize_path(pal::join_path(base_dir, value));
            }
        }
        if (const ConfigNode* levels = logging->child("module_levels")) {
            levels->for_each_scalar([&module_levels](const std::string& name, const std::string& level_name) {
                LogLevel level = LogLevel::Info;
                if (parse_log_level(level_name.c_str(), &level)) {
                    module_levels.emplace_back(name, level);
                }
            });
        }
    }

    AsyncLogger logger(log_settings);
    for (const auto& entry : module_levels) {
        logger.set_module_level(entry.first.c_str(), entry.second);
    }

    logger.log(LogLevel::Info, "app",
                "AVM %s starting (platform=%s compiler=%s config=%s)",
                kAvmVersion, pal::platform_name(), pal::compiler_name(), normalized_config.c_str());
    if (!log_settings.file_path.empty()) {
        logger.log(LogLevel::Info, "app", "log file: %s", log_settings.file_path.c_str());
    }

    // Module loading and lifecycle.
    ModuleManager modules(&logger);
    Status status = modules.load(*config, base_dir);
    if (status != Status::Ok) {
        logger.log(LogLevel::Fatal, "app", "module loading failed: %s", status_name(status));
        logger.flush();
        return 3;
    }

    status = modules.configure_and_initialize();
    if (status != Status::Ok) {
        logger.log(LogLevel::Fatal, "app", "module initialization failed: %s", status_name(status));
        logger.flush();
        return 3;
    }

    status = modules.start_all();
    if (status != Status::Ok) {
        logger.log(LogLevel::Fatal, "app", "module startup failed: %s", status_name(status));
        modules.stop_all();
        logger.flush();
        return 3;
    }
    logger.log(LogLevel::Info, "app", "%zu modules active", modules.module_count());

    if (!pal::install_interrupt_handler(&on_interrupt)) {
        logger.log(LogLevel::Warn, "app", "failed to install interrupt handler");
    }

    // Work loop.
    Pipeline pipeline(&logger, modules);
    bool interrupted = false;
    while (!g_interrupted.load() && (frame_limit == 0 || pipeline.frames_processed() < frame_limit)) {
        const Status frame_status = pipeline.run_one_frame();
        if (frame_status == Status::Failed || frame_status == Status::InvalidArgument) {
            logger.log(LogLevel::Error, "app", "pipeline fatal status: %s", status_name(frame_status));
            break;
        }
        if (g_interrupted.load()) {
            interrupted = true;
        }
    }

    if (interrupted || g_interrupted.load()) {
        logger.log(LogLevel::Info, "app", "interrupt received, shutting down");
    }

    // Shutdown: reverse-order stop, destroy, unload.
    modules.stop_all();
    logger.log(LogLevel::Info, "app",
               "AVM shutdown complete (frames=%llu, dropped_logs=%llu)",
               static_cast<unsigned long long>(pipeline.frames_processed()),
               static_cast<unsigned long long>(logger.dropped_messages()));
    logger.flush();
    return 0;
}

} // namespace avm
