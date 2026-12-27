#include "gameplay.hpp"

#include <windows.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <optional>

namespace syncmp::gameplay {
namespace {

struct Options {
    bool frameDelay = false;
    bool consistentMouseAxis = false;
    bool betterF10Hiding = false;
    int frameLimit = 60;
    std::optional<bool> hudScaleFix;
};

// Plugin-SDK GTA SA 1.0 US. These addresses refer to data in the executable.
constexpr uintptr_t mouseVertical = 0xB6EC18; // CCamera::m_fMouseAccelVertical
constexpr uintptr_t mouseHorizontal = 0xB6EC1C; // CCamera::m_fMouseAccelHorzntal
constexpr uintptr_t gameState = 0xC8D4C0; // gGameState
constexpr uintptr_t codePause = 0xB7CB48; // CTimer::m_CodePause
constexpr uintptr_t userPause = 0xB7CB49; // CTimer::m_UserPause
constexpr uintptr_t frontendActive = 0xBA67A4; // FrontEndMenuManager + 0x5C
constexpr uintptr_t hudPreference = 0xBA6769; // FrontEndMenuManager::m_bPrefsShowHud
constexpr uintptr_t radarPreference = 0xBA676C; // FrontEndMenuManager::m_nPrefsRadarMode

bool moduleRange(HMODULE module, uintptr_t address, size_t size, bool writable = false) {
    MEMORY_BASIC_INFORMATION region{};
    if (!module || !VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region))) return false;
    if (region.State != MEM_COMMIT || region.AllocationBase != module ||
        (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto access = region.Protect & 0xFF;
    if (writable && access != PAGE_READWRITE && access != PAGE_WRITECOPY) return false;
    if (!writable && access == PAGE_EXECUTE) return false;
    const auto offset = address - reinterpret_cast<uintptr_t>(region.BaseAddress);
    return offset <= region.RegionSize && size <= region.RegionSize - offset;
}

template<class T>
T* gameData(uintptr_t address) {
    const auto module = GetModuleHandleW(nullptr);
    if (reinterpret_cast<uintptr_t>(module) != 0x400000 || !moduleRange(module, address, sizeof(T), true)) return nullptr;
    return reinterpret_cast<T*>(address);
}

bool supportedExecutable() {
    // Both supported 1.0 US editions share the native data layout.
    const auto module = GetModuleHandleW(nullptr);
    if (reinterpret_cast<uintptr_t>(module) != 0x400000) return false;
    const auto entry = reinterpret_cast<const uint32_t*>(0x401000);
    if (!moduleRange(module, reinterpret_cast<uintptr_t>(entry), sizeof(uint32_t))) return false;
    return *entry == 0x16197be9 || *entry == 0x53ec8b55;
}

bool activeModule(const wchar_t* module) {
    return GetModuleHandleW(module) != nullptr;
}

std::optional<bool> readSetting(const std::filesystem::path& ini, const wchar_t* section, const wchar_t* key) {
    wchar_t data[32]{};
    GetPrivateProfileStringW(section, key, L"", data, 32, ini.c_str());
    auto value = data;
    while (std::iswspace(*value)) ++value;
    auto end = value;
    while (*end && !std::iswspace(*end) && *end != L';' && *end != L'#') ++end;
    *end = L'\0';
    if (_wcsicmp(value, L"true") == 0 || std::wcscmp(value, L"1") == 0) return true;
    if (_wcsicmp(value, L"false") == 0 || std::wcscmp(value, L"0") == 0) return false;
    return std::nullopt;
}

bool readBool(const std::filesystem::path& ini, const wchar_t* section, const wchar_t* key) {
    return readSetting(ini, section, key).value_or(false);
}

int readLimit(const std::filesystem::path& ini) {
    wchar_t data[32]{};
    GetPrivateProfileStringW(L"FPS", L"FrameLimit", L"60", data, 32, ini.c_str());
    wchar_t* end = nullptr;
    const long value = std::wcstol(data, &end, 10);
    if (end == data) return 60;
    while (std::iswspace(*end)) ++end;
    if (*end && *end != L';' && *end != L'#') return 60;
    if (value == 0) return 0;
    if (value < 20 || value > 240) return 60;
    return static_cast<int>(value);
}

// Restore the previous vertical sensitivity only if it is still the value we set.
class MouseAxis {
    float before_ = 0.0f;
    float last_ = 0.0f;
    bool ownsValue_ = false;

    static bool valid(float value) {
        return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
    }

public:
    void update(float& vertical, const float horizontal) {
        if (!valid(vertical) || !valid(horizontal)) return;
        if (ownsValue_ && vertical != last_) ownsValue_ = false;
        if (vertical == horizontal) return;
        if (!ownsValue_) before_ = vertical;
        vertical = horizontal;
        last_ = horizontal;
        ownsValue_ = true;
    }

    void restore(float* vertical) {
        if (ownsValue_ && vertical && *vertical == last_) *vertical = before_;
        ownsValue_ = false;
    }
};

// Hide local preferences for the HUD draw pass only. Scripting and network
// visibility flags are untouched and the temporary values cannot be saved to disk.
class HudVisibility {
    bool* hud_ = nullptr;
    int* radar_ = nullptr;
    bool oldHud_ = false;
    int oldRadar_ = 0;
    unsigned depth_ = 0;

public:
    void hide(bool* hud, int* radar) {
        if (depth_) {
            ++depth_;
            return;
        }
        if (!hud || !radar || *radar < 0 || *radar > 2) return;
        hud_ = hud;
        radar_ = radar;
        oldHud_ = *hud;
        oldRadar_ = *radar;
        *hud = false;
        *radar = 2; // Off in the native radar preference (0 = Map, 1 = Blips).
        depth_ = 1;
    }

    void restore() {
        if (!depth_) return;
        if (!*hud_) *hud_ = oldHud_;
        if (*radar_ == 2) *radar_ = oldRadar_;
        hud_ = nullptr;
        radar_ = nullptr;
        depth_ = 0;
    }

    void end() {
        if (depth_ > 1) {
            --depth_;
            return;
        }
        restore();
    }
};

// The SA-MP native /hudscalefix command toggles a local rendering preference.
// Resolve only that specific writable byte from a verified native toggle function.
uint8_t* resolveHudScale(HMODULE module) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(module);
    if (!moduleRange(module, base, sizeof(IMAGE_DOS_HEADER))) return nullptr;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 64 || dos->e_lfanew > 0x1000) return nullptr;
    const uintptr_t ntAddress = base + dos->e_lfanew;
    if (!moduleRange(module, ntAddress, sizeof(IMAGE_NT_HEADERS32))) return nullptr;
    const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(ntAddress);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return nullptr;

    uintptr_t nativeCommand = 0;
    switch (pe->OptionalHeader.AddressOfEntryPoint) {
    case 0xFDB60: // SA-MP 0.3.DL-1, confirmed in the native client.
        if (pe->OptionalHeader.SizeOfImage != 0x2BE000 || pe->FileHeader.TimeDateStamp != 0x5A6A3130) return nullptr;
        nativeCommand = base + 0x682E0;
        break;
    case 0xCC4D0: nativeCommand = base + 0x68100; break; // SDK 0.3.7-R3-1
    case 0xCBC90: nativeCommand = base + 0x68870; break; // SDK 0.3.7-R5-1
    default: return nullptr;
    }
    if (!moduleRange(module, nativeCommand, 16)) return nullptr;
    const auto code = reinterpret_cast<const uint8_t*>(nativeCommand);
    // MOV AL,[flag]; TEST AL,AL; SETE AL; MOV [flag],AL; RET.
    const uint8_t middle[] = {0x84, 0xC0, 0x0F, 0x94, 0xC0, 0xA2};
    if (code[0] != 0xA0 || std::memcmp(code + 5, middle, sizeof(middle)) != 0 || code[15] != 0xC3) return nullptr;
    uint32_t readAddress = 0, writeAddress = 0;
    std::memcpy(&readAddress, code + 1, sizeof(readAddress));
    std::memcpy(&writeAddress, code + 11, sizeof(writeAddress));
    if (readAddress != writeAddress || !moduleRange(module, writeAddress, 1, true)) return nullptr;
    const auto flag = reinterpret_cast<uint8_t*>(writeAddress);
    return *flag <= 1 ? flag : nullptr;
}

class HudScaleSetting {
    HMODULE module_ = nullptr;
    uint8_t* flag_ = nullptr;
    uint8_t before_ = 0;
    uint8_t mine_ = 0;

public:
    void update(const std::optional<bool> desired) {
        if (!desired) return;
        const auto module = GetModuleHandleW(L"samp.dll");
        if (module == module_) return;
        restore();
        module_ = module;
        auto flag = resolveHudScale(module);
        if (!flag || *flag == static_cast<uint8_t>(*desired)) return;
        flag_ = flag;
        before_ = *flag;
        mine_ = static_cast<uint8_t>(*desired);
        *flag_ = mine_;
    }

    void restore() {
        if (flag_ && module_ == GetModuleHandleW(L"samp.dll") && resolveHudScale(module_) == flag_ && *flag_ == mine_) {
            *flag_ = before_;
        }
        flag_ = nullptr;
        module_ = nullptr;
    }
};

// Pacing uses only an owned waitable timer, leaving the native limiter intact.
class FramePacer {
    using Clock = std::chrono::steady_clock;
    Clock::time_point previous_{};
    HANDLE timer_ = nullptr;

    void pauseFor(Clock::duration duration) {
        const auto remaining = std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
        if (remaining <= 0) return;
        if (!timer_) {
            // High-resolution waitable timers were introduced in Windows 10 1803.
            timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002, TIMER_MODIFY_STATE | SYNCHRONIZE);
            if (!timer_) timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        }
        LARGE_INTEGER due{};
        due.QuadPart = -((remaining + 99) / 100); // relative 100 ns units
        if (timer_ && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
            if (WaitForSingleObject(timer_, 100) == WAIT_OBJECT_0) return;
        } else {
            Sleep(static_cast<DWORD>((remaining + 999999) / 1000000));
        }
    }

public:
    ~FramePacer() { reset(); }

    void tick(int fps) {
        const auto now = Clock::now();
        if (previous_ != Clock::time_point{}) {
            const auto period = std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(1.0 / fps));
            pauseFor(previous_ + period - now);
        }
        previous_ = Clock::now();
    }

    void reset() {
        previous_ = {};
        if (timer_) {
            CloseHandle(timer_);
            timer_ = nullptr;
        }
    }
};

Options options;
FramePacer pacer;
MouseAxis mouse;
HudVisibility hud;
HudScaleSetting scale;
bool supported = false;

bool inGame() {
    const auto state = gameData<int>(gameState);
    const auto paused = gameData<bool>(codePause);
    const auto menuPause = gameData<bool>(userPause);
    const auto menu = gameData<bool>(frontendActive);
    return state && paused && menuPause && menu && *state == 9 && !*paused && !*menuPause && !*menu;
}

void restoreMouse() {
    if (supported) mouse.restore(gameData<float>(mouseVertical));
}

}

void configure(const std::filesystem::path& ini) {
    shutdown();
    options.frameDelay = readBool(ini, L"FPS", L"FrameDelay");
    options.frameLimit = readLimit(ini);
    options.consistentMouseAxis = readBool(ini, L"Enhancements", L"ConsistentMouseAxis");
    options.betterF10Hiding = readBool(ini, L"Enhancements", L"BetterF10Hiding");
    options.hudScaleFix = readSetting(ini, L"Fixes", L"HudscaleFix");
    supported = supportedExecutable();
    if (supported) scale.update(options.hudScaleFix);
}

void tick() {
    if (!supported) return;
    hud.restore();
    scale.update(options.hudScaleFix);
    if ((!options.frameDelay && !options.consistentMouseAxis) || !inGame()) {
        pacer.reset();
        restoreMouse();
        return;
    }

    if (options.consistentMouseAxis && !activeModule(L"sensfix.asi") && !activeModule(L"AimSensibility.SA.asi")) {
        const auto vertical = gameData<float>(mouseVertical);
        const auto horizontal = gameData<float>(mouseHorizontal);
        if (vertical && horizontal) mouse.update(*vertical, *horizontal);
    } else {
        restoreMouse();
    }

    if (options.frameDelay && options.frameLimit > 0 && !activeModule(L"FPSfix.asi")) {
        pacer.tick(options.frameLimit);
    } else {
        pacer.reset();
    }
}

bool f10Hidden(bool connected) {
    if (!supported || !options.betterF10Hiding || !connected || !inGame() ||
        !(GetAsyncKeyState(VK_F10) & 0x8000)) return false;
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    return owner == GetCurrentProcessId();
}

bool hudScaleAvailable() {
    return supported && resolveHudScale(GetModuleHandleW(L"samp.dll"));
}

void beforeHud(bool connected) {
    if (f10Hidden(connected)) hud.hide(gameData<bool>(hudPreference), gameData<int>(radarPreference));
}

void afterHud() {
    hud.end();
}

void shutdown() {
    hud.restore();
    scale.restore();
    restoreMouse();
    pacer.reset();
    options = {};
    supported = false;
}

}
