#include "dynlib.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace avm::pal {

DynLib::~DynLib()
{
    if (handle_ != nullptr) {
#if defined(_WIN32)
        FreeLibrary(static_cast<HMODULE>(handle_));
#else
        dlclose(handle_);
#endif
    }
}

DynLib::DynLib(void* handle, std::string path)
    : handle_(handle)
    , path_(std::move(path))
{
}

std::unique_ptr<DynLib> DynLib::open(const std::string& path, std::string& error)
{
#if defined(_WIN32)
    HMODULE handle = LoadLibraryA(path.c_str());
    if (handle == nullptr) {
        error = "LoadLibrary failed with error code " + std::to_string(GetLastError());
        return nullptr;
    }
#else
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        const char* msg = dlerror();
        error = msg != nullptr ? msg : "dlopen failed";
        return nullptr;
    }
#endif
    return std::unique_ptr<DynLib>(new DynLib(handle, path));
}

void* DynLib::symbol(const char* name, std::string& error)
{
    if (handle_ == nullptr || name == nullptr) {
        error = "invalid library handle";
        return nullptr;
    }
#if defined(_WIN32)
    void* sym = reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(handle_), name));
    if (sym == nullptr) {
        error = std::string("symbol not found: ") + name;
    }
#else
    void* sym = dlsym(handle_, name);
    if (sym == nullptr) {
        const char* msg = dlerror();
        error = std::string("symbol not found: ") + name + (msg != nullptr ? msg : "");
    }
#endif
    return sym;
}

std::string module_library_file(const std::string& base_name)
{
#if defined(_WIN32)
    return base_name + ".dll";
#elif defined(__APPLE__)
    return "lib" + base_name + ".dylib";
#else
    return "lib" + base_name + ".so";
#endif
}

} // namespace avm::pal
