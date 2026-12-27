#pragma once

#include <filesystem>
#include <string>
#include <vector>

struct RpClump;

namespace actors {
struct Attachment {
    std::string key;
    int bone = 5;
    float pos[3]{}, rot[3]{}, scale[3]{1, 1, 1};
};

bool load(const std::string& key, const std::filesystem::path& dff,
          const std::filesystem::path& txd, bool skinned);
bool loadMemory(const std::string& key, std::vector<unsigned char>& dff,
                std::vector<unsigned char>& txd, bool skinned);
void release(const std::string& key);
void shutdown();
void before(void* ped, const std::string& skinKey, const std::string& weaponKey,
            const std::vector<Attachment>& accessories);
void after(void* ped);
void beforeWeapons();
void afterWeapons();
void useGameFlash(bool enabled);
int attachedId(unsigned model);
void beforeObject(void* entity,const std::string& key);
void afterObject();
int weaponId(void* ped);
// Borrowed on the game thread until release, reload or shutdown.
RpClump* preview(const std::string& key);
}
