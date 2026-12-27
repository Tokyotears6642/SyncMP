#pragma once
#include <filesystem>
#include <string_view>

namespace syncmp::chatui {
void configure(const std::filesystem::path& ini);
void tick(const char* version, void(*line)(std::string_view));
void shutdown();
// An explicit user command changes SA-MP's own fontface preference.
bool font(const char* face, const char* version);
}
