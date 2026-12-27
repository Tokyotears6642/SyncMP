#pragma once
#include <filesystem>
#include <string>

namespace syncmp::packs {
namespace fs = std::filesystem;
bool install(const fs::path& root, const fs::path& archive);
bool remove(const fs::path& root, const std::string& nick);
}
