#include "async_logger.h"

#include <cctype>
#include <cstdarg>
#include <cstring>
#include <utility>

#include "pal/path/path.h"
#include "pal/time/time.h"

namespace avm {

const char* log_level_name(LogLevel level) noexcept
{
    switch (level) {
    case LogLevel::Trace: return "TRACE";
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO ";
    case LogLevel::Warn: return "WARN ";
    case LogLevel::Error: return "ERROR";
    case LogLevel::Fatal: return "FATAL";
    }
    return "?????";
}

bool parse_log_level(const char* name, LogLevel* out) noexcept
{
    if (name == nullptr || out == nullptr) {
        return false;
    }
    std::string lowered;
    while (*name != '\0') {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*name))));
        ++name;
    }
    if (lowered == "trace") { *out = LogLevel::Trace; return true; }
    if (lowered == "debug") { *out = LogLevel::Debug; return true; }
    if (lowered == "info") { *out = LogLevel::Info; return true; }
    if (lowered == "warn" || lowered == "warning") { *out = LogLevel::Warn; return true; }
    if (lowered == "error" || lowered == "err") { *out = LogLevel::Error; return true; }
    if (lowered == "fatal" || lowered == "critical") { *out = LogLevel::Fatal; return true; }
    return false;
}

AsyncLogger::AsyncLogger(const Settings& settings)
    : settings_(settings)
{
    if (!settings_.file_path.empty()) {
        const std::string parent = pal::parent_dir(settings_.file_path);
        if (!parent.empty()) {
            pal::create_directories(parent);
        }
        file_ = std::fopen(settings_.file_path.c_str(), "a");
    }
    worker_ = std::thread(&AsyncLogger::worker_loop, this);
}

AsyncLogger::~AsyncLogger()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_.store(true);
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
}

void AsyncLogger::log(LogLevel level, const char* module_id, const char* format, ...)
{
    if (format == nullptr) {
        return;
    }

    char buffer[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = module_levels_.find(module_id != nullptr ? module_id : "");
        const LogLevel threshold = it != module_levels_.end() ? it->second : settings_.global_level;
        if (level < threshold) {
            return;
        }
        if (queue_.size() >= settings_.queue_size) {
            dropped_.fetch_add(1);
            return;
        }
        Record record;
        record.level = level;
        record.module = module_id != nullptr ? module_id : "";
        record.message = buffer;
        const bool urgent = level >= LogLevel::Warn;
        queue_.push_back(std::move(record));
        if (urgent) {
            cv_.notify_all();
        } else {
            cv_.notify_one();
        }
    }
}

void AsyncLogger::set_module_level(const char* module_id, LogLevel level)
{
    if (module_id == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    module_levels_[module_id] = level;
}

void AsyncLogger::flush()
{
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return queue_.empty(); });
    if (file_ != nullptr) {
        std::fflush(file_);
    }
}

void AsyncLogger::worker_loop()
{
    for (;;) {
        Record record;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_.load() || !queue_.empty(); });
            if (queue_.empty()) {
                if (stopping_.load()) {
                    return;
                }
                continue;
            }
            record = std::move(queue_.front());
            queue_.pop_front();
            if (queue_.empty()) {
                cv_.notify_all();
            }
        }
        write_record(record);
    }
}

void AsyncLogger::write_record(const Record& record)
{
    const std::string line = pal::wall_time_string() + " [" + log_level_name(record.level) + "] ["
        + record.module + "] " + record.message + "\n";

    if (settings_.console_enabled) {
        std::fputs(line.c_str(), stdout);
        std::fflush(stdout);
    }
    if (file_ != nullptr) {
        std::fputs(line.c_str(), file_);
        std::fflush(file_);
    }
}

} // namespace avm
