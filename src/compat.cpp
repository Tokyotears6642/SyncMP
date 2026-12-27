#include "compat.hpp"

#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <rwcore.h>
#include <rpworld.h>
#include "sampapi/0.3.DL-1/CGame.h"

namespace syncmp::compat {
namespace {

using Bytes = std::array<uint8_t, 6>;

bool region(HMODULE module, uintptr_t address, size_t size, bool executable) {
    MEMORY_BASIC_INFORMATION mem{};
    if (!module || !VirtualQuery(reinterpret_cast<void*>(address), &mem, sizeof(mem)) ||
        mem.State != MEM_COMMIT || mem.AllocationBase != module ||
        (mem.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto protection = mem.Protect & 0xff;
    const bool code = protection == PAGE_EXECUTE_READ || protection == PAGE_EXECUTE_READWRITE ||
        protection == PAGE_EXECUTE_WRITECOPY;
    if (executable ? !code : protection == PAGE_EXECUTE) return false;
    const auto offset = address - reinterpret_cast<uintptr_t>(mem.BaseAddress);
    return offset <= mem.RegionSize && size <= mem.RegionSize - offset;
}

bool equals(HMODULE module, uintptr_t address, const void* expected, size_t size) {
    return region(module, address, size, true) &&
        std::memcmp(reinterpret_cast<void*>(address), expected, size) == 0;
}

// A six-byte instruction boundary on x86, replaced with a relative JMP and NOP.
class Jump {
    HMODULE module_ = nullptr;
    uintptr_t address_ = 0;
    Bytes original_{}, mine_{};

    static bool write(uintptr_t address, const Bytes& bytes) {
        auto p = reinterpret_cast<void*>(address);
        DWORD old = 0;
        if (!VirtualProtect(p, bytes.size(), PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memcpy(p, bytes.data(), bytes.size());
        FlushInstructionCache(GetCurrentProcess(), p, bytes.size());
        DWORD unused = 0;
        VirtualProtect(p, bytes.size(), old, &unused);
        return true;
    }

public:
    bool installed() const { return address_ != 0; }

    bool install(HMODULE module, uintptr_t address, const Bytes& original, uintptr_t target) {
        if (installed() || !equals(module, address, original.data(), original.size())) return false;
        const uint32_t displacement = static_cast<uint32_t>(target - address - 5);
        Bytes jump{0xe9, 0, 0, 0, 0, 0x90};
        std::memcpy(jump.data() + 1, &displacement, sizeof(displacement));
        if (!write(address, jump)) return false;
        module_ = module;
        address_ = address;
        original_ = original;
        mine_ = jump;
        return true;
    }

    void restore() {
        if (installed() && equals(module_, address_, mine_.data(), mine_.size())) {
            if (!write(address_, original_)) return;
        }
        address_ = 0;
        module_ = nullptr;
    }
};

bool option(const std::filesystem::path& path, const wchar_t* section, const wchar_t* key) {
    wchar_t value[32]{};
    GetPrivateProfileStringW(section, key, L"false", value, 32, path.c_str());
    return _wcsicmp(value, L"true") == 0 || std::wcscmp(value, L"1") == 0;
}

struct Removal {
    int32_t model;
    float x, y, z, radius;
};
static_assert(sizeof(Removal) == 20);

constexpr int capacity = 1000;
const int32_t* nativeCount = nullptr;
const Removal* nativeRemovals = nullptr;
bool removeDuplicates = false;
uintptr_t removalResume = 0;

bool appendAllowed(int count, const Removal* records, const Removal& next, bool deduplicate) {
    if (count < 0 || count >= capacity) return false;
    if (!deduplicate) return true;
    for (int i = 0; i < count; ++i) {
        if (std::memcmp(&records[i], &next, sizeof(next)) == 0) return false;
    }
    return true;
}

bool __cdecl canAppend(const Removal* request) {
    return appendAllowed(*nativeCount, nativeRemovals, *request, removeDuplicates);
}

// SAMP DL-1 local building-removal routine, after its native world update.
// Limit only the append to its 1000-element local cache; never rerun a removal.
__declspec(naked) void buildingHook() {
    __asm {
        pushad
        lea eax, [esp + 3Ch]
        push eax
        call canAppend
        add esp, 4
        test al, al
        jnz original
        popad
        add esp, 14h
        pop esi
        ret
    original:
        popad
        mov ecx, dword ptr [nativeCount]
        mov ecx, dword ptr [ecx]
        jmp dword ptr [removalResume]
    }
}

struct NativeCache {
    const int32_t* count;
    const Removal* data;
    uintptr_t append;
    Bytes original;
};

bool verifiedDl(HMODULE module) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(module);
    if (!region(module, base, sizeof(IMAGE_DOS_HEADER), false)) return false;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 64 || dos->e_lfanew > 0x1000) return false;
    const uintptr_t nt = base + dos->e_lfanew;
    if (!region(module, nt, sizeof(IMAGE_NT_HEADERS32), false)) return false;
    const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(nt);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        pe->OptionalHeader.AddressOfEntryPoint != 0xFDB60 ||
        pe->OptionalHeader.SizeOfImage != 0x2BE000 || pe->FileHeader.TimeDateStamp != 0x5A6A3130) return false;
    return true;
}

bool resolveCache(HMODULE module, NativeCache& cache) {
    if (!verifiedDl(module)) return false;
    const uintptr_t base = reinterpret_cast<uintptr_t>(module);

    // Complete DL-1 native append function. Absolute operand addresses are checked
    // against the relocated image, including all five entries and the count store.
    uint8_t append[] = {
        0x8b,0x44,0x24,0x14,0x8b,0x4c,0x24,0x10,0x8b,0x54,0x24,0x0c,0x56,0x8b,0x74,0x24,0x08,
        0x50,0x8b,0x44,0x24,0x10,0x51,0x52,0x50,0x56,0xe8,0xe1,0xf9,0xff,0xff,
        0x8b,0x0d,0,0,0,0,0x8b,0x54,0x24,0x20,0x8d,0x04,0x89,0xc1,0xe0,0x02,0x89,0xb0,0,0,0,0,
        0x89,0x90,0,0,0,0,0x8b,0x54,0x24,0x24,0x89,0x90,0,0,0,0,0x8b,0x54,0x24,0x28,0x83,0xc4,0x14,
        0x89,0x90,0,0,0,0,0x8b,0x54,0x24,0x18,0x41,0x89,0x90,0,0,0,0,0x89,0x0d,0,0,0,0,0x5e,0xc3
    };
    static_assert(sizeof(append) == 101);
    const uint32_t countAddress = static_cast<uint32_t>(base + 0x18dc18);
    const uint32_t arrayAddress = static_cast<uint32_t>(base + 0x188df8);
    static_assert(0x18dc18 - 0x188df8 == capacity * sizeof(Removal));
    auto put = [&](size_t offset, uint32_t value) { std::memcpy(append + offset, &value, 4); };
    put(33, countAddress);
    put(49, arrayAddress);
    put(55, arrayAddress + 4);
    put(65, arrayAddress + 8);
    put(78, arrayAddress + 12);
    put(89, arrayAddress + 16);
    put(95, countAddress);
    if (!equals(module, base + 0x9d210, append, sizeof(append)) ||
        !region(module, arrayAddress, sizeof(Removal) * capacity, false) ||
        !region(module, countAddress, sizeof(int32_t), false)) return false;
    cache = {reinterpret_cast<const int32_t*>(countAddress), reinterpret_cast<const Removal*>(arrayAddress),
        base + 0x9d22f, {}};
    std::memcpy(cache.original.data(), append + 31, cache.original.size());
    return true;
}

// RenderWare's generic interpolator writes two keyframe pointers over each
// private GTA anim-blend frame. The latter stores animation data in that space.
// Skip only this incompatible header loop for GTA's registered scheme 0x253F2FB.
// Source: RenderWare rtanim.cpp and the GTA 1.0 US registration at 0x4D6185.
constexpr uintptr_t pedSite = 0x7cd613;
constexpr uintptr_t pedResume = 0x7cd619;
constexpr uintptr_t pedSkip = 0x7cd643;
uintptr_t pedResumeAddress = pedResume, pedSkipAddress = pedSkip;
constexpr Bytes pedOriginal{0x8b,0x7e,0x2c,0x8b,0x46,0x28};

__declspec(naked) void pedHook() {
    __asm {
        mov eax, [ebx]
        cmp dword ptr [eax], 253F2FBh
        je skipHeaders
        mov edi, [esi + 2Ch]
        mov eax, [esi + 28h]
        jmp dword ptr [pedResumeAddress]
    skipHeaders:
        jmp dword ptr [pedSkipAddress]
    }
}

bool supportedGame(HMODULE game) {
    if (reinterpret_cast<uintptr_t>(game) != 0x400000 || !region(game, 0x401000, 4, true)) return false;
    const auto entry = *reinterpret_cast<const uint32_t*>(0x401000);
    return entry == 0x16197be9 || entry == 0x53ec8b55;
}

bool resolvePed(HMODULE game) {
    if (!supportedGame(game)) return false;
    const uint8_t registration[] = {0xc7,0x44,0x24,0x04,0xfb,0xf2,0x53,0x02,
        0xc7,0x44,0x24,0x08,0x1c,0,0,0,0xc7,0x44,0x24,0x0c,0x24,0,0,0};
    const uint8_t routine[] = {
        0x53,0x8b,0x5c,0x24,0x0c,0x55,0x56,0x8b,0x74,0x24,0x10,0x57,0x33,0xff,0x89,0x1e,0x89,0x7e,0x04,
        0x8b,0x03,0x8b,0x48,0x04,0x89,0x4e,0x24,0x8b,0x50,0x08,0x89,0x56,0x28,0x8b,0x48,0x0c,0x89,0x4e,0x3c,
        0x8b,0x50,0x10,0x89,0x56,0x40,0x8b,0x48,0x14,0x89,0x4e,0x44,0x8b,0x4e,0x2c,0x8b,0x50,0x18,0x3b,0xcf,
        0x89,0x56,0x48,0x7e,0x33,0x8b,0x46,0x28,0x03,0xcf,0x0f,0xaf,0xc8,0x0f,0xaf,0xc7,0x8b,0x53,0x10,0x8b,0x6b,0x14,
        0x55,0x03,0xca,0x6a,0x00,0x03,0xc2,0x51,0x50,0x8b,0x46,0x24,0x0f,0xaf,0xc7,0x8d,0x4c,0x30,0x4c,0x51,
        0xff,0x56,0x44,0x8b,0x4e,0x2c,0x83,0xc4,0x14,0x47,0x3b,0xf9,0x7c,0xcd,
        0x8b,0x7e,0x2c,0x8b,0x46,0x28,0x0f,0xaf,0xc7,0x8b,0x53,0x10,0x33,0xed,0x03,0xc2,0x8d,0x4e,0x4c,0x85,0xff,
        0x7e,0x19,0x89,0x11,0x89,0x41,0x04,0x8b,0x7e,0x24,0x03,0xcf,0x8b,0x7e,0x28,0x03,0xd7,0x03,0xc7,0x8b,0x7e,0x2c,
        0x45,0x3b,0xef,0x7c,0xe7,0x8b,0x56,0x2c,0x8b,0x43,0x10,0x0f,0xaf,0x56,0x28,0x5f,0x8d,0x0c,0x50,0xb8,0x01,0,0,0,
        0x89,0x4e,0x08,0x5e,0x5d,0x5b,0xc3};
    static_assert(sizeof(routine) == 189);
    return equals(game, 0x4d6185, registration, sizeof(registration)) &&
        equals(game, 0x7cd5a0, routine, sizeof(routine));
}

// Suppress only actual draws of local attachments while a scoped camera is active.
// Callback restoration happens within the same object render event.
RpAtomic* ignoreDraw(RpAtomic* atomic) { return atomic; }

class AtomicMask {
    struct Entry {
        RpAtomic* atomic;
        RpAtomicCallBackRender original;
    };
    std::array<Entry, 128> entries_{};
    size_t count_ = 0;
    void* owner_ = nullptr;
    unsigned depth_ = 0;

    bool remember(RpAtomic* atomic) {
        if (!atomic || count_ == entries_.size() || !atomic->renderCallBack) return false;
        entries_[count_++] = {atomic, atomic->renderCallBack};
        return true;
    }

public:
    void restore() {
        for (size_t i = 0; i < count_; ++i) {
            const auto& entry = entries_[i];
            __try {
                if (entry.atomic->renderCallBack == ignoreDraw) entry.atomic->renderCallBack = entry.original;
            } __except(EXCEPTION_EXECUTE_HANDLER) {}
        }
        count_ = 0;
        owner_ = nullptr;
        depth_ = 0;
    }

    void hide(void* entity, RwObject* rw) {
        if (!entity || !rw) return;
        if (owner_) {
            if (owner_ == entity) ++depth_;
            return;
        }
        __try {
            if (rw->type == rpATOMIC) {
                if (!remember(reinterpret_cast<RpAtomic*>(rw))) { count_ = 0; return; }
            } else if (rw->type == rpCLUMP) {
                const auto head = &reinterpret_cast<RpClump*>(rw)->atomicList.link;
                for (auto link = head->next; link != head; link = link->next) {
                    if (!link || !remember(reinterpret_cast<RpAtomic*>(
                        reinterpret_cast<char*>(link) - offsetof(RpAtomic, inClumpLink)))) {
                        count_ = 0;
                        return;
                    }
                }
            } else return;

            owner_ = entity;
            depth_ = 1;
            for (size_t i = 0; i < count_; ++i) entries_[i].atomic->renderCallBack = ignoreDraw;
        } __except(EXCEPTION_EXECUTE_HANDLER) { restore(); }
    }

    void finish(void* entity) {
        if (entity && owner_ == entity && --depth_ == 0) restore();
    }
};

bool scopedCamera(unsigned short mode) {
    // Plugin-SDK eCamMode: sniper, rocket launchers and camera view.
    switch (mode) {
        case 0x07: case 0x08: case 0x27: case 0x28: case 0x2e: case 0x33: case 0x34: return true;
        default: return false;
    }
}

bool shouldHideObject(HMODULE samp, void* entity) {
    using namespace sampapi::v03dl;
    constexpr uintptr_t camera = 0xB6F028; // TheCamera
    constexpr uintptr_t cameraArray = camera + 0x174; // CCamera::m_aCams
    constexpr uintptr_t activeCamera = camera + 0x59; // CCamera::m_nActiveCam
    constexpr uintptr_t gameRef = 0x2ACA3C; // DL-1 CGame::RefGame
    if (!entity || !samp || !region(samp, reinterpret_cast<uintptr_t>(samp) + gameRef, 4, false)) return false;
    __try {
        const auto game = *reinterpret_cast<CGame* const*>(reinterpret_cast<uintptr_t>(samp) + gameRef);
        if (!game || !game->m_pPlayerPed || !game->m_pPlayerPed->m_pGamePed) return false;
        const unsigned camIndex = *reinterpret_cast<const uint8_t*>(activeCamera);
        if (camIndex >= 3) return false;
        const uintptr_t cam = cameraArray + camIndex * 0x238; // sizeof(CCam)
        const auto mode = *reinterpret_cast<const uint16_t*>(cam + 0xC); // CCam::m_nMode
        const auto target = *reinterpret_cast<void* const*>(cam + 0x21C); // CCam::m_pCamTargetEntity
        const auto player = game->m_pPlayerPed;
        if (!scopedCamera(mode) || target != player->m_pGamePed) return false;
        for (int i = 0; i < sampapi::v03dl::CPed::MAX_ACCESSORIES; ++i) {
            const auto object = player->m_accessories.m_pObject[i];
            if (player->m_accessories.m_bNotEmpty[i] && object && object->m_pGameEntity == entity) return true;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

AtomicMask attachmentMask;
HMODULE attachmentModule = nullptr;
bool fixAttachments = false;
Jump building, ped;
bool improveRemoval = false, betterRemoval = false, fixPed = false;
bool attemptedBuilding = false, attemptedPed = false;

}

void configure(const std::filesystem::path& ini) {
    shutdown();
    improveRemoval = option(ini, L"Enhancements", L"ImprovedBuildingRemoval");
    betterRemoval = option(ini, L"Enhancements", L"BetterBuildingRemoval");
    fixPed = option(ini, L"Fixes", L"PedArtifactFix");
    fixAttachments = option(ini, L"Fixes", L"AttachedObjectFix");
}

void tick(const char* version) {
    if (!version || !*version || GetModuleHandleW(L"codsmp.asi")) return;
    if (fixAttachments && !attachmentModule && std::strcmp(version, "0.3.DL-1") == 0) {
        const auto module = GetModuleHandleW(L"samp.dll");
        if (verifiedDl(module) && supportedGame(GetModuleHandleW(nullptr))) attachmentModule = module;
    }
    if ((improveRemoval || betterRemoval) && !attemptedBuilding && std::strcmp(version, "0.3.DL-1") == 0) {
        attemptedBuilding = true;
        const auto module = GetModuleHandleW(L"samp.dll");
        NativeCache cache{};
        if (resolveCache(module, cache)) {
            nativeCount = cache.count;
            nativeRemovals = cache.data;
            removeDuplicates = betterRemoval;
            removalResume = cache.append + cache.original.size();
            building.install(module, cache.append, cache.original, reinterpret_cast<uintptr_t>(buildingHook));
        }
    }
    if (fixPed && !attemptedPed) {
        attemptedPed = true;
        const auto game = GetModuleHandleW(nullptr);
        if (resolvePed(game)) ped.install(game, pedSite, pedOriginal, reinterpret_cast<uintptr_t>(pedHook));
    }
}

void beforeObject(void* entity) {
    if (!attachmentModule || attachmentModule != GetModuleHandleW(L"samp.dll") ||
        !shouldHideObject(attachmentModule, entity)) return;
    __try {
        auto rw = *reinterpret_cast<RwObject**>(static_cast<char*>(entity) + 0x18); // CEntity::m_pRwObject
        attachmentMask.hide(entity, rw);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}

void afterObject(void* entity) { attachmentMask.finish(entity); }

void shutdown() {
    attachmentMask.restore();
    attachmentModule = nullptr;
    building.restore();
    ped.restore();
    attemptedBuilding = attemptedPed = false;
}

}
