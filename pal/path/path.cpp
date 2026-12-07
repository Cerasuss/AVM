#include "path.h"

#include <filesystem>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace avm::pal {

std::string exe_file()
{
#if defined(_WIN32)
    char buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return std::string();
    }
    return std::string(buffer, length);
#else
    char buffer[4096] = {};
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) {
        return std::string();
    }
    return std::string(buffer, static_cast<std::size_t>(length));
#endif
}

std::string exe_dir()
{
    const std::string exe = exe_file();
    if (exe.empty()) {
        return std::string();
    }
    return parent_dir(exe);
}

std::string join_path(const std::string& base, const std::string& name)
{
    if (base.empty()) {
        return name;
    }
    if (name.empty()) {
        return base;
    }
    return (fs::path(base) / fs::path(name)).string();
}

std::string parent_dir(const std::string& path)
{
    const fs::path parent = fs::path(path).parent_path();
    return parent.empty() ? std::string() : parent.string();
}

std::string normalize_path(const std::string& path)
{
    fs::path p(path);
    if (!p.is_absolute()) {
        std::error_code ec = {};
        const fs::path cwd = fs::current_path(ec);
        if (ec) {
            return path;
        }
        p = cwd / p;
    }
    return p.lexically_normal().string();
}

bool file_exists(const std::string& path)
{
    std::error_code ec = {};
    return fs::exists(path, ec) && !ec;
}

bool create_directories(const std::string& path)
{
    std::error_code ec = {};
    fs::create_directories(path, ec);
    return !ec;
}

} // namespace avm::pal
