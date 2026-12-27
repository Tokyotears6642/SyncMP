#pragma once

#include <functional>
#include <filesystem>
#include <string>
#include <vector>

namespace ui {

struct Item {
    std::string key, category, nick, name;
    bool loaded = false;
    int bone = 5;
    float pos[3]{}, rot[3]{}, scale[3]{1, 1, 1};
    bool disabled=false;
};

struct State {
    std::vector<Item> items;
    std::string player, server, message, selection;
    std::vector<std::string> log;
    bool enabled = true, skins = true, cars = true, weapons = true, accessories = true;
    bool autoreload = true, persist = true, plates = true, safe = false;
    int maxMB = 256, unload = 45, hotkey = 120;
    std::function<bool()> snapshot;
    std::function<void(void*)> endDraw;
    bool hidden=false;
    unsigned long long welcomeUntil=0;
    float yaw = 0, zoom = 1;
    bool compare = false;
    void* preview = nullptr; // IDirect3DTexture9*, borrowed for the current drawing event.
    int usedMB = 0, loaded = 0;
    std::function<void(const std::string&, const Item&)> action;
};

inline State state;

void install();
void toggle();
void focusVehicles();
void focusCharacters();
void focusLibrary();
bool open();
void close();

} // namespace ui
