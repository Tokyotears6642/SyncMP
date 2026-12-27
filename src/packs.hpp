#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace syncmp::packs {
namespace fs = std::filesystem;
struct ExportFile { std::string path; fs::path source; };
struct ExportRequest {
    std::string nick, name, author, version;
    std::vector<ExportFile> files;
    fs::path preview;
};
fs::path exportPack(const fs::path& root, const ExportRequest& request);
bool install(const fs::path& root, const fs::path& archive);
bool remove(const fs::path& root, const std::string& nick);
}
