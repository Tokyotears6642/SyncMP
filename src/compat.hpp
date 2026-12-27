#pragma once
#include <filesystem>

namespace syncmp::compat {
void configure(const std::filesystem::path& ini);
void tick(const char* version);
void beforeObject(void* object);
void afterObject(void* object);
void shutdown();
}
