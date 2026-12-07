#pragma once

namespace avm {

enum class Status {
    Ok,
    InvalidArgument,
    NotReady,
    Failed,
    Timeout
};

inline const char* status_name(Status status) noexcept
{
    switch (status) {
    case Status::Ok: return "ok";
    case Status::InvalidArgument: return "invalid_argument";
    case Status::NotReady: return "not_ready";
    case Status::Failed: return "failed";
    case Status::Timeout: return "timeout";
    }
    return "unknown";
}

} // namespace avm
