#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include "chatui.hpp"

#include "sampapi/0.3.DL-1/CChat.h"
#include "sampapi/0.3.DL-1/CInput.h"
#include "sampapi/0.3.DL-1/CDialog.h"
#include "sampapi/0.3.DL-1/CScoreboard.h"
#include "sampapi/0.3.DL-1/CConfig.h"
#include "sampapi/0.3.7-R1/CChat.h"
#include "sampapi/0.3.7-R1/CConfig.h"
#include "sampapi/0.3.7-R3-1/CChat.h"
#include "sampapi/0.3.7-R3-1/CConfig.h"
#include "sampapi/0.3.7-R5-1/CChat.h"
#include "sampapi/0.3.7-R5-1/CConfig.h"

namespace syncmp::chatui {
namespace {
using namespace sampapi;
constexpr size_t messageCount = 100;

struct Message {
    int timestamp = 0, type = 0;
    char prefix[28]{}, text[144]{};
    bool operator==(const Message&) const = default;
};
struct Messages {
    void* owner = nullptr;
    size_t count = 0;
    std::array<Message, messageCount> entries{};
    std::array<size_t, messageCount> slots{};
};
Messages previous;
int lastVersion = 0;

enum StyleId { ChatScroll, ChatOutline, ChatText, ChatSelection, ChatBackground,
    ScoreScroll, ScoreSelection, DialogScroll, DialogSelection, DialogOutline,
    DialogText, DialogTextSelection, DialogBackground, StyleCount };
constexpr const wchar_t* sections[StyleCount] = {
    L"ChatScrollBar", L"ChatInputOutline", L"ChatInputText", L"ChatInputTextSelect",
    L"ChatInputBackground", L"ScoreScrollBar", L"ScoreSelect", L"DialogScrollBar",
    L"DialogSelect", L"DialogInputOutline", L"DialogInputText", L"DialogInputTextSelect",
    L"DialogBackground"
};
struct Color { uint32_t mask = 0, value = 0; };
std::array<Color, StyleCount> palette{};
bool customUIColors = false;
bool themeApplied = false;
bool restoreDialogs = false;
bool optimizeChat = false;
uint64_t nextTheme = 0;
Color factionColor{};
std::string factionPrefix;
std::array<unsigned char, messageCount * 300> rawChat{};
size_t rawSize = 0;
void* rawOwner = nullptr;
int rawVersion = 0;

template<auto Ref> bool snapshot(Messages* out) {
    __try {
        auto chat = Ref();
        if (!chat) return false;
        out->owner = chat;
        for (const auto& entry : chat->m_entry) {
            if (entry.m_nType != 2 && entry.m_nType != 4 && entry.m_nType != 8) continue;
            if (!memchr(entry.m_szText, 0, sizeof(entry.m_szText)) ||
                !memchr(entry.m_szPrefix, 0, sizeof(entry.m_szPrefix))) continue;
            if (!entry.m_szText[0] && !entry.m_szPrefix[0]) continue;
            out->slots[out->count] = &entry - chat->m_entry;
            auto& message = out->entries[out->count++];
            message.timestamp = entry.m_timestamp;
            message.type = entry.m_nType;
            memcpy(message.text, entry.m_szText, strlen(entry.m_szText));
            memcpy(message.prefix, entry.m_szPrefix, strlen(entry.m_szPrefix));
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<auto Ref> int capture(Messages* out, int version) {
    __try {
        if (!optimizeChat) return snapshot<Ref>(out) ? 1 : 0;
        auto chat = Ref();
        if (!chat) return 0;
        constexpr size_t bytes = sizeof(chat->m_entry);
        static_assert(bytes <= rawChat.size());
        if (rawSize == bytes && rawOwner == chat && rawVersion == version &&
            memcmp(chat->m_entry, rawChat.data(), bytes) == 0) return 2;
        if (!snapshot<Ref>(out)) return 0;
        memcpy(rawChat.data(), chat->m_entry, bytes);
        rawSize = bytes;
        rawOwner = chat;
        rawVersion = version;
        return 1;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
size_t newStart(const Messages& old, const Messages& current) {
    size_t matching = (std::min)(old.count, current.count);
    for (; matching > 0; --matching) {
        if (std::equal(old.entries.begin() + old.count - matching,
            old.entries.begin() + old.count, current.entries.begin())) break;
    }
    return matching;
}
std::string utf8(const char* input) {
    if (!*input) return {};
    const int len = static_cast<int>(strlen(input));
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input, len, nullptr, 0)) return input;
    const int wideSize = MultiByteToWideChar(CP_ACP, 0, input, len, nullptr, 0);
    if (!wideSize) return {};
    std::wstring wide(wideSize, L'\0');
    MultiByteToWideChar(CP_ACP, 0, input, len, wide.data(), wideSize);
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideSize, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size) WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideSize, result.data(), size, nullptr, nullptr);
    return result;
}
std::string encode(const wchar_t* input, unsigned cp) {
    const int len = static_cast<int>(wcslen(input));
    if (!len) return {};
    const int size = WideCharToMultiByte(cp, 0, input, len, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size) WideCharToMultiByte(cp, 0, input, len, result.data(), size, nullptr, nullptr);
    return result;
}

Color loadColor(const std::filesystem::path& ini, const wchar_t* section) {
    Color result;
    const wchar_t* keys[] = {L"B", L"G", L"R", L"A"};
    for (unsigned i=0; i<4; ++i) {
        wchar_t buffer[24]{};
        if (!GetPrivateProfileStringW(section, keys[i], L"", buffer, 24, ini.c_str())) continue;
        wchar_t* end = nullptr;
        const long n = wcstol(buffer, &end, 10);
        if (end == buffer || *end || n < 0 || n > 255) continue;
        result.mask |= 0xffu << (i*8);
        result.value |= static_cast<uint32_t>(n) << (i*8);
    }
    return result;
}

// The 2018 DL build's DXUT layouts were checked against its own constructors,
// control reset methods and rendering routines. SA-MP-API exposes these as
// opaque pointers, so the native styling is intentionally restricted to DL.
struct SavedColor {
    void* owner = nullptr;
    uint32_t* address = nullptr;
    uint32_t original = 0, applied = 0;
    bool seen = false;
};
std::array<SavedColor, 512> saved{};
template<class T> T& field(void* object, unsigned offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}
bool dlBuild() {
    __try {
        auto module = GetModuleHandleW(L"samp.dll");
        if (!module) return false;
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 64 || dos->e_lfanew > 0x1000) return false;
        auto pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(reinterpret_cast<uintptr_t>(module) + dos->e_lfanew);
        return pe->Signature == IMAGE_NT_SIGNATURE && pe->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
            pe->FileHeader.TimeDateStamp == 0x5A6A3130 && pe->OptionalHeader.AddressOfEntryPoint == 0xFDB60 &&
            pe->OptionalHeader.SizeOfImage == 0x2BE000;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
struct ChatColor {
    uint32_t original = 0, applied = 0;
    bool owned = false;
};
std::array<ChatColor, messageCount> chatColors{};
void updateFaction(const Messages& current, size_t overlap, bool restore) {
    __try {
        auto chat = v03dl::RefChat();
        if (!chat || chat != current.owner) return;
        std::array<ChatColor, messageCount> next{};
        for (size_t i=0; i<current.count; ++i) {
            const auto& message = current.entries[i];
            auto& native = chat->m_entry[current.slots[i]];
            auto& color = next[i];
            if (i<overlap) color = chatColors[previous.count-overlap+i];
            if (color.owned && native.m_textColor != color.applied) color = {};
            const bool faction = !restore && factionColor.mask && !factionPrefix.empty() &&
                (std::string_view(message.text).starts_with(factionPrefix) ||
                    std::string_view(message.prefix).starts_with(factionPrefix));
            if (faction) {
                if (!color.owned) color.original = native.m_textColor;
                color.applied = (color.original & ~factionColor.mask) | factionColor.value;
                color.owned = true;
                if (native.m_textColor != color.applied) {
                    native.m_textColor = color.applied;
                    chat->m_bRedraw = TRUE;
                }
            } else if (color.owned) {
                native.m_textColor = color.original;
                color = {};
                chat->m_bRedraw = TRUE;
            }
        }
        chatColors = next;
    } __except(EXCEPTION_EXECUTE_HANDLER) { chatColors = {}; }
}
struct DialogKey {
    int id = -1, type = -1, count = 0;
    uint64_t contents = 0;
    bool operator==(const DialogKey&) const = default;
};
struct RememberedSelection {
    DialogKey key{};
    int selected = -1;
    uint64_t lastUsed = 0;
};
std::array<RememberedSelection, 64> selections{};
DialogKey activeDialog{};
const void* activeText = nullptr;
const void* firstRow = nullptr;
uint64_t dialogSequence = 0;

bool hashText(uint64_t* hash, const char* value, size_t limit) {
    if (!value) return false;
    const size_t length = strnlen(value,limit);
    if (length == limit) return false;
    for (size_t i=0; i<=length; ++i) {
        *hash ^= static_cast<unsigned char>(value[i]);
        *hash *= 1099511628211ull;
    }
    return true;
}
bool control(void* object, unsigned vtable, unsigned type) {
    return object && field<uintptr_t>(object, 0) == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"samp.dll")) + vtable &&
        field<unsigned>(object, 0x30) == type;
}
void dialogRestore() {
    __try {
        auto dialog = v03dl::RefDialog();
        if (!dialog || !dialog->m_bIsActive || !dialog->m_pDialog ||
            (dialog->m_nType != 2 && dialog->m_nType != 4 && dialog->m_nType != 5)) {
            activeText = firstRow = nullptr;
            activeDialog = {};
            return;
        }
        auto list = dialog->m_pListbox;
        if (!control(list, 0x11D5A0, 8) || field<void*>(list, 0x18) != dialog->m_pDialog ||
            (field<unsigned>(list, 0x13f) & 1)) return;
        const int count = field<int>(list, 0x150);
        auto items = field<void**>(list, 0x14c);
        if (count <= 0 || count > 4096 || !items || !items[0]) return;
        DialogKey key{dialog->m_nId, dialog->m_nType, count, 14695981039346656037ull};
        if (!hashText(&key.contents, dialog->m_szCaption, sizeof(dialog->m_szCaption)) ||
            !hashText(&key.contents, dialog->m_szText, 32768)) return;
        int selected = field<int>(list, 0x143);
        RememberedSelection* match = nullptr;
        RememberedSelection* oldest = &selections[0];
        for (auto& item : selections) {
            if (item.key == key) { match = &item; break; }
            if (item.lastUsed < oldest->lastUsed) oldest = &item;
        }
        const bool opened = key != activeDialog || activeText != dialog->m_szText || firstRow != items[0];
        activeDialog = key;
        activeText = dialog->m_szText;
        firstRow = items[0];
        if (!match) {
            match = oldest;
            *match = {key, -1, 0};
        }
        if (opened && selected <= 0 && match->selected > 0 && match->selected < count) {
            // DL's CDialog::Show calls this same native SelectItem routine.
            // It moves the scroll position and emits selection-change 0x702.
            // The standard dialog handler ignores that event (activation is 0x701).
            const uintptr_t module = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"samp.dll"));
            if (field<uintptr_t>(dialog->m_pDialog, 0x13e) == module + 0xC6B60) {
                reinterpret_cast<void(__thiscall*)(void*,int)>(module + 0x8A470)(list, match->selected);
                selected = field<int>(list, 0x143);
            }
        }
        if (selected >= 0 && selected < count) match->selected = selected;
        match->lastUsed = ++dialogSequence;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        activeDialog = {};
        activeText = firstRow = nullptr;
    }
}
void writeColor(void* owner, uint32_t* address, Color color, bool restore) {
    if (!owner || !address) return;
    SavedColor* match = nullptr;
    SavedColor* empty = nullptr;
    for (auto& item : saved) {
        if (item.owner == owner && item.address == address) { match = &item; break; }
        if (!item.address && !empty) empty = &item;
    }
    if (!match) {
        if (!color.mask || restore || !empty) return;
        match = empty;
        *match = {owner, address, *address, *address, false};
    }
    match->seen = true;
    uint32_t actual = *address;
    // Respect a native reset or another consumer changing the color.
    if (actual != match->applied) match->original = actual;
    if (restore || !color.mask) {
        if (actual == match->applied) *address = match->original;
        *match = {};
    } else {
        match->applied = (match->original & ~color.mask) | color.value;
        if (actual != match->applied) *address = match->applied;
    }
}
void property(void* object, unsigned offset, StyleId style, bool restore) {
    writeColor(object, &field<uint32_t>(object, offset), palette[style], restore);
}
void tint(void* object, unsigned index, StyleId style, bool restore) {
    const unsigned count = field<unsigned>(object, 0x24);
    auto elements = field<void**>(object, 0x20);
    if (!elements || count > 16 || index >= count || !elements[index]) return;
    auto element = elements[index];
    // CDXUTBlendColor::States for normal, disabled, hidden, focus, hover, press.
    // Keep disabled and hidden controls unchanged, including the fade to zero.
    for (unsigned state : {0u,3u,4u,5u})
        writeColor(object, &field<uint32_t>(element, 0x1c + state*4), palette[style], restore);
}
void scrollbar(void* object, StyleId style, bool restore) {
    if (!control(object, 0x11D550, 9)) return;
    for (unsigned i=0; i<4; ++i) tint(object, i, style, restore);
}
void listbox(void* object, StyleId selection, StyleId scroll, bool restore) {
    if (!control(object, 0x11D5A0, 8)) return;
    tint(object, 1, selection, restore);
    scrollbar(static_cast<unsigned char*>(object)+0x5d, scroll, restore);
}
void editbox(void* object, bool dialog, bool restore) {
    if (!control(object, 0x11D640, 7)) return;
    property(object, 0x127, dialog ? DialogText : ChatText, restore);
    property(object, 0x12f, dialog ? DialogTextSelection : ChatSelection, restore);
    const auto outline = dialog ? DialogOutline : ChatOutline;
    // The edit control renders nine elements, center followed by eight borders.
    if (!dialog) tint(object, 0, ChatBackground, restore);
    for (unsigned i=1; i<9; ++i) tint(object, i, outline, restore);
}
void theme(bool restore) {
    __try {
        if (!dlBuild()) return;
        if (auto chat = v03dl::RefChat()) scrollbar(chat->m_pScrollbar, ChatScroll, restore);
        if (auto input = v03dl::RefInputBox()) editbox(input->m_pEditbox, false, restore);
        if (auto score = v03dl::RefScoreboard()) listbox(score->m_pListBox, ScoreSelection, ScoreScroll, restore);
        if (auto dialog = v03dl::RefDialog()) {
            listbox(dialog->m_pListbox, DialogSelection, DialogScroll, restore);
            editbox(dialog->m_pEditbox, true, restore);
            if (dialog->m_pDialog && control(dialog->m_pListbox, 0x11D5A0, 8) &&
                field<void*>(dialog->m_pListbox, 0x18) == dialog->m_pDialog) {
                // Four gradient corners read by CDXUTDialog::OnRender.
                for (unsigned i=0; i<4; ++i) property(dialog->m_pDialog, 0x12a+i*4, DialogBackground, restore);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void applyTheme(bool restore = false) {
    restore = restore || !customUIColors;
    if (restore && !themeApplied) return;
    for (auto& c : saved) c.seen = false;
    theme(restore);
    // A rebuilt control can invalidate pointers. Drop records that were not
    // located through the current native objects; never dereference them.
    for (auto& c : saved) if (!c.seen || restore) c = {};
    themeApplied = !restore;
}

int CALLBACK fontFound(const LOGFONTA*, const TEXTMETRICA*, DWORD, LPARAM data) {
    *reinterpret_cast<bool*>(data) = true;
    return 0;
}
bool installedFont(const char* face) {
    if (!face || !*face || strnlen(face, LF_FACESIZE) == LF_FACESIZE) return false;
    LOGFONTA desc{};
    desc.lfCharSet = DEFAULT_CHARSET;
    strcpy_s(desc.lfFaceName, face);
    HDC screen = GetDC(nullptr);
    if (!screen) return false;
    bool found = false;
    EnumFontFamiliesExA(screen, &desc, fontFound, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, screen);
    return found;
}
template<auto RefConfig, auto RefChat> bool setFont(const char* face) {
    __try {
        auto chat = RefChat();
        auto config = RefConfig();
        if (!chat || !config || !chat->m_pFontRenderer || !chat->m_pDevice ||
            FAILED(chat->m_pDevice->TestCooperativeLevel())) return false;
        if (!config->WriteStringValue("fontface", face)) return false;
        chat->m_pFontRenderer->Reset();
        chat->RecalcFontSize();
        chat->m_bRedraw = TRUE;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}

void configure(const std::filesystem::path& ini) {
    const auto path = std::filesystem::absolute(ini);
    wchar_t enabled[16]{};
    // Older INIs contain a cyan example palette even if no theme was requested.
    // Preserve custom values but leave the native DL controls alone by default.
    GetPrivateProfileStringW(L"General", L"CustomUIColors", L"false", enabled, 16, path.c_str());
    customUIColors = _wcsicmp(enabled, L"true") == 0 || wcscmp(enabled, L"1") == 0;
    for (unsigned i=0; i<StyleCount; ++i)
        palette[i] = customUIColors ? loadColor(path, sections[i]) : Color{};
    GetPrivateProfileStringW(L"General", L"DialogRestore", L"false", enabled, 16, path.c_str());
    restoreDialogs = _wcsicmp(enabled, L"true") == 0 || wcscmp(enabled, L"1") == 0;
    GetPrivateProfileStringW(L"Enhancements", L"ChatOptimization", L"false", enabled, 16, path.c_str());
    optimizeChat = _wcsicmp(enabled, L"true") == 0 || wcscmp(enabled, L"1") == 0;
    rawSize = 0;
    nextTheme = 0;
    // No universal faction message format exists. Require a server-specific prefix.
    wchar_t prefix[128]{};
    GetPrivateProfileStringW(L"FactionChat", L"Prefix", L"", prefix, 128, path.c_str());
    factionPrefix = encode(prefix, CP_ACP);
    factionColor = loadColor(path, L"FactionChat");
    if (!restoreDialogs) {
        selections = {};
        activeDialog = {};
        activeText = firstRow = nullptr;
    }
}
void tick(const char* version, void(*line)(std::string_view)) {
    if (!version || !*version) return;
    Messages current;
    int captured = 0;
    int selectedVersion = 0;
    if (strcmp(version, "0.3.DL-1") == 0) {
        selectedVersion = 1;
        captured = capture<v03dl::RefChat>(&current, selectedVersion);
        if (dlBuild()) {
            const uint64_t now = GetTickCount64();
            if ((customUIColors || themeApplied) && (!optimizeChat || now >= nextTheme)) {
                applyTheme();
                nextTheme = now + 200;
            }
            if (restoreDialogs) dialogRestore();
        }
    } else if (strcmp(version, "0.3.7-R1") == 0) { selectedVersion = 2; captured = capture<v037r1::RefChat>(&current, selectedVersion); }
    else if (strcmp(version, "0.3.7-R3-1") == 0) { selectedVersion = 3; captured = capture<v037r3::RefChat>(&current, selectedVersion); }
    else if (strcmp(version, "0.3.7-R5-1") == 0) { selectedVersion = 4; captured = capture<v037r5::RefChat>(&current, selectedVersion); }
    if (captured != 1) return;
    const bool same = lastVersion == selectedVersion && previous.owner == current.owner;
    const size_t begin = same ? newStart(previous, current) : current.count;
    if (selectedVersion == 1 && dlBuild()) updateFaction(current, same ? begin : 0, false);
    previous = current;
    lastVersion = selectedVersion;
    if (!line) return;
    for (size_t i=begin; i<current.count; ++i) {
        const auto& entry = current.entries[i];
        std::string result = utf8(entry.prefix);
        if (!result.empty() && result.back() != ' ' && entry.text[0]) result += " ";
        result += utf8(entry.text);
        line(result);
    }
}
bool font(const char* face, const char* version) {
    if (!version || !installedFont(face)) return false;
    if (strcmp(version, "0.3.DL-1") == 0 && dlBuild()) return setFont<v03dl::RefConfig,v03dl::RefChat>(face);
    if (strcmp(version, "0.3.7-R1") == 0) return setFont<v037r1::RefConfig,v037r1::RefChat>(face);
    if (strcmp(version, "0.3.7-R3-1") == 0) return setFont<v037r3::RefConfig,v037r3::RefChat>(face);
    if (strcmp(version, "0.3.7-R5-1") == 0) return setFont<v037r5::RefConfig,v037r5::RefChat>(face);
    return false;
}
void shutdown() {
    if (lastVersion == 1) {
        applyTheme(true);
        Messages current;
        if (dlBuild() && snapshot<v03dl::RefChat>(&current) && current.owner == previous.owner)
            updateFaction(current, newStart(previous, current), true);
    }
    lastVersion = 0;
    rawOwner = nullptr;
    rawSize = 0;
    rawVersion = 0;
    nextTheme = 0;
    previous = {};
    chatColors = {};
    selections = {};
    dialogSequence = 0;
    activeDialog = {};
    activeText = firstRow = nullptr;
}
}
