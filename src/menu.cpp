#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <d3d9.h>

#include "menu.hpp"
#include "animation_search.hpp"
#include "anim_preview.hpp"
#include <fstream>
#include "street_art.hpp"
#include "dialogue_font.hpp"
#include "startup.hpp"
#include "client.hpp"
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/backends/imgui_impl_dx9.h"
#include "../vendor/imgui/backends/imgui_impl_win32.h"
#include "Events.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <limits>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdi32.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace ui {
namespace {

enum Page { Library, Characters, Cars, Weapons, Accessories, Animations, Packs, Performance, Settings };
constexpr const char* titles[] = {"Biblioteca", "Personajes", "Autos", "Armas", "Accesorios", "Animaciones", "Paquetes", "Rendimiento", "Configuración"};
constexpr const char* categories[] = {"", "skins", "vehicles", "weapons", "accessories"};
constexpr ImU32 bg = IM_COL32(16,16,24,255);
constexpr ImU32 panel = IM_COL32(25,25,37,255);
constexpr ImU32 border = IM_COL32(51,50,69,255);
constexpr ImU32 text = IM_COL32(247,246,255,255);
constexpr ImU32 muted = IM_COL32(177,175,198,255);
constexpr ImU32 accent = street::violet;
constexpr ImU32 green = IM_COL32(94,221,179,255);
constexpr ImU32 amber = IM_COL32(245,187,104,255);
constexpr ImU32 black = street::ink;
constexpr ImU32 hoverFill = IM_COL32(42,41,59,255);
constexpr ImU32 selectedFill = IM_COL32(56,44,91,255);
constexpr ImU32 action = IM_COL32(106,77,210,255);
street::Scene streetScene;
bool gameTypeface=false;
constexpr char signature[] = "By tokyo tears";

struct Pending { std::string verb; Item item; };
std::vector<Pending> pending;
Page page = Library;
char search[128]{};
bool ready = false;
bool visible = false;
bool requestOpen = false;
bool lost = false;
bool registered = false;
HWND window = nullptr;
IDirect3DDevice9* device = nullptr;
ImGuiContext* context = nullptr;
IDirect3DTexture9* reference = nullptr;
std::string referenceName;
std::string editKey;
Item editItem;
Item removing;
bool askRemove = false;
Item installing;
bool askInstall = false;
struct PackForm {
    std::string nick, cover;
    std::set<std::string> keys;
    char name[481]{}, author[481]{}, version[257]{"1.0.0"};
} packForm;
std::optional<PackDraft> pendingExport;
bool ignoreHotkeyUp = false;
bool menuKeyDown = false;
bool previewPending = false;
float density = 1.f;
ImFont* regular = nullptr;
ImFont* strong = nullptr;
ImFont* display = nullptr;

enum IniKind { IniBoolean, IniNumber, IniText };
struct IniEntry {
    std::wstring section, key, original;
    std::string value;
    IniKind kind = IniText;
};
std::vector<IniEntry> iniEntries;
std::wstring iniPath;
WIN32_FILE_ATTRIBUTE_DATA iniReadStamp{};
bool iniExists = false;
bool iniLoaded = false;
std::string iniStatus;

std::string utf8(const std::wstring& source) {
    if (source.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, source.data(), static_cast<int>(source.size()), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(size), '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, source.data(), static_cast<int>(source.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring wide(const std::string& source) {
    if (source.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), nullptr, 0);
    std::wstring result(static_cast<size_t>(size), L'\0');
    if (size > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(), static_cast<int>(source.size()), result.data(), size);
    return result;
}

float s(float value) { return value * density; }
ImVec2 v(float x, float y) { return {s(x), s(y)}; }
ImVec4 rgba(ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); }
ImVec2 offset(const ImVec2& p, float x, float y) { return {p.x + s(x), p.y + s(y)}; }

void enqueue(const char* verb, const Item& item = {}) {
    pending.push_back({verb, item});
}

void smallText(const char* value, ImU32 color = muted) {
    ImGui::TextColored(rgba(color), "%s", value);
}

void strongText(const char* value) {
    ImGui::PushFont(strong);
    ImGui::TextUnformatted(value);
    ImGui::PopFont();
}

// Opaque keyline, slightly offset shadow and an optional hand-painted slant.
void lettering(ImDrawList* dl, ImFont* font, float size, ImVec2 p, ImU32 color,
               const char* label, float edge=1.5f, float lean=0.f) {
    const int first=dl->VtxBuffer.Size;
    dl->AddText(font,size,offset(p,2,3),black,label);
    for(int i=0;i<8;++i){
        const float angle=i*.78539816f;
        dl->AddText(font,size,offset(p,edge*cosf(angle),edge*sinf(angle)),black,label);
    }
    dl->AddText(font,size,p,color,label);
    if(lean)for(int i=first;i<dl->VtxBuffer.Size;++i){
        auto& point=dl->VtxBuffer[i].pos;
        point.x+=(p.y+size*.65f-point.y)*lean;
    }
}
std::string caption(const Item& item) {
    if(item.name=="default"&&!item.nick.empty())return item.nick;
    return item.name.empty() ? item.key : item.name;
}

// Cut only at complete UTF-8 glyphs, leaving space for the status indicator.
std::string fitLabel(ImFont* font, float size, const std::string& value, float width) {
    if (font->CalcTextSizeA(size,FLT_MAX,0,value.c_str()).x <= width) return value;
    const float left = width - font->CalcTextSizeA(size,FLT_MAX,0,"...").x;
    if (left <= 0) return {};
    const char* stop = nullptr;
    font->CalcTextSizeA(size,left,0,value.c_str(),nullptr,&stop);
    return value.substr(0,stop-value.c_str())+"...";
}

const char* categoryName(const std::string& c) {
    if (c == "skins") return "Personaje";
    if (c == "vehicles") return "Auto";
    if (c == "weapons") return "Arma";
    if (c == "accessories") return "Accesorio";
    if (c == "packs") return "Instalado";
    if (c == "inbox") return "Disponible";
    return "Modelo";
}

std::string fold(std::string value) {
    for (char& chr : value) chr = static_cast<char>(std::tolower(static_cast<unsigned char>(chr)));
    return value;
}

bool matches(const Item& item) {
    if (!*search) return true;
    return fold(item.name + " " + item.nick + " " + item.key + " " + categoryName(item.category)).find(fold(search)) != std::string::npos;
}

bool iniBool(const std::string& value, bool& result) {
    const std::string lower = fold(value);
    if (lower == "true" || lower == "on" || lower == "yes" || lower == "1") { result = true; return true; }
    if (lower == "false" || lower == "off" || lower == "no" || lower == "0") { result = false; return true; }
    return false;
}

std::string iniBoolValue(const IniEntry& entry, bool value) {
    std::string original = utf8(entry.original);
    const std::string lower = fold(original);
    std::string result = value ? "true" : "false";
    if (lower == "on" || lower == "off") result = value ? "on" : "off";
    if (lower == "yes" || lower == "no") result = value ? "yes" : "no";
    if (lower == "0" || lower == "1") result = value ? "1" : "0";
    if (!original.empty() && std::all_of(original.begin(), original.end(), [](unsigned char chr) { return std::isupper(chr) != 0; }))
        for (char& chr : result) chr = static_cast<char>(std::toupper(static_cast<unsigned char>(chr)));
    return result;
}

bool iniNumber(const std::string& value) {
    char* end = nullptr;
    const double number = std::strtod(value.c_str(), &end);
    if (end == value.c_str() || !std::isfinite(number)) return false;
    while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
    return *end == '\0';
}

template <typename Reader>
bool readMulti(Reader reader, std::vector<wchar_t>& result) {
    for (DWORD capacity = 4096; capacity <= 1024 * 1024; capacity *= 2) {
        result.assign(capacity, L'\0');
        const DWORD count = reader(result.data(), capacity);
        if (count < capacity - 2) return true;
    }
    return false;
}

void loadIni() {
    iniLoaded = true;
    iniExists = false;
    iniEntries.clear();
    iniStatus.clear();
    std::vector<wchar_t> exe(32768);
    const DWORD size = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (!size || size >= exe.size()) { iniStatus = "No se pudo localizar la carpeta de GTA."; return; }
    const std::wstring executable(exe.data(), size);
    const size_t slash = executable.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    iniPath = executable.substr(0, slash + 1) + L"SyncMP.ini";
    if (!GetFileAttributesExW(iniPath.c_str(), GetFileExInfoStandard, &iniReadStamp) || (iniReadStamp.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        iniStatus = "No se encontró SyncMP.ini junto a gta_sa.exe.";
        return;
    }
    iniExists = true;
    std::vector<wchar_t> sections, values;
    if (!readMulti([&](wchar_t* data, DWORD cap) { return GetPrivateProfileSectionNamesW(data, cap, iniPath.c_str()); }, sections)) {
        iniStatus = "La lista de secciones supera el límite del editor.";
        return;
    }
    for (const wchar_t* section = sections.data(); *section; section += std::wcslen(section) + 1) {
        if (!_wcsicmp(section,L"SyncMP")) continue; // edited on the first tab
        if (!_wcsicmp(section,L"BetterScreenshots")) continue; // Obsolete settings from 1.4.0 and earlier.
        if (!readMulti([&](wchar_t* data, DWORD cap) { return GetPrivateProfileSectionW(section, data, cap, iniPath.c_str()); }, values)) {
            iniEntries.clear();
            iniStatus = "Una sección supera el límite del editor.";
            return;
        }
        for (const wchar_t* keyval = values.data(); *keyval; keyval += std::wcslen(keyval) + 1) {
            const std::wstring row(keyval);
            const size_t equals = row.find(L'=');
            if (equals == std::wstring::npos || equals == 0) continue;
            IniEntry entry;
            entry.section = section;
            entry.key = row.substr(0, equals);
            // Skip the obsolete updater in INIs from older installations.
            if (!_wcsicmp(section, L"Internal") && !_wcsicmp(entry.key.c_str(), L"AutoUpdatePacks")) continue;
            entry.original = row.substr(equals + 1);
            entry.value = utf8(entry.original);
            bool boolean = false;
            entry.kind = iniBool(entry.value, boolean) ? IniBoolean : iniNumber(entry.value) ? IniNumber : IniText;
            iniEntries.push_back(std::move(entry));
        }
    }
    if (iniEntries.empty()) iniStatus = "No se encontraron opciones editables.";
}

bool changed(const IniEntry& entry) { return entry.value != utf8(entry.original); }

bool validIni(const IniEntry& entry) {
    if (entry.value.find_first_of("\r\n") != std::string::npos) return false;
    if (entry.kind == IniNumber) return iniNumber(entry.value);
    if (entry.kind == IniBoolean) { bool value = false; return iniBool(entry.value, value); }
    return true;
}

void saveIni() {
    if (!iniExists) return;
    for (const IniEntry& entry : iniEntries) {
        if (changed(entry) && (!validIni(entry) || (!entry.value.empty() && wide(entry.value).empty()))) {
            iniStatus = "Revisa el valor de " + utf8(entry.key) + ".";
            return;
        }
    }
    WIN32_FILE_ATTRIBUTE_DATA current{};
    if (!GetFileAttributesExW(iniPath.c_str(), GetFileExInfoStandard, &current) ||
        CompareFileTime(&current.ftLastWriteTime, &iniReadStamp.ftLastWriteTime) != 0 ||
        current.nFileSizeLow != iniReadStamp.nFileSizeLow || current.nFileSizeHigh != iniReadStamp.nFileSizeHigh) {
        iniStatus = "El archivo cambió. Vuelve a leerlo antes de guardar.";
        return;
    }
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t suffix[64]{};
    swprintf_s(suffix, L".syncmp-%04u%02u%02u-%02u%02u%02u-%03u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
    const std::wstring backup = iniPath + suffix + L".bak";
    const std::wstring stage = iniPath + suffix + L".tmp.ini";
    if (!CopyFileW(iniPath.c_str(), backup.c_str(), TRUE)) {
        iniStatus = "No se pudo crear la copia de seguridad. No se guardaron cambios.";
        return;
    }
    if (!CopyFileW(backup.c_str(), stage.c_str(), TRUE)) {
        iniStatus = "No se pudo preparar el archivo temporal. Copia de seguridad creada.";
        return;
    }
    bool ok = true;
    for (const IniEntry& entry : iniEntries) {
        if (!changed(entry)) continue;
        const std::wstring value = wide(entry.value);
        if (!WritePrivateProfileStringW(entry.section.c_str(), entry.key.c_str(), value.c_str(), stage.c_str())) { ok = false; break; }
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, stage.c_str());
    if (!ok || !MoveFileExW(stage.c_str(), iniPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(stage.c_str());
        iniStatus = "No se pudieron guardar los cambios. Se conserva la copia de seguridad.";
        return;
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, iniPath.c_str());
    loadIni();
    const size_t slash = backup.find_last_of(L"\\/");
    enqueue("reload");
    iniStatus = "Cambios guardados. Respaldo en " + utf8(backup.substr(slash + 1));
}

int resizeIniText(ImGuiInputTextCallbackData* data) {
    auto* str = static_cast<std::string*>(data->UserData);
    str->resize(static_cast<size_t>(data->BufTextLen));
    data->Buf = str->data();
    return 0;
}

void releaseReference() {
    if (reference) reference->Release();
    reference = nullptr;
    referenceName.clear();
}

bool captureReference(IDirect3DTexture9* source) {
    if (!device || !source) return false;
    IDirect3DSurface9* src = nullptr;
    IDirect3DSurface9* dst = nullptr;
    IDirect3DSurface9* stage = nullptr;
    IDirect3DTexture9* copy = nullptr;
    D3DSURFACE_DESC desc{};
    if (FAILED(source->GetSurfaceLevel(0, &src))) return false;
    HRESULT result = src->GetDesc(&desc);
    if (SUCCEEDED(result))
        result = device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &copy, nullptr);
    if (SUCCEEDED(result)) result = copy->GetSurfaceLevel(0, &dst);
    if (SUCCEEDED(result)) result = device->StretchRect(src, nullptr, dst, nullptr, D3DTEXF_NONE);
    // Some D3D9 drivers reject StretchRect inside the active scene. Read back once in that case.
    if (FAILED(result) && dst && SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &stage, nullptr))) {
        result = device->GetRenderTargetData(src, stage);
        if (SUCCEEDED(result)) result = device->UpdateSurface(stage, nullptr, dst, nullptr);
    }
    if (stage) stage->Release();
    if (dst) dst->Release();
    src->Release();
    if (FAILED(result)) {
        if (copy) copy->Release();
        return false;
    }
    releaseReference();
    reference = copy;
    const auto selected = std::find_if(state.items.begin(), state.items.end(), [](const Item& item) { return item.key == state.selection; });
    referenceName = selected != state.items.end() ? caption(*selected) : "Referencia";
    return true;
}

void selectPreview(const Item& item) {
    if (state.selection == item.key) return;
    state.selection = item.key;
    previewPending = true;
    enqueue("preview", item);
}

void glyph(ImDrawList* dl, const ImVec2& p, int index, ImU32 color) {
    const auto pt = [&](float x, float y) { return offset(p, x, y); };
    const float line = s(1.5f);
    switch (index) {
    case Library:
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x)
                dl->AddRect(pt(2 + x * 8.f, 2 + y * 8.f), pt(8 + x * 8.f, 8 + y * 8.f), color, s(1.5f), 0, line);
        break;
    case Characters: {
        const ImVec2 shirt[] = {pt(1,6),pt(6,2.5f),pt(8,3),pt(9,5),pt(11,5),pt(12,3),pt(14,2.5f),
                                pt(19,6),pt(17,10),pt(15,9),pt(15,17),pt(5,17),pt(5,9),pt(3,10)};
        dl->AddPolyline(shirt,IM_ARRAYSIZE(shirt),color,ImDrawFlags_Closed,line);
        break;
    }
    case Cars:
        dl->AddRect(pt(2, 7), pt(18, 15), color, s(2), 0, line);
        dl->AddLine(pt(4, 7), pt(7, 3), color, line);
        dl->AddLine(pt(7, 3), pt(13, 3), color, line);
        dl->AddLine(pt(13, 3), pt(16, 7), color, line);
        dl->AddLine(pt(5, 15), pt(5, 17), color, s(2));
        dl->AddLine(pt(15, 15), pt(15, 17), color, s(2));
        break;
    case Weapons:
        dl->AddRectFilled(pt(2,4),pt(19,8),color,s(.75f));
        dl->AddQuadFilled(pt(4,8),pt(9,8),pt(6.5f,17),pt(1.5f,17),color);
        dl->AddRect(pt(6,7),pt(12,12),color,s(1.5f),0,line);
        break;
    case Accessories:
        dl->AddCircle(pt(10, 10), s(7), color, 24, line);
        dl->AddCircle(pt(10, 10), s(2), color, 16, line);
        dl->AddLine(pt(10, 1), pt(10, 7), color, line);
        dl->AddLine(pt(10, 13), pt(10, 19), color, line);
        break;
    case Animations:
        dl->AddCircle(pt(11,3),s(2),color,12,line);
        dl->AddLine(pt(3,5),pt(10,8),color,line);
        dl->AddLine(pt(10,8),pt(17,4),color,line);
        dl->AddLine(pt(10,8),pt(9,12),color,line);
        dl->AddLine(pt(9,12),pt(5,18),color,line);
        dl->AddLine(pt(9,12),pt(16,16),color,line);
        break;
    case Packs:
        dl->AddRect(pt(3, 3), pt(17, 17), color, s(2), 0, line);
        dl->AddLine(pt(3, 7), pt(17, 7), color, line);
        dl->AddLine(pt(8, 11), pt(12, 11), color, line);
        break;
    case Performance:
        dl->AddPolyline(std::array<ImVec2, 5>{pt(1, 12), pt(5, 12), pt(8, 3), pt(12, 17), pt(18, 7)}.data(), 5, color, false, line);
        break;
    case Settings:
        dl->AddCircle(pt(10, 10), s(6), color, 22, line);
        dl->AddCircle(pt(10, 10), s(2), color, 16, line);
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.78539816f;
            dl->AddLine(pt(10 + 6 * std::cos(a), 10 + 6 * std::sin(a)), pt(10 + 8.5f * std::cos(a), 10 + 8.5f * std::sin(a)), color, line);
        }
        break;
    }
}

void brand(ImDrawList* dl, ImVec2 p) {
    street::mark(dl,offset(p,-1,1),s(56));
    const auto label=offset(p,54,5);
    const float fs=std::min(s(32),s(129)*display->FontSize/display->CalcTextSizeA(display->FontSize,FLT_MAX,0,"SyncMP").x);
    const float split=display->CalcTextSizeA(fs,FLT_MAX,0,"Sync").x;
    lettering(dl,display,fs,label,text,"Sync",1.2f,.075f);
    lettering(dl,display,fs,{label.x+split,label.y},accent,"MP",1.2f,.075f);
    dl->AddText(regular,regular->FontSize,offset(p,55,37),muted,signature);
}

void logo() {
    brand(ImGui::GetWindowDrawList(),ImGui::GetCursorScreenPos());
    ImGui::Dummy(v(1,64));
}

bool nav(Page entry) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushID(static_cast<int>(entry));
    bool clicked = ImGui::InvisibleButton("##nav", {ImGui::GetContentRegionAvail().x, s(39)},ImGuiButtonFlags_EnableNav);
    auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 end = ImGui::GetItemRectMax();
    const bool selected = page == entry;
    const bool hover=ImGui::IsItemHovered();
    if(selected||hover)dl->AddRectFilled(start,end,selected?selectedFill:hoverFill,s(6));
    const auto color=selected||hover?text:muted;
    glyph(dl,offset(start,11,10),entry,selected?accent:color);
    dl->AddText(display,s(18.5f),offset(start,42,10),color,titles[entry]);
    ImGui::PopID();
    if (clicked && page != entry) {
        page = entry;
        search[0] = '\0';
    }
    return clicked;
}

void sidebar() {
    logo();
    ImGui::Dummy(v(1, 4));
    ImGui::Separator();
    ImGui::Dummy(v(1, 4));
    for (int i = Library; i <= Packs; ++i) nav(static_cast<Page>(i));
    ImGui::Dummy(v(1, 4));
    ImGui::Separator();
    ImGui::Dummy(v(1, 4));
    nav(Performance);
    nav(Settings);
    ImGui::Dummy(v(1, 4));
    const float footer = ImGui::GetWindowHeight() - s(69);
    if (ImGui::GetCursorPosY() < footer) ImGui::SetCursorPosY(footer);
    ImGui::Separator();
    const bool connected = client::connected();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled(offset(p, 5, 8), s(4), connected ? green : muted);
    ImGui::Dummy(v(13, 14));
    ImGui::SameLine(0, s(3));
    smallText(connected ? "Conectado" : "Sin conexión", connected ? green : muted);
    if (!state.player.empty()) {
        ImGui::PushTextWrapPos(0);
        smallText(state.player.c_str());
        ImGui::PopTextWrapPos();
    }
}

bool primary(const char* label, ImVec2 size = {}) {
    ImGui::PushStyleColor(ImGuiCol_Button, rgba(action));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(IM_COL32(117,86,224,255)));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgba(IM_COL32(91,65,184,255)));
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(text));
    ImGui::PushFont(strong);
    bool clicked = ImGui::Button(label, size);
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    return clicked;
}

bool row(const Item& item, bool selected, float height) {
    ImGui::PushID(&item);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##item", {ImGui::GetContentRegionAvail().x, height},ImGuiButtonFlags_EnableNav);
    ImVec2 end = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool over=ImGui::IsItemHovered();
    if(selected||over)dl->AddRectFilled(p,end,selected?selectedFill:hoverFill,s(6));
    const auto name=caption(item);
    std::string sub=categoryName(item.category);
    if(!item.nick.empty()&&item.nick!=name)sub+="  ·  "+item.nick;
    else if(item.name=="default")sub+="  ·  Principal";
    p.y+=(height-s(51))*.5f;
    const float width=end.x-p.x-s(37);
    const auto title=fitLabel(display,s(18),name,width);
    const auto detail=fitLabel(regular,regular->FontSize,sub,width);
    dl->PushClipRect(p,{end.x-s(20),end.y},true);
    dl->AddText(display,s(18),offset(p,13,6),item.disabled?muted:text,title.c_str());
    dl->AddText(regular,regular->FontSize,offset(p,13,27),selected?IM_COL32(212,198,255,255):muted,detail.c_str());
    dl->PopClipRect();
    if(item.disabled||item.loaded){
        const ImVec2 dot{end.x-s(14),p.y+s(26)};
        if(item.disabled)dl->AddLine({dot.x-s(3),dot.y},{dot.x+s(3),dot.y},muted,s(1.5f));
        else dl->AddCircleFilled(dot,s(3),green,12);
    }
    if(over&&(title!=name||detail!=sub))
        ImGui::SetTooltip("%s\n%s",name.c_str(),sub.c_str());
    ImGui::PopID();
    return clicked;
}

void noItems(const char* message) {
    ImGui::Dummy(v(1, 12));
    ImGui::PushTextWrapPos(0);
    smallText(message);
    ImGui::PopTextWrapPos();
}

void imageFit(ImDrawList* dl, IDirect3DTexture9* texture, ImVec2 min, ImVec2 max) {
    if (!texture) return;
    D3DSURFACE_DESC desc{};
    if (FAILED(texture->GetLevelDesc(0, &desc)) || !desc.Width || !desc.Height) return;
    const float factor = (std::min)((max.x - min.x) / float(desc.Width), (max.y - min.y) / float(desc.Height));
    const float w = float(desc.Width) * factor;
    const float h = float(desc.Height) * factor;
    const ImVec2 center{(min.x + max.x) * .5f, (min.y + max.y) * .5f};
    dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(texture)), {center.x - w * .5f, center.y - h * .5f}, {center.x + w * .5f, center.y + h * .5f});
}

void canvas(const Item* item) {
    auto* texture = item && !previewPending ? static_cast<IDirect3DTexture9*>(state.preview) : nullptr;
    if (!state.compare) releaseReference();
    if (state.compare && !reference && texture) {
        if (!captureReference(texture)) {
            state.compare = false;
            state.message = "No se pudo capturar la referencia 3D.";
        }
    }
    const float freeHeight=ImGui::GetContentRegionAvail().y;
    const bool skin=item&&item->category=="skins";
    const bool narrow=ImGui::GetContentRegionAvail().x<=s(405);
    const float reserve=(skin?92.f:45.f)+(narrow?40.f:0.f);
    const float height=std::max(s(125),item&&item->category=="accessories"?freeHeight*.49f:freeHeight-s(reserve));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##3d", {ImGui::GetContentRegionAvail().x, height});
    const bool hover = ImGui::IsItemHovered();
    const ImVec2 end = ImGui::GetItemRectMax();
    const ImGuiIO& io = ImGui::GetIO();
    if (texture && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.f))
        state.yaw = std::fmod(state.yaw + io.MouseDelta.x * .65f + 360.f, 360.f);
    if (texture && hover && io.MouseWheel != 0.f)
        state.zoom = std::clamp(state.zoom * std::pow(1.12f, io.MouseWheel), .45f, 2.75f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(p, end, true);
    streetScene.draw(dl,p,end);
    const float width=end.x-p.x;
    if(texture){
        const int count=state.compare&&reference?2:1;
        const float cell=width/count;
        for(int k=0;k<count;k++){
            if(!skin || (state.zoom>1.13f && k==count-1))continue;
            const float footprint=std::min(cell,height)*.19f*(k==count-1?state.zoom:1.f);
            const float zoom=k==count-1?state.zoom:1.f;
            ImVec2 base{p.x+cell*(k+.5f),p.y+height*.5f+std::min(cell,height)*.429f*zoom};
            for(int step=10;step>0;--step){
                const float radius=footprint*(.45f+step*.083f);
                dl->AddEllipseFilled(base,{radius,radius*.114f},IM_COL32(8,6,13,26-step*2),0,32);
            }
        }
    }
    if (reference && state.compare && texture) {
        const float mid = (p.x + end.x) * .5f;
        imageFit(dl, reference, p, {mid - s(2), end.y});
        imageFit(dl, texture, {mid + s(2), p.y}, end);
        dl->AddLine({mid, p.y}, {mid, end.y}, border, s(2));
        dl->AddRectFilled(offset(p, 7, 7), {mid - s(8), p.y + s(28)}, IM_COL32(15, 15, 23, 230), s(4));
        dl->PushClipRect(offset(p, 7, 7), {mid - s(10), p.y + s(28)}, true);
        dl->AddText(offset(p, 13, 8), accent, referenceName.c_str());
        dl->PopClipRect();
        dl->AddRectFilled({mid + s(7), p.y + s(7)}, {end.x - s(8), p.y + s(28)}, IM_COL32(15, 15, 23, 230), s(4));
        dl->AddText({mid + s(13), p.y + s(8)}, text, "Actual");
    } else if (texture) {
        imageFit(dl, texture, p, end);
    } else {
        const char* placeholder=item?"Preparando vista 3D...":"Elegí un modelo";
        const ImVec2 size=ImGui::CalcTextSize(placeholder);
        ImVec2 center{(p.x+end.x)*.5f,(p.y+end.y)*.5f};
        dl->AddRectFilled({center.x-size.x*.5f-s(14),center.y-s(17)},
                          {center.x+size.x*.5f+s(14),center.y+s(17)},IM_COL32(15,15,23,220));
        dl->AddText({center.x-size.x*.5f,center.y-size.y*.5f},text,placeholder);
    }
    dl->PopClipRect();
    dl->AddRect(p,end,border,s(1),0,s(1));
    ImGui::BeginDisabled(!texture);
    if (ImGui::Button(state.compare ? "Dejar de comparar" : "Comparar")) {
        if (state.compare) {
            state.compare = false;
            releaseReference();
        } else if (captureReference(texture)) state.compare = true;
        else state.message = "No se pudo capturar la referencia 3D.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Centrar")) { state.yaw = 0.f; state.zoom = 1.f; }
    ImGui::EndDisabled();
    if(!narrow)ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::BeginDisabled(!texture);
    ImGui::SliderFloat("##zoom",&state.zoom,.45f,2.75f,"Zoom %.2fx");
    ImGui::EndDisabled();
    if(texture&&hover&&!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
}

void accessoryEditor(const Item& item) {
    if (editKey != item.key) {
        editKey = item.key;
        editItem = item;
    }
    ImGui::Separator();
    strongText("Transformación del accesorio");
    ImGui::SetNextItemWidth(s(100));
    ImGui::InputInt("Hueso##bone", &editItem.bone);
    editItem.bone = std::clamp(editItem.bone, 0, 99);
    smallText("X                               Y                               Z");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::DragFloat3("##pos", editItem.pos, .005f, -10.f, 10.f, "%.3f");
    smallText("Posición");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::DragFloat3("##rot", editItem.rot, .5f, -360.f, 360.f, "%.1f");
    smallText("Rotación (°)");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::DragFloat3("##scale", editItem.scale, .01f, .02f, 10.f, "%.2f");
    smallText("Escala");
    if (primary("Guardar transformación", {ImGui::GetContentRegionAvail().x, s(34)})) {
        for (int i = 0; i < 3; ++i) {
            editItem.pos[i] = std::clamp(editItem.pos[i], -10.f, 10.f);
            editItem.rot[i] = std::clamp(editItem.rot[i], -360.f, 360.f);
            editItem.scale[i] = std::clamp(editItem.scale[i], .02f, 10.f);
        }
        enqueue("attach", editItem);
    }
    if (ImGui::Button("Restaurar valores guardados")) editItem = item;
}

void modelBrowser() {
    std::vector<const Item*> rows;
    const Item* selected = nullptr;
    for (const Item& item : state.items) {
        if (item.category == "packs" || item.category == "inbox") continue;
        if (page != Library && item.category != categories[page]) continue;
        if (!matches(item)) continue;
        rows.push_back(&item);
        if (item.key == state.selection) selected = &item;
    }
    if (!selected && !rows.empty()) {
        selected = rows.front();
        selectPreview(*selected);
    }

    const float avail = ImGui::GetContentRegionAvail().x;
    const float listWidth=std::clamp(avail*.31f,s(158),s(262));
    const float gap=avail>s(580)?s(22):s(13);
    const auto top=ImGui::GetCursorScreenPos();
    auto* lines=ImGui::GetWindowDrawList();
    const float divider=top.x+listWidth+gap*.5f;
    lines->AddLine({divider,top.y},{divider,top.y+ImGui::GetContentRegionAvail().y},border);
    const float countX=top.x+display->CalcTextSizeA(s(32),FLT_MAX,0,titles[page]).x+s(19);
    char count[40];std::snprintf(count,sizeof(count),"%u %s",unsigned(rows.size()),rows.size()==1?"modelo":"modelos");
    if(countX+ImGui::CalcTextSize(count).x<top.x+avail-s(90))
        lines->AddText({countX,top.y-s(51)},muted,count);
    ImGui::BeginChild("catalogue",{listWidth,0});
    const auto searchAt=ImGui::GetCursorScreenPos();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,v(33,10));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search",listWidth<s(208)?"Buscar...":"Buscar modelo...",search,sizeof(search));
    ImGui::PopStyleVar();
    const auto glass=offset(searchAt,15,17);
    auto* dlSearch=ImGui::GetWindowDrawList();
    dlSearch->AddCircle(glass,s(5.3f),muted,18,s(1.6f));
    dlSearch->AddLine(offset(glass,4,4),offset(glass,9,9),muted,s(1.7f));
    if(page==Characters && ImGui::Button("Outfit automático",{-1,s(32)}))enqueue("reset");
    ImGui::Dummy(v(1,1));
    ImGui::BeginChild("model-list", {0, 0});
    if (rows.empty()) noItems(*search?"No hay resultados. Probá con otro nombre.":"Todavía no hay modelos en esta sección.");
    // Fill the column with whole entries at rest, including fractional DPI scales.
    const float spacing=ImGui::GetStyle().ItemSpacing.y;
    const float room=ImGui::GetContentRegionAvail().y+spacing;
    const float slots=std::max(1.f,std::floor(room/(s(51)+spacing)));
    const float rowHeight=std::clamp(std::floor(room/slots)-spacing,std::floor(s(51)),std::ceil(s(62)));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(rows.size()),rowHeight+spacing);
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const Item* item = rows[static_cast<size_t>(i)];
            if (row(*item, selected && selected->key == item->key,rowHeight)) {
                selected = item;
                selectPreview(*item);
            }
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine(0,gap);
    ImGui::BeginChild("model-detail", {0, 0});
    if (selected) {
        const auto name=caption(*selected);
        const ImVec2 p=ImGui::GetCursorScreenPos();
        const float area=ImGui::GetContentRegionAvail().x;
        auto* dl=ImGui::GetWindowDrawList();
        const float buttonW=s(97);
        std::string info=categoryName(selected->category);
        if(!selected->nick.empty()&&name!=selected->nick)info+="  /  "+selected->nick;
        const char* status=selected->disabled?"Desactivado":selected->loaded?"Cargado":"En disco";
        dl->PushClipRect(p,offset({p.x+area-buttonW,p.y},-6,51),true);
        const float titleSize=area<s(360)?s(20):s(24);
        const auto full=fitLabel(display,titleSize,name,area-buttonW-s(6));
        dl->AddText(display,titleSize,p,text,full.c_str());
        dl->AddText(offset(p,0,28),muted,fitLabel(regular,regular->FontSize,info,area-buttonW-s(6)).c_str());
        if(full!=name&&ImGui::IsMouseHoveringRect(p,{p.x+area-buttonW,p.y+titleSize}))ImGui::SetTooltip("%s",name.c_str());
        const float statusX=p.x+ImGui::CalcTextSize(info.c_str()).x+s(17);
        if(statusX+s(9)+ImGui::CalcTextSize(status).x<p.x+area-buttonW-s(6)){
            const auto color=selected->disabled?amber:selected->loaded?green:muted;
            dl->AddCircleFilled({statusX,p.y+s(37)},s(3),color);
            dl->AddText({statusX+s(9),p.y+s(29)},color,status);
        }
        dl->PopClipRect();
        ImGui::SetCursorScreenPos({p.x+area-buttonW,p.y+s(5)});
        if(ImGui::Button(selected->disabled?"Activar":"Desactivar",{buttonW,s(32)}))enqueue("toggle",*selected);
        ImGui::SetCursorScreenPos(offset(p,0,55));
    } else strongText("Vista previa");
    canvas(selected);
    if (selected && selected->category == "skins") {
        const auto free=ImGui::GetContentRegionAvail().x;
        const bool wide=free>=s(470);
        if(wide){
            ImGui::AlignTextToFramePadding();
            smallText("Arrastrá para girar  ·  Rueda para acercar");
            ImGui::SameLine(0,0);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-s(187));
        }
        if(primary("Usar como outfit local",{wide?s(187):free,s(36)}))enqueue("select",*selected);
    }
    if (selected && selected->category == "accessories") accessoryEditor(*selected);
    ImGui::EndChild();
}

void installedPacks() {
    size_t installed = 0, incoming = 0;
    for (const Item& item : state.items) {
        if (item.category == "packs") ++installed;
        if (item.category == "inbox") ++incoming;
    }
    ImGui::TextColored(rgba(muted), "%u instalados  /  %u disponibles", static_cast<unsigned>(installed), static_cast<unsigned>(incoming));
    if (ImGui::Button("Abrir carpeta", v(128, 34))) enqueue("folder");
    ImGui::SameLine();
    if (ImGui::Button("Recargar", v(100, 34))) enqueue("reloadChat");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##pack-search", "Buscar paquete...", search, sizeof(search));
    ImGui::BeginChild("pack-scroll", {0, 0}, ImGuiChildFlags_Borders);
    for (const char* section : {"inbox", "packs"}) {
        const bool isInbox = std::string_view(section) == "inbox";
        strongText(isInbox ? "Bandeja de instalación" : "Paquetes instalados");
        bool any = false;
        for (const Item& item : state.items) {
            if (item.category != section || !matches(item)) continue;
            any = true;
            ImGui::PushID(item.key.c_str());
            ImGui::BeginChild("pack", {0, s(72)}, ImGuiChildFlags_Borders);
            const float actionW = s(98);
            const float width = ImGui::GetContentRegionAvail().x;
            ImGui::BeginGroup();
            strongText(caption(item).c_str());
            smallText(item.nick.empty() ? item.key.c_str() : item.nick.c_str());
            ImGui::EndGroup();
            ImGui::SameLine((std::max)(ImGui::GetCursorPosX(), width - actionW));
            if (isInbox) {
                if (primary("Instalar", {actionW, s(34)})) {
                    installing = item;
                    askInstall = true;
                }
            } else if (ImGui::Button("Quitar", {actionW, s(34)})) {
                removing = item;
                askRemove = true;
            }
            ImGui::EndChild();
            ImGui::PopID();
        }
        if (!any) noItems(isInbox ? "No hay paquetes pendientes de instalación." : "No hay paquetes instalados.");
        ImGui::Dummy(v(1, 8));
    }
    ImGui::EndChild();
    if (askInstall) { ImGui::OpenPopup("Instalar paquete"); askInstall = false; }
    if (ImGui::BeginPopupModal("Instalar paquete", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("¿Instalar %s?", caption(installing).c_str());
        ImGui::TextUnformatted("Puede reemplazar archivos del paquete existente.");
        smallText("Instala solo recursos de fuentes confiables.", amber);
        if (primary("Instalar", v(104, 32))) { enqueue("install", installing); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", v(104, 32))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (askRemove) { ImGui::OpenPopup("Quitar paquete"); askRemove = false; }
    if (ImGui::BeginPopupModal("Quitar paquete", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("¿Quitar %s?", caption(removing).c_str());
        if (primary("Quitar", v(104, 32))) { enqueue("remove", removing); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", v(104, 32))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

constexpr uint64_t MiB = 1024ull * 1024;
constexpr uint64_t packLimit = 64 * MiB, coverLimit = 2 * MiB;
constexpr const char* packGroups[] = {"Skins", "Autos", "Armas", "Accesorios"};

std::string packOwner(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return fold(std::move(name));
}

bool packAsset(const Item& item) {
    return item.exportable && !item.nick.empty() && item.nick != "*" &&
        (item.category == "skins" || item.category == "vehicles" ||
         item.category == "weapons" || item.category == "accessories");
}

bool metadataValid(const char* value, size_t limit) {
    const auto chars = wide(value);
    size_t count = 0;
    bool nonspace = false;
    for (wchar_t c : chars) {
        if (c < 32 || c == 127) return false;
        if (c < 0xdc00 || c > 0xdfff) ++count;
        WORD type = 0;
        GetStringTypeW(CT_CTYPE1, &c, 1, &type);
        if (!(type & C1_SPACE)) nonspace = true;
    }
    return nonspace && count <= limit;
}

std::string sizeLabel(uint64_t bytes) {
    char buffer[40];
    if (bytes >= MiB) std::snprintf(buffer, sizeof(buffer), "%.1f MiB", double(bytes) / MiB);
    else std::snprintf(buffer, sizeof(buffer), "%.0f KiB", double(bytes) / 1024);
    return buffer;
}

void draftFields(const std::vector<std::string>& nicks) {
    strongText("Datos del paquete");
    smallText("Personaje (nick)");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##pack-nick", packForm.nick.empty() ? "Elegí un personaje..." : packForm.nick.c_str())) {
        for (const auto& nick : nicks) {
            const bool selected = packOwner(nick) == packOwner(packForm.nick);
            if (ImGui::Selectable(nick.c_str(), selected) && !selected) {
                packForm.nick = nick;
                packForm.keys.clear();
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        if (nicks.empty()) smallText("No hay personajes disponibles.");
        ImGui::EndCombo();
    }
    if (nicks.empty()) {
        ImGui::PushTextWrapPos(0);
        smallText("Agregá los modelos del personaje a la biblioteca y recargá el catálogo.", amber);
        ImGui::PopTextWrapPos();
    }
    smallText("Nombre");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##pack-name", "Nombre del paquete", packForm.name, sizeof(packForm.name));
    smallText("Autor");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##pack-author", "Tu nombre o alias", packForm.author, sizeof(packForm.author));
    smallText("Versión");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##pack-version", packForm.version, sizeof(packForm.version));
    ImGui::Dummy(v(0, 4));
    ImGui::Separator();
    strongText("Portada (opcional)");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##pack-cover", packForm.cover.empty() ? "Sin portada" : packForm.cover.c_str())) {
        if (ImGui::Selectable("Sin portada", packForm.cover.empty())) packForm.cover.clear();
        for (const auto& cover : state.covers) {
            ImGui::PushID(cover.first.c_str());
            const bool selected = packForm.cover == cover.first;
            const auto label = cover.first + "  ·  " + sizeLabel(cover.second) + "##cover";
            if (ImGui::Selectable(label.c_str(), selected)) packForm.cover = cover.first;
            if (selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PushTextWrapPos(0);
    smallText("JPG o PNG de hasta 2 MiB en SyncMP\\Covers.");
    ImGui::PopTextWrapPos();
    const float coverButtons = ImGui::CalcTextSize("Abrir Covers").x + ImGui::CalcTextSize("Recargar").x +
        4 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    const bool sameLine = ImGui::GetContentRegionAvail().x >= coverButtons;
    if (ImGui::Button("Abrir Covers")) enqueue("covers");
    if (sameLine) ImGui::SameLine();
    if (ImGui::Button("Recargar")) enqueue("reloadChat");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Actualizar la biblioteca y las portadas");
}

std::array<std::vector<const Item*>, 4> draftItems() {
    std::array<std::vector<const Item*>, 4> groups;
    if (!packForm.nick.empty()) {
        const auto owner = packOwner(packForm.nick);
        for (const auto& item : state.items) {
            if (!packAsset(item) || packOwner(item.nick) != owner) continue;
            for (size_t group = 0; group < groups.size(); ++group)
                if (item.category == categories[group + 1]) groups[group].push_back(&item);
        }
    }
    return groups;
}

void draftAssets(const std::array<std::vector<const Item*>, 4>& groups) {
    strongText("Recursos incluidos");
    ImGui::PushTextWrapPos(0);
    smallText("Marcá los modelos que querés compartir.");
    ImGui::PopTextWrapPos();
    if (packForm.nick.empty()) {
        noItems("Elegí un personaje para ver sus skins, autos, armas y accesorios.");
        return;
    }
    const bool empty = std::all_of(groups.begin(), groups.end(), [](const auto& group) { return group.empty(); });
    const float buttons = ImGui::CalcTextSize("Marcar todos").x + ImGui::CalcTextSize("Limpiar").x +
        4 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    const bool sameLine = ImGui::GetContentRegionAvail().x >= buttons;
    ImGui::BeginDisabled(empty);
    if (ImGui::Button("Marcar todos"))
        for (const auto& group : groups) for (const auto* item : group) packForm.keys.insert(item->key);
    ImGui::EndDisabled();
    if (sameLine) ImGui::SameLine();
    ImGui::BeginDisabled(packForm.keys.empty());
    if (ImGui::Button("Limpiar")) packForm.keys.clear();
    ImGui::EndDisabled();

    for (size_t group = 0; group < groups.size(); ++group) {
        ImGui::PushID(static_cast<int>(group));
        const auto& items = groups[group];
        const auto marked = std::count_if(items.begin(), items.end(), [](const Item* item) { return packForm.keys.contains(item->key); });
        const auto heading = std::string(packGroups[group]) + "  ·  " + std::to_string(marked) + "/" + std::to_string(items.size()) + "###group";
        if (ImGui::CollapsingHeader(heading.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            if (items.empty()) smallText("Sin recursos disponibles.");
            for (const Item* item : items) {
                ImGui::PushID(item->key.c_str());
                const auto name = item->name == "default" ? "Principal (default)" : caption(*item);
                const auto size = sizeLabel(item->bytes);
                const float width = ImGui::GetContentRegionAvail().x;
                const float sizeWidth = ImGui::CalcTextSize(size.c_str()).x;
                const bool showSize = width >= s(150);
                const float labelWidth = width - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x -
                    (showSize ? sizeWidth + s(12) : 0.f);
                const auto label = fitLabel(regular, regular->FontSize, name, labelWidth) + "##include";
                bool selected = packForm.keys.contains(item->key);
                if (ImGui::Checkbox(label.c_str(), &selected)) {
                    if (selected) packForm.keys.insert(item->key);
                    else packForm.keys.erase(item->key);
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s  ·  %s", name.c_str(), size.c_str());
                if (showSize) {
                    ImGui::SameLine();
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sizeWidth);
                    ImGui::AlignTextToFramePadding();
                    smallText(size.c_str());
                }
                ImGui::PopID();
            }
        }
        ImGui::PopID();
    }
}

void createPack() {
    std::vector<std::string> nicks;
    std::set<std::string> owners;
    for (const auto& item : state.items)
        if (packAsset(item) && owners.insert(packOwner(item.nick)).second) nicks.push_back(item.nick);
    std::sort(nicks.begin(), nicks.end(), [](const auto& a, const auto& b) { return fold(a) < fold(b); });

    // Keep the estimate fixed above the scrolling editor so it is always visible.
    auto groups = draftItems();
    uint64_t total = 0;
    size_t count = 0;
    for (const auto& group : groups) for (const auto* item : group) {
        if (packForm.keys.contains(item->key)) {
            total += item->bytes;
            ++count;
        }
    }
    const auto cover = std::find_if(state.covers.begin(), state.covers.end(), [](const auto& file) { return file.first == packForm.cover; });
    if (!packForm.cover.empty() && cover != state.covers.end()) total += cover->second;

    const char* issue = nullptr;
    if (!state.exportPack) issue = "La exportación no está disponible.";
    else if (packForm.nick.empty() || !owners.contains(packOwner(packForm.nick))) issue = "Elegí un personaje de la biblioteca.";
    else if (count != packForm.keys.size()) issue = "Algunos recursos ya no están disponibles. Revisá la selección o usá Limpiar.";
    else if (!count) issue = "Marcá al menos un recurso.";
    else if (!metadataValid(packForm.name, 120)) issue = "Ingresá un nombre válido (máximo 120 caracteres).";
    else if (!metadataValid(packForm.author, 120)) issue = "Ingresá un autor válido (máximo 120 caracteres).";
    else if (!metadataValid(packForm.version, 64)) issue = "Ingresá una versión válida (máximo 64 caracteres).";
    else if (!packForm.cover.empty() && cover == state.covers.end()) issue = "La portada ya no está disponible. Elegí otra o recargá.";
    else if (cover != state.covers.end() && cover->second > coverLimit) issue = "La portada supera el límite de 2 MiB.";
    else if (total > packLimit) issue = "El contenido supera el límite de 64 MiB.";

    char estimate[100];
    std::snprintf(estimate, sizeof(estimate), "%u %s  ·  %.2f / 64 MiB", static_cast<unsigned>(count),
                  count == 1 ? "recurso" : "recursos", double(total) / MiB);
    strongText(estimate);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, rgba(total > packLimit ? amber : accent));
    ImGui::ProgressBar(static_cast<float>(std::min(1.0, double(total) / packLimit)), {-1, s(7)}, "");
    ImGui::PopStyleColor();
    ImGui::PushTextWrapPos(0);
    smallText("Estimado sin comprimir, incluida la portada. Hasta 32 MiB por archivo.");
    ImGui::PopTextWrapPos();
    const float exportW = ImGui::CalcTextSize("Exportar .syncpack").x + 2 * ImGui::GetStyle().FramePadding.x + s(12);
    const float folderW = ImGui::CalcTextSize("Abrir Exports").x + 2 * ImGui::GetStyle().FramePadding.x + s(8);
    const bool buttonsFit = ImGui::GetContentRegionAvail().x >= exportW + folderW + ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginDisabled(state.exporting || issue);
    if (primary(state.exporting ? "Exportando..." : "Exportar .syncpack", {exportW, s(35)})) {
        PackDraft draft{packForm.nick, packForm.name, packForm.author, packForm.version, packForm.cover};
        draft.keys.assign(packForm.keys.begin(), packForm.keys.end());
        pendingExport = std::move(draft);
    }
    ImGui::EndDisabled();
    if (buttonsFit) ImGui::SameLine();
    if (ImGui::Button("Abrir Exports", {folderW, s(35)})) enqueue("exports");
    ImGui::PushTextWrapPos(0);
    if (state.exporting) smallText("Preparando el paquete...", accent);
    else if (!state.exportStatus.empty()) smallText(state.exportStatus.c_str(), state.exportFailed ? amber : green);
    if (issue && !state.exporting) smallText(issue, amber);
    ImGui::PopTextWrapPos();

    ImGui::BeginChild("pack-composer", {0, 0}, ImGuiChildFlags_Borders);
    ImGui::BeginDisabled(state.exporting);
    if (ImGui::GetContentRegionAvail().x >= s(630)) {
        if (ImGui::BeginTable("pack-layout", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Datos", ImGuiTableColumnFlags_WidthStretch, .45f);
            ImGui::TableSetupColumn("Recursos", ImGuiTableColumnFlags_WidthStretch, .55f);
            ImGui::TableNextColumn();
            draftFields(nicks);
            ImGui::TableNextColumn();
            groups = draftItems();
            draftAssets(groups);
            ImGui::EndTable();
        }
    } else {
        draftFields(nicks);
        ImGui::Dummy(v(0, 4));
        ImGui::Separator();
        groups = draftItems();
        draftAssets(groups);
    }
    ImGui::EndDisabled();
    ImGui::EndChild();
}

void packBrowser() {
    if (ImGui::BeginTabBar("pack-tabs")) {
        if (ImGui::BeginTabItem("Instalar paquetes")) { installedPacks(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Crear paquete")) { createPack(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
}

void performance() {
    strongText("Memoria de modelos");
    const std::string summary=std::to_string(state.usedMB)+" MB de "+std::to_string(state.maxMB)+" MB";
    ImGui::SameLine(0,s(15));
    smallText(summary.c_str());
    const float ratio = state.maxMB > 0 ? static_cast<float>(state.usedMB) / state.maxMB : 0.f;
    char percent[48];
    std::snprintf(percent, sizeof(percent), "%.0f%%", ratio * 100.f);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, rgba(ratio >= .9f ? amber : accent));
    ImGui::ProgressBar(std::clamp(ratio, 0.f, 1.f), {-1, s(20)}, percent);
    ImGui::PopStyleColor();
    ImGui::TextColored(rgba(muted),"%u %s en memoria",unsigned(state.loaded),state.loaded==1?"modelo":"modelos");
    ImGui::PushTextWrapPos(0);
    smallText("Los modelos se liberan después del tiempo de inactividad configurado.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(v(1,5));
    if (ImGui::Button("Recargar catálogo")) enqueue("reloadChat");
    ImGui::SameLine();
    if (ImGui::Button("Abrir carpeta")) enqueue("folder");
    ImGui::BeginChild("activity", {0, 0}, ImGuiChildFlags_Borders);
    strongText("Registro de actividad");
    ImGui::Separator();
    if (state.log.empty()) noItems("Todavía no hay actividad registrada.");
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(state.log.size()));
    while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
        ImGui::TextUnformatted(state.log[static_cast<size_t>(i)].c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", state.log[static_cast<size_t>(i)].c_str());
    }
    ImGui::EndChild();
}

void switchRow(const char* label, const char* note, bool& value) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::PushID(label);
    if (ImGui::InvisibleButton("##switch", {width, s(47)},ImGuiButtonFlags_EnableNav)) value = !value;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end = ImGui::GetItemRectMax();
    if (ImGui::IsItemHovered()) dl->AddRectFilled(p, end, hoverFill, s(1));
    dl->PushClipRect(p, {end.x - s(56), end.y}, true);
    dl->AddText(strong, strong->FontSize, offset(p, 4, 2), text, label);
    dl->AddText(offset(p, 4, 24), muted, note);
    dl->PopClipRect();
    const ImVec2 left{end.x - s(47), p.y + s(12)};
    const ImVec2 right{end.x - s(4), p.y + s(35)};
    dl->AddRectFilled(left, right, value ? action : IM_COL32(64,62,84,255), s(12));
    const float bx=value?right.x-s(19):left.x+s(3);
    dl->AddCircleFilled({bx+s(8),left.y+s(11.5f)},s(8),value?text:muted,20);
    ImGui::PopID();
}

void settingsMain() {
    if (primary("Guardar configuración", v(184, 34))) enqueue("save");
    ImGui::SameLine();
    if (ImGui::Button("Recargar catálogo", v(155, 34))) enqueue("reloadChat");
    ImGui::BeginChild("settings-scroll", {0, 0}, ImGuiChildFlags_Borders);
    strongText("Biblioteca local");
    switchRow("Activar SyncMP", "Usar los modelos guardados en tu PC.", state.enabled);
    switchRow("Personajes", "Aplicar modelos de personajes.", state.skins);
    switchRow("Autos", "Aplicar modelos de vehículos.", state.cars);
    switchRow("Armas", "Aplicar modelos de armas.", state.weapons);
    switchRow("Accesorios", "Aplicar accesorios configurados.", state.accessories);
    switchRow("Matrículas", "Gestionar matrículas de vehículos.", state.plates);
    ImGui::Separator();
    strongText("Recursos");
    switchRow("Recarga automática", "Actualizar el catálogo cuando cambian los archivos.", state.autoreload);
    switchRow("Persistencia", "Conservar el modelo hasta que cambie el conductor.", state.persist);
    switchRow("Modo seguro", "Pausar los reemplazos, la vista 3D y el envío de presencia.", state.safe);
    ImGui::Dummy(v(0, 5));
    smallText("Presupuesto de modelos (MB)");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderInt("##memory", &state.maxMB, 32, 768, "%d MB");
    smallText("Tiempo de descarga de modelos inactivos");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderInt("##unload", &state.unload, 5, 300, "%d s");
    ImGui::Dummy(v(0, 5));
    ImGui::Separator();
    strongText("Atajo de teclado");
    const char* keys[] = {"F1", "F2", "F3", "F4", "F5", "F6", "F9", "F11", "F12"};
    const int codes[] = {VK_F1,VK_F2,VK_F3,VK_F4,VK_F5,VK_F6,VK_F9,VK_F11,VK_F12};
    int current = 6;
    for (int n=0;n<IM_ARRAYSIZE(codes);++n) if (state.hotkey==codes[n]) current=n;
    ImGui::SetNextItemWidth(s(135));
    if (ImGui::Combo("Abrir/cerrar menú", &current, keys, IM_ARRAYSIZE(keys))) state.hotkey = codes[current];
    smallText("F7 queda libre para el chat de SA-MP. También podés usar /syncmp.");
    ImGui::EndChild();
}

void advanced() {
    if (!iniLoaded) loadIni();
    const bool dirty = std::any_of(iniEntries.begin(), iniEntries.end(), changed);
    const bool invalid = std::any_of(iniEntries.begin(), iniEntries.end(), [](const IniEntry& entry) { return changed(entry) && !validIni(entry); });
    strongText("Opciones integradas de SyncMP");
    ImGui::PushTextWrapPos(0);
    smallText("Al guardar se crea un respaldo y se recargan los ajustes. Los comandos nuevos se registran al reconectar.");
    ImGui::PopTextWrapPos();
    ImGui::BeginDisabled(!iniExists || !dirty || invalid);
    if (primary("Guardar cambios", v(166, 34))) saveIni();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(dirty ? "Descartar y releer" : "Volver a leer", v(146, 34))) loadIni();
    if (!iniStatus.empty()) {
        ImGui::PushTextWrapPos(0);
        smallText(iniStatus.c_str(), accent);
        ImGui::PopTextWrapPos();
    }
    if (invalid) smallText("Revisa las opciones marcadas en amarillo.", amber);
    if (!iniExists || iniEntries.empty()) return;
    ImGui::BeginChild("original-ini", {0, 0}, ImGuiChildFlags_Borders);
    std::wstring section;
    int index = 0;
    const char* types[] = {"Booleano", "Numérico", "Texto"};
    for (IniEntry& entry : iniEntries) {
        if (entry.section != section) {
            section = entry.section;
            if (index) { ImGui::Dummy(v(0, 6)); ImGui::Separator(); ImGui::Dummy(v(0, 3)); }
            strongText(utf8(section).c_str());
        }
        ImGui::PushID(index++);
        const std::string key = utf8(entry.key);
        ImGui::TextColored(rgba(changed(entry) && !validIni(entry) ? amber : changed(entry) ? accent : text), "%s", key.c_str());
        const float width = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(s(108));
        int type = entry.kind;
        if (ImGui::Combo("##kind", &type, types, 3)) entry.kind = static_cast<IniKind>(type);
        ImGui::SameLine();
        if (entry.kind == IniBoolean) {
            bool value = false;
            const bool known = iniBool(entry.value, value);
            if (ImGui::Checkbox("##bool-value", &value)) entry.value = iniBoolValue(entry, value);
            ImGui::SameLine();
            smallText(known ? entry.value.c_str() : "Valor sin formato booleano", known ? muted : amber);
        } else {
            ImGui::SetNextItemWidth((std::max)(s(80), width - s(117)));
            const auto flags = ImGuiInputTextFlags_CallbackResize | (entry.kind == IniNumber ? ImGuiInputTextFlags_CharsScientific : ImGuiInputTextFlags_None);
            ImGui::InputText("##ini-value", entry.value.data(), entry.value.capacity() + 1, flags, resizeIniText, &entry.value);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void settings() {
    if (ImGui::BeginTabBar("settings-tabs")) {
        if (ImGui::BeginTabItem("SyncMP")) { settingsMain(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Juego y chat")) { advanced(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
}

void applyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = {0, 0};
    style.FramePadding = {11, 8};
    style.CellPadding = {8, 8};
    style.ItemSpacing = {8, 7};
    style.ItemInnerSpacing = {7, 6};
    style.WindowRounding = 2;
    style.ChildRounding = 7;
    style.FrameRounding = 5;
    style.PopupRounding = 2;
    style.ScrollbarRounding = 5;
    style.ScrollbarSize = 8;
    style.GrabRounding = 4;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.FrameBorderSize = 0;
    style.ScaleAllSizes(density);
    auto* c = style.Colors;
    c[ImGuiCol_Text] = rgba(text);
    c[ImGuiCol_TextDisabled] = rgba(muted);
    c[ImGuiCol_WindowBg] = rgba(bg);
    c[ImGuiCol_ChildBg] = rgba(panel);
    c[ImGuiCol_PopupBg] = rgba(panel);
    c[ImGuiCol_Border] = rgba(border);
    c[ImGuiCol_FrameBg] = rgba(IM_COL32(17,17,27,255));
    c[ImGuiCol_FrameBgHovered] = rgba(hoverFill);
    c[ImGuiCol_FrameBgActive] = rgba(IM_COL32(45,41,65,255));
    c[ImGuiCol_Button] = rgba(IM_COL32(46,45,64,255));
    c[ImGuiCol_ButtonHovered] = rgba(IM_COL32(61,59,84,255));
    c[ImGuiCol_ButtonActive] = rgba(IM_COL32(77,69,108,255));
    c[ImGuiCol_Header] = rgba(selectedFill);
    c[ImGuiCol_HeaderHovered] = c[ImGuiCol_ButtonHovered];
    c[ImGuiCol_HeaderActive] = c[ImGuiCol_ButtonActive];
    c[ImGuiCol_Tab] = rgba(bg);
    c[ImGuiCol_TabHovered] = c[ImGuiCol_ButtonHovered];
    c[ImGuiCol_TabSelected] = c[ImGuiCol_Header];
    c[ImGuiCol_TabSelectedOverline] = rgba(accent);
    c[ImGuiCol_TabDimmed] = c[ImGuiCol_Tab];
    c[ImGuiCol_TabDimmedSelected] = c[ImGuiCol_TabSelected];
    c[ImGuiCol_TabDimmedSelectedOverline] = rgba(accent);
    c[ImGuiCol_CheckMark] = rgba(accent);
    c[ImGuiCol_SliderGrab] = rgba(accent);
    c[ImGuiCol_SliderGrabActive] = rgba(text);
    c[ImGuiCol_NavCursor] = rgba(accent);
    c[ImGuiCol_Separator] = rgba(border);
    c[ImGuiCol_ScrollbarBg] = rgba(panel);
    c[ImGuiCol_ScrollbarGrab] = rgba(IM_COL32(75,73,97,255));
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(IM_COL32(131,126,152,255));
    c[ImGuiCol_ScrollbarGrabActive] = rgba(accent);
    c[ImGuiCol_TextSelectedBg] = rgba(IM_COL32(139,103,249,125));
    c[ImGuiCol_PlotHistogram] = rgba(accent);
    c[ImGuiCol_TitleBg] = rgba(panel);
    c[ImGuiCol_TitleBgActive] = rgba(panel);
    c[ImGuiCol_ModalWindowDimBg] = rgba(IM_COL32(0, 0, 0, 160));
}

void loadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    char windowsDir[MAX_PATH]{};
    GetWindowsDirectoryA(windowsDir, MAX_PATH);
    const std::string fonts = std::string(windowsDir) + "\\Fonts\\";
    const auto load = [&](const char* name, float size) -> ImFont* {
        std::string file = fonts + name;
        if (GetFileAttributesA(file.c_str()) == INVALID_FILE_ATTRIBUTES) return nullptr;
        return io.Fonts->AddFontFromFileTTF(file.c_str(), s(size));
    };
    regular = load("segoeui.ttf", 17);
    if (!regular) {
        ImFontConfig config;
        config.SizePixels = s(16);
        regular = io.Fonts->AddFontDefault(&config);
    }
    strong=load("segoeuib.ttf",17);
    if(!strong)strong=regular;
    const int sceneRect=streetScene.reserve(io.Fonts);
    display=load("segoeuib.ttf",32.f/density);
    gameTypeface=display&&subtitle::attach(io.Fonts,display);
    if(!display)display=strong;
    streetScene.fill(io.Fonts,sceneRect);
    io.FontDefault = regular;
}

#include "animation_menu.inl"

void drawMenu() {
    ImGuiIO& io = ImGui::GetIO();
    const float width = (std::min)(s(1116), io.DisplaySize.x * .96f);
    const float height = (std::min)(s(702), io.DisplaySize.y * .95f);
    ImGui::SetNextWindowSize({width, height});
    ImGui::SetNextWindowPos({io.DisplaySize.x * .5f, io.DisplaySize.y * .5f}, ImGuiCond_Always, {.5f, .5f});
    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(9,8,17,111));
    if (ImGui::Begin("SyncMP##root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        constexpr float footerHeight = 34.f;
        const float bodyHeight = height - s(footerHeight);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v(14, 15));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, s(1));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(IM_COL32(19,19,29,255)));
        ImGui::BeginChild("sidebar", {s(212), bodyHeight}, ImGuiChildFlags_AlwaysUseWindowPadding);
        sidebar();
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::SameLine(0, 0);
        ImGui::BeginChild("body", {0, bodyHeight}, ImGuiChildFlags_AlwaysUseWindowPadding);

        const auto hp=ImGui::GetCursorScreenPos();
        const float available=ImGui::GetContentRegionAvail().x;
        auto* draw=ImGui::GetWindowDrawList();
        const float size=std::min(s(32), (available-s(98))*display->FontSize/
                                  display->CalcTextSizeA(display->FontSize,FLT_MAX,0,titles[page]).x);
        lettering(draw,display,size,offset(hp,0,1),text,titles[page],1.f);
        draw->AddLine(offset(hp,0,48),{hp.x+available,hp.y+s(48)},border);
        char closeLabel[32];
        if (state.hotkey >= VK_F1 && state.hotkey <= VK_F12) std::snprintf(closeLabel,sizeof(closeLabel),"F%d   ×",state.hotkey-VK_F1+1);
        else std::snprintf(closeLabel,sizeof(closeLabel),"Cerrar ×");
        ImGui::SetCursorScreenPos({hp.x+available-s(77),hp.y+s(2)});
        if(ImGui::Button(closeLabel,v(77,33)))close();
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Cerrar");
        ImGui::SetCursorScreenPos(offset(hp,0,63));
        if (page <= Accessories) modelBrowser();
        else if (page == Animations) animationBrowser();
        else if (page == Packs) packBrowser();
        else if (page == Performance) performance();
        else settings();
        ImGui::EndChild();
        ImGui::PopStyleVar(2);

        const auto p = ImGui::GetWindowPos();
        auto* dl = ImGui::GetWindowDrawList();
        const float y = p.y + bodyHeight;
        dl->AddRectFilled({p.x + 1, y}, {p.x + width - 1, p.y + height - 1}, bg, s(1), ImDrawFlags_RoundCornersBottom);
        dl->AddLine({p.x + 1, y}, {p.x + width - 1, y}, border);
        dl->AddCircleFilled({p.x + s(16), y + s(16)}, s(4), state.enabled ? green : amber);
        const char* mode = state.enabled ? "Activo" : "Pausado";
        dl->AddText({p.x + s(26), y + s(7)}, state.enabled ? green : amber, mode);
        std::string status = !state.message.empty() ? state.message : (state.server.empty() ? "SyncMP · Modelos locales" : state.server);
        dl->PushClipRect({p.x + s(106), y}, {p.x + width - s(12), p.y + height}, true);
        dl->AddText({p.x + s(106), y + s(7)}, muted, status.c_str());
        dl->PopClipRect();
    }
    ImGui::End();
}

LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (message == WM_NCDESTROY) {
        close();
        RemoveWindowSubclass(hwnd, proc, 0x53594E43);
        window = nullptr;
        return DefSubclassProc(hwnd, message, wp, lp);
    }
    if (!ready) return DefSubclassProc(hwnd, message, wp, lp);
    // SA-MP owns chat visibility and screenshots, even while ImGui has keyboard focus.
    if ((wp == VK_F7 || wp == VK_F8) &&
        (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP))
        return DefSubclassProc(hwnd, message, wp, lp);
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);

    if (message == WM_ACTIVATEAPP && !wp) close();
    if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && wp == static_cast<WPARAM>(state.hotkey)) {
        if (!(lp & (1L << 30)) && !menuKeyDown && (visible || !client::inputOpen())) {
            menuKeyDown = true;
            toggle();
            ignoreHotkeyUp = true;
            ImGui::SetCurrentContext(previous);
            return 0;
        }
        if (ignoreHotkeyUp) { ImGui::SetCurrentContext(previous); return 0; }
    }
    if ((message == WM_KEYUP || message == WM_SYSKEYUP) && wp == static_cast<WPARAM>(state.hotkey) && ignoreHotkeyUp) {
        menuKeyDown = false;
        ignoreHotkeyUp = false;
        ImGui::SetCurrentContext(previous);
        return 0;
    }
    if (visible && message == WM_KEYDOWN && wp == VK_ESCAPE) {
        close();
        ImGui::SetCurrentContext(previous);
        return 0;
    }
    bool handled = false;
    if (visible || message == WM_KILLFOCUS || message == WM_SETFOCUS) {
        handled = ImGui_ImplWin32_WndProcHandler(hwnd, message, wp, lp) != 0;
        if (visible) {
            switch (message) {
            case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
            case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
            case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR:
                handled = true;
                break;
            }
        }
    }
    ImGui::SetCurrentContext(previous);
    return handled ? 1 : DefSubclassProc(hwnd, message, wp, lp);
}

bool setup() {
    if (ready) return true;
    // RenderWare's GTA SA 1.0 US entry point from the local Plugin-SDK.
    device = reinterpret_cast<IDirect3DDevice9* (__cdecl*)()>(0x7F9D50)();
    if (!device) return false;
    D3DDEVICE_CREATION_PARAMETERS params{};
    if (FAILED(device->GetCreationParameters(&params)) || !params.hFocusWindow) return false;
    window = params.hFocusWindow;
    RECT bounds{};
    GetClientRect(window, &bounds);
    density = std::clamp(static_cast<float>(bounds.bottom) / 760.f, .76f, 1.12f);
    ImGuiContext* previous = ImGui::GetCurrentContext();
    context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = true;
    loadFonts();
    applyStyle();
    const bool win32 = ImGui_ImplWin32_Init(window);
    const bool dx9 = win32 && ImGui_ImplDX9_Init(device);
    if (!dx9 || !SetWindowSubclass(window, proc, 0x53594E43, 0)) {
        if (dx9) ImGui_ImplDX9_Shutdown();
        if (win32) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(context);
        context = nullptr;
        ImGui::SetCurrentContext(previous);
        window = nullptr;
        device = nullptr;
        return false;
    }
    ready = true;
    syncmp::startupNote("Interfaz lista");
    ImGui::SetCurrentContext(previous);
    return true;
}

void onReset();
void draw() {
    if (lost && ready && device && device->TestCooperativeLevel()==D3D_OK) onReset();
    if (lost || !setup()) return;
    if (state.hidden) return;
    const bool focused=GetForegroundWindow()==window;
    // El modo ventana puede consumir el mensaje del atajo antes del menu.
    // Consultar solo la tecla configurada, una vez por pulsacion y con GTA en primer plano.
    const bool down=focused && state.hotkey>=VK_F1 && state.hotkey<=VK_F12 &&
                    (GetKeyState(state.hotkey)&0x8000)!=0;
    if(down && !menuKeyDown && (visible || !client::inputOpen()))toggle();
    menuKeyDown=down;
    if (requestOpen && !visible && focused && !client::inputOpen()) toggle();
    const bool welcome=!visible&&GetTickCount64()<state.welcomeUntil;
    if (!visible&&!welcome) return;
    if (!focused || client::inputOpen()) { if(visible)close(); return; }
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    previewPending = false;
    if(welcome){
        auto* d=ImGui::GetForegroundDrawList();
        const float w=ImGui::GetIO().DisplaySize.x;
        ImVec2 p{w-s(297),s(28)};
        d->AddRectFilled(p,offset(p,273,82),IM_COL32(19,19,29,248),s(2));
        d->AddRectFilled(p,offset(p,4,82),accent);
        brand(d,offset(p,12,8));
        d->AddLine(offset(p,203,13),offset(p,203,69),border);
        char key[16];sprintf_s(key,"F%d",state.hotkey-VK_F1+1);
        lettering(d,display,s(22),offset(p,225,14),accent,key);
        d->AddText(offset(p,212,47),text,"/syncmp");
    } else { state.welcomeUntil=0; drawMenu(); }
    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);

    // Execute after rendering: catalogue callbacks may replace state.items.
    auto actions = std::move(pending);
    pending.clear();
    for (const Pending& action : actions) if (state.action) state.action(action.verb, action.item);
    if (pendingExport) {
        auto draft = std::move(*pendingExport);
        pendingExport.reset();
        if (state.exportPack) state.exportPack(draft);
    }
}

void onLost() {
    lost = true;
    releaseReference();
    state.compare = false;
    close();
    if (ready) {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context);
        ImGui_ImplDX9_InvalidateDeviceObjects();
        ImGui::SetCurrentContext(previous);
    }
}

void onReset() {
    lost = false;
    if (ready) {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context);
        ImGui_ImplDX9_CreateDeviceObjects();
        ImGui::SetCurrentContext(previous);
    }
}

void shutdown() {
    close();
    if (!ready) return;
    if (window) RemoveWindowSubclass(window, proc, 0x53594E43);
    releaseReference();
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui_ImplDX9_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext(context);
    if (previous != context) ImGui::SetCurrentContext(previous);
    ready = false;
    context = nullptr;
    device = nullptr;
    window = nullptr;
    lost = false;
}

} // namespace

bool open() { return visible; }

void close() {
    requestOpen = false;
    if (!visible) return;
    visible = false;
    client::cursor(false);
    if (window && GetCapture() == window) ReleaseCapture();
    if (context) {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context);
        ImGui::GetIO().ClearInputKeys();
        ImGui::GetIO().ClearInputMouse();
        ImGui::SetCurrentContext(previous);
    }
}

void toggle() {
    if (visible) { close(); return; }
    if (lost || !ready || client::inputOpen() || GetForegroundWindow()!=window) {
        if(!requestOpen)syncmp::startupNote("Apertura pendiente");
        requestOpen = true;
        return;
    }
    requestOpen = false;
    visible = true;
    syncmp::startupNote("Menu abierto");
    client::cursor(true);
}

void focusAnimations() {
    page = Animations;
    if (!visible) toggle();
}

void focusVehicles() {
    page = Cars;
    search[0] = '\0';
    if (!visible) toggle();
}

void focusCharacters() {
    page = Characters; search[0] = 0;
    if (!visible) toggle();
}
void focusLibrary() {
    page = Library; search[0] = 0;
    if (!visible) toggle();
}

void install() {
    if (registered) return;
    registered = true;
    plugin::Events::drawingEvent += draw;
    plugin::Events::d3dLostEvent += onLost;
    plugin::Events::d3dResetEvent += onReset;
    plugin::Events::shutdownRwEvent += shutdown;
}

} // namespace ui
