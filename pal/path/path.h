#pragma once

#include <string>

namespace avm::pal {

std::string exe_file();
std::string exe_dir();

std::string join_path(const std::string& base, const std::string& name);
std::string parent_dir(const std::string& path);

// Makes the path absolute and removes ".", ".." and duplicate separators.
std::string normalize_path(const std::string& path);

bool file_exists(const std::string& path);
bool create_directories(const std::string& path);

} // namespace avm::pal
