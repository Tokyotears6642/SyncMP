#pragma once
#include <filesystem>

namespace syncmp::gameplay {

void configure(const std::filesystem::path& ini);
void tick();
bool hudScaleAvailable();
bool f10Hidden(bool connected);
void beforeHud(bool connected);
void afterHud();
void shutdown();

}
