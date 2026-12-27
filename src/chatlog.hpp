#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace syncmp::chatlog {
void configure(const std::filesystem::path& game, const std::filesystem::path& ini);
void line(std::string_view text);
void shutdown();
std::string status();
}
