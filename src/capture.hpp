#pragma once

#include <filesystem>
#include <string>
#include <string_view>

struct IDirect3DDevice9;

namespace syncmp::capture {
void configure(const std::filesystem::path& game, const std::filesystem::path& ini);
bool request();
void draw(IDirect3DDevice9* device);
void line(std::string_view text);
void shutdown();
std::string status();
}
