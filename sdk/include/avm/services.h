#pragma once

#include <cstddef>
#include <cstdint>

#include "status.h"

namespace avm {

enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warn, Error, Fatal };

const char* log_level_name(LogLevel level) noexcept;
bool parse_log_level(const char* name, LogLevel* out) noexcept;

class ILogger {
public:
    virtual ~ILogger() = default;
    virtual void log(LogLevel level, const char* module_id, const char* format, ...) = 0;
    virtual void set_module_level(const char* module_id, LogLevel level) = 0;
    virtual void flush() {}
};

// Read-only, dotted-path configuration view handed to modules at configure time.
class IConfigView {
public:
    virtual ~IConfigView() = default;
    virtual bool get_string(const char* key, const char** out) const = 0;
    virtual bool get_int(const char* key, std::int64_t* out) const = 0;
    virtual bool get_bool(const char* key, bool* out) const = 0;
    virtual std::size_t get_list_size(const char* key) const = 0;
    virtual bool get_list_item(const char* key, std::size_t index, const char** out) const = 0;
    virtual const IConfigView* get_sub_view(const char* key) const = 0;
};

} // namespace avm
