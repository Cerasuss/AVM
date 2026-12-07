#pragma once

#include <memory>
#include <string>

namespace avm::pal {

// Thin RAII wrapper over LoadLibrary / dlopen.
class DynLib {
public:
    ~DynLib();

    DynLib(const DynLib&) = delete;
    DynLib& operator=(const DynLib&) = delete;

    // Returns nullptr on failure and fills `error` with a diagnostic message.
    static std::unique_ptr<DynLib> open(const std::string& path, std::string& error);

    // Returns nullptr on failure and fills `error`.
    void* symbol(const char* name, std::string& error);

    const std::string& path() const { return path_; }

private:
    DynLib(void* handle, std::string path);

    void* handle_ = nullptr;
    std::string path_;
};

// "avm_input_static" -> "avm_input_static.dll" / "libavm_input_static.so"
std::string module_library_file(const std::string& base_name);

} // namespace avm::pal
