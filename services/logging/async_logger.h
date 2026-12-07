#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "avm/services.h"

namespace avm {

// Asynchronous logger: caller threads do level filtering and formatting and
// enqueue a bounded queue; a dedicated worker thread writes console and file.
class AsyncLogger final : public ILogger {
public:
    struct Settings {
        LogLevel global_level = LogLevel::Info;
        std::size_t queue_size = 8192;
        bool console_enabled = true;
        std::string file_path; // empty = file output disabled
    };

    explicit AsyncLogger(const Settings& settings);
    ~AsyncLogger() override;

    AsyncLogger(const AsyncLogger&) = delete;
    AsyncLogger& operator=(const AsyncLogger&) = delete;

    void log(LogLevel level, const char* module_id, const char* format, ...) override;
    void set_module_level(const char* module_id, LogLevel level) override;
    void flush() override;

    std::uint64_t dropped_messages() const { return dropped_.load(); }

private:
    struct Record {
        LogLevel level = LogLevel::Info;
        std::string module;
        std::string message;
    };

    void worker_loop();
    void write_record(const Record& record);

    Settings settings_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Record> queue_;
    std::map<std::string, LogLevel> module_levels_;
    std::thread worker_;
    std::FILE* file_ = nullptr;
    std::atomic<bool> stopping_{false};
    std::atomic<std::uint64_t> dropped_{0};
};

} // namespace avm
