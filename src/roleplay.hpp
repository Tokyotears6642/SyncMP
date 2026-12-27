#pragma once
#include <filesystem>

namespace syncmp::roleplay {
void configure(const std::filesystem::path& ini);
void tick(const char* version);
void shutdown();
void phone(const char* args);
void timer(const char* args);
}
