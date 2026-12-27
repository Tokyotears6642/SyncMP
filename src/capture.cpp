#include "capture.hpp"
#include <windows.h>
#include <d3d9.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <memory>
#include <mutex>
#include <functional>
#include <thread>
#include <variant>
#include <vector>

namespace syncmp::capture {
namespace {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
constexpr size_t maxScreenshots = 3;
constexpr size_t maxChatLines = 4096;
constexpr size_t maxImageBytes = 96 * 1024 * 1024;
constexpr wchar_t defaultFormat[] = L"%d_%m_%Y_%H_%M_%S";

struct Options {
    bool screenshots = true;
    bool highQuality = false;
    bool dual = false;
    bool logging = true;
    fs::path screenshotsPath;
    fs::path chatPath;
    std::wstring screenshotsFormat;
    std::wstring chatFormat;
};

struct ChatSession {
    fs::path directory;
    std::wstring format;
    HANDLE file = INVALID_HANDLE_VALUE;
    std::wstring name;
    bool failed = false;
    ~ChatSession() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
};

struct Pending {
    std::shared_ptr<const Options> options;
    std::time_t when;
    ULONGLONG expires;
};

struct Image {
    Pending requested;
    UINT width = 0, height = 0;
    std::vector<BYTE> bgr;
};

struct ChatLine {
    std::shared_ptr<ChatSession> session;
    std::time_t when;
    std::string text;
};

using Work = std::variant<Image, ChatLine>;

struct State {
    std::mutex mutex;
    std::condition_variable ready;
    std::shared_ptr<const Options> options;
    std::shared_ptr<ChatSession> chat;
    std::deque<Pending> pending;
    std::deque<Work> work;
    std::thread writer;
    size_t screenshots = 0;
    size_t chatLines = 0;
    bool closing = false;
    std::string note = "Capturas y chat sin configurar";
};

State& state() {
    // The game calls shutdown explicitly. Avoid joining a worker under DllMain's loader lock.
    static auto* instance = new State;
    return *instance;
}

std::wstring value(const fs::path& ini, const wchar_t* section, const wchar_t* key, const wchar_t* fallback) {
    wchar_t buffer[32768]{};
    GetPrivateProfileStringW(section, key, fallback, buffer, ARRAYSIZE(buffer), ini.c_str());
    std::wstring result(buffer);
    auto first = result.find_first_not_of(L" \t");
    if (first == std::wstring::npos) return {};
    return result.substr(first, result.find_last_not_of(L" \t") - first + 1);
}

bool enabled(const fs::path& ini, const wchar_t* section, const wchar_t* key, bool fallback) {
    auto setting = value(ini, section, key, fallback ? L"true" : L"false");
    if (setting == L"1" || !_wcsicmp(setting.c_str(), L"true") || !_wcsicmp(setting.c_str(), L"yes") || !_wcsicmp(setting.c_str(), L"on")) return true;
    if (setting == L"0" || !_wcsicmp(setting.c_str(), L"false") || !_wcsicmp(setting.c_str(), L"no") || !_wcsicmp(setting.c_str(), L"off")) return false;
    return fallback;
}

fs::path relativeTo(const fs::path& game, const std::wstring& setting) {
    return (game / fs::path(setting)).lexically_normal();
}

std::wstring timeName(std::time_t when, const std::wstring& format) {
    std::tm local{};
    localtime_s(&local, &when);
    std::wstring safeFormat;
    // MSVC invokes its invalid-parameter handler for unsupported strftime specifiers.
    // Keep literal unknown directives instead of letting an INI typo terminate GTA.
    const std::wstring allowed = L"aAbBcdHIjmMpSUwWxXyYZz%";
    for (size_t i = 0; i < format.size() && i < 256; ++i) {
        if (format[i] != L'%') {
            safeFormat += format[i];
        } else if (i + 1 < format.size() && allowed.find(format[i + 1]) != std::wstring::npos) {
            safeFormat += L'%';
            safeFormat += format[++i];
        } else {
            safeFormat += L"%%";
        }
    }
    wchar_t result[256]{};
    if (safeFormat.empty() || !wcsftime(result, ARRAYSIZE(result), safeFormat.c_str(), &local))
        wcsftime(result, ARRAYSIZE(result), defaultFormat, &local);
    std::wstring name(result);
    for (auto& c : name) if (c < 32 || std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos) c = L'_';
    if (name.size() > 180) name.resize(180);
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    if (name.empty()) return L"syncmp";
    const auto stem = name.substr(0, name.find(L'.'));
    const bool reserved = !_wcsicmp(stem.c_str(), L"CON") || !_wcsicmp(stem.c_str(), L"PRN") ||
        !_wcsicmp(stem.c_str(), L"AUX") || !_wcsicmp(stem.c_str(), L"NUL") ||
        (stem.size() == 4 && stem[3] >= L'1' && stem[3] <= L'9' &&
         (!_wcsnicmp(stem.c_str(), L"COM", 3) || !_wcsnicmp(stem.c_str(), L"LPT", 3)));
    return reserved ? L"_" + name : name;
}

std::wstring numbered(const std::wstring& name, unsigned index) {
    return index ? name + L"_" + std::to_wstring(index) : name;
}

bool writeAll(HANDLE file, const char* data, size_t size) {
    while (size) {
        DWORD written = 0;
        const DWORD length = static_cast<DWORD>((std::min)(size, size_t(65536)));
        if (!WriteFile(file, data, length, &written, nullptr) || written == 0) return false;
        data += written;
        size -= written;
    }
    return true;
}

bool openChat(ChatSession& chat, std::time_t when) {
    std::error_code error;
    fs::create_directories(chat.directory, error);
    if (error) return false;
    const auto base = timeName(when, chat.format);
    for (unsigned i = 0; i < 10000; ++i) {
        chat.name = numbered(base, i) + L".txt";
        const auto path = chat.directory / chat.name;
        chat.file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (chat.file != INVALID_HANDLE_VALUE) {
            constexpr char bom[] = "\xEF\xBB\xBF";
            return writeAll(chat.file, bom, sizeof(bom) - 1);
        }
        const auto lastError = GetLastError();
        if (lastError != ERROR_FILE_EXISTS && lastError != ERROR_ALREADY_EXISTS) return false;
    }
    return false;
}

bool storeLine(ChatLine& item) {
    auto& chat = *item.session;
    if (chat.failed) return false;
    if (chat.file == INVALID_HANDLE_VALUE && !openChat(chat, item.when)) {
        chat.failed = true;
        return false;
    }
    std::tm local{};
    localtime_s(&local, &item.when);
    char timestamp[24]{};
    std::strftime(timestamp, sizeof timestamp, "[%H:%M:%S] ", &local);
    while (!item.text.empty() && (item.text.back() == '\r' || item.text.back() == '\n')) item.text.pop_back();
    std::string record = timestamp + item.text + "\r\n";
    if (!writeAll(chat.file, record.data(), record.size())) {
        chat.failed = true;
        return false;
    }
    return true;
}

bool reserveScreenshot(const fs::path& directory, const std::wstring& base, bool png, bool jpeg,
                       fs::path& pngPath, fs::path& jpegPath) {
    std::error_code error;
    fs::create_directories(directory, error);
    if (error) return false;
    for (unsigned i = 0; i < 10000; ++i) {
        const auto stem = numbered(base, i);
        const auto candidatePng = directory / (stem + L".png");
        const auto candidateJpeg = directory / (stem + L".jpg");
        // Do not reuse the same stem, even for a different quality setting.
        if (fs::exists(candidatePng, error) || fs::exists(candidateJpeg, error)) continue;
        if (error) return false;
        bool collision = false;
        for (const auto& path : {png ? candidatePng : fs::path(), jpeg ? candidateJpeg : fs::path()}) {
            if (path.empty()) continue;
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                const auto lastError = GetLastError();
                if (!pngPath.empty()) DeleteFileW(pngPath.c_str());
                pngPath.clear();
                jpegPath.clear();
                if (lastError != ERROR_FILE_EXISTS && lastError != ERROR_ALREADY_EXISTS) return false;
                collision = true;
                break;
            }
            CloseHandle(file);
            if (path == candidatePng) pngPath = path;
            else jpegPath = path;
        }
        if (!collision) return true;
    }
    return false;
}

bool encode(IWICImagingFactory* factory, const Image& image, const fs::path& path, bool png) {
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> properties;
    const auto& container = png ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg;
    if (FAILED(factory->CreateStream(stream.GetAddressOf())) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(container, nullptr, encoder.GetAddressOf())) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), properties.GetAddressOf()))) return false;
    if (!png && properties) {
        PROPBAG2 property{};
        property.pstrName = const_cast<wchar_t*>(L"ImageQuality");
        VARIANT quality{};
        quality.vt = VT_R4;
        quality.fltVal = 0.90f;
        if (FAILED(properties->Write(1, &property, &quality))) return false;
    }
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(frame->Initialize(properties.Get())) &&
        SUCCEEDED(frame->SetSize(image.width, image.height)) &&
        SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR &&
        SUCCEEDED(frame->WritePixels(image.height, image.width * 3, static_cast<UINT>(image.bgr.size()),
                                     const_cast<BYTE*>(image.bgr.data()))) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

bool storeImage(IWICImagingFactory* factory, const Image& image) {
    const auto& options = *image.requested.options;
    fs::path pngPath, jpegPath;
    if (!factory || !reserveScreenshot(options.screenshotsPath, timeName(image.requested.when, options.screenshotsFormat),
        options.highQuality || options.dual, !options.highQuality || options.dual, pngPath, jpegPath)) return false;
    const bool pngOk = pngPath.empty() || encode(factory, image, pngPath, true);
    const bool jpegOk = jpegPath.empty() || encode(factory, image, jpegPath, false);
    if (!pngOk) DeleteFileW(pngPath.c_str());
    if (!jpegOk) DeleteFileW(jpegPath.c_str());
    return pngOk && jpegOk;
}

void writerLoop(State& s) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> factory;
    if (SUCCEEDED(com)) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()));
    for (;;) {
        Work task;
        {
            std::unique_lock lock(s.mutex);
            s.ready.wait(lock, [&] { return s.closing || !s.work.empty(); });
            if (s.work.empty()) break;
            task = std::move(s.work.front());
            s.work.pop_front();
        }
        const bool screenshot = std::holds_alternative<Image>(task);
        bool ok = false;
        try {
            ok = screenshot ? storeImage(factory.Get(), std::get<Image>(task)) : storeLine(std::get<ChatLine>(task));
        } catch (...) {}
        std::lock_guard lock(s.mutex);
        if (screenshot) {
            --s.screenshots;
            s.note = ok ? "Captura guardada" : "Error al guardar captura";
        } else {
            --s.chatLines;
            if (!ok) s.note = "Error al escribir el registro de chat";
        }
    }
    factory.Reset();
    if (SUCCEEDED(com)) CoUninitialize();
}

BYTE scale(unsigned component, unsigned maximum) {
    return static_cast<BYTE>((component * 255 + maximum / 2) / maximum);
}

bool readback(IDirect3DDevice9* device, Image& image) {
    ComPtr<IDirect3DSurface9> target, resolved, staging;
    D3DSURFACE_DESC desc{};
    if (!device || FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, target.GetAddressOf())) ||
        FAILED(target->GetDesc(&desc)) || !desc.Width || !desc.Height ||
        (uint64_t(desc.Width) * desc.Height * 3 > maxImageBytes)) return false;
    const auto format = desc.Format;
    const bool native32 = format == D3DFMT_X8R8G8B8 || format == D3DFMT_A8R8G8B8;
    const bool rgb565 = format == D3DFMT_R5G6B5;
    const bool rgb555 = format == D3DFMT_X1R5G5B5 || format == D3DFMT_A1R5G5B5;
    const bool rgb10 = format == D3DFMT_A2R10G10B10;
    if (!native32 && !rgb565 && !rgb555 && !rgb10) return false;
    if (desc.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(device->CreateRenderTarget(desc.Width, desc.Height, format, D3DMULTISAMPLE_NONE, 0, FALSE, resolved.GetAddressOf(), nullptr)) ||
            FAILED(device->StretchRect(target.Get(), nullptr, resolved.Get(), nullptr, D3DTEXF_NONE))) return false;
        target = std::move(resolved);
    }
    if (FAILED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, format, D3DPOOL_SYSTEMMEM, staging.GetAddressOf(), nullptr)) ||
        FAILED(device->GetRenderTargetData(target.Get(), staging.Get()))) return false;
    image.width = desc.Width;
    image.height = desc.Height;
    image.bgr.resize(size_t(desc.Width) * desc.Height * 3);
    D3DLOCKED_RECT locked{};
    if (FAILED(staging->LockRect(&locked, nullptr, D3DLOCK_READONLY))) return false;
    for (UINT y = 0; y < desc.Height; ++y) {
        const auto* source = static_cast<const BYTE*>(locked.pBits) + ptrdiff_t(y) * locked.Pitch;
        auto* dest = image.bgr.data() + size_t(y) * desc.Width * 3;
        for (UINT x = 0; x < desc.Width; ++x) {
            if (native32) {
                dest[0] = source[4 * x];
                dest[1] = source[4 * x + 1];
                dest[2] = source[4 * x + 2];
            } else if (rgb10) {
                const auto pixel = reinterpret_cast<const uint32_t*>(source)[x];
                dest[0] = scale(pixel & 1023, 1023);
                dest[1] = scale((pixel >> 10) & 1023, 1023);
                dest[2] = scale((pixel >> 20) & 1023, 1023);
            } else {
                const auto pixel = reinterpret_cast<const uint16_t*>(source)[x];
                dest[0] = scale(pixel & 31, 31);
                dest[1] = scale((pixel >> 5) & (rgb565 ? 63 : 31), rgb565 ? 63 : 31);
                dest[2] = scale((pixel >> (rgb565 ? 11 : 10)) & 31, 31);
            }
            dest += 3;
        }
    }
    staging->UnlockRect();
    return true;
}
}

void configure(const fs::path& game, const fs::path& ini) {
    auto& s = state();
    try {
        auto options = std::make_shared<Options>();
        const auto path = fs::absolute(game / ini);
        options->screenshots = enabled(path, L"BetterScreenshots", L"Enabled", true);
        options->highQuality = enabled(path, L"BetterScreenshots", L"HighQualityScreenshots", false);
        options->dual = enabled(path, L"BetterScreenshots", L"DualScreenshots", false);
        options->logging = enabled(path, L"ChatLogging", L"Enabled", true);
        options->screenshotsFormat = value(path, L"BetterScreenshots", L"ScreenshotFormat", defaultFormat);
        options->chatFormat = value(path, L"ChatLogging", L"ChatlogFormat", defaultFormat);
        const auto configuredScreenPath = value(path, L"BetterScreenshots", L"ScreenshotPath", L"");
        if (!configuredScreenPath.empty()) {
            options->screenshotsPath = relativeTo(game, configuredScreenPath);
        } else {
            wchar_t documents[MAX_PATH]{};
            options->screenshotsPath = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents))
                ? fs::path(documents) / L"GTA San Andreas User Files" / L"SAMP" / L"screens" : game / L"screenshots";
        }
        const auto chatPath = value(path, L"ChatLogging", L"ChatlogPath", L"./logs/");
        options->chatPath = relativeTo(game, chatPath.empty() ? L"./logs/" : chatPath);
        std::lock_guard lock(s.mutex);
        if (!s.writer.joinable()) {
            s.closing = false;
            s.writer = std::thread(writerLoop, std::ref(s));
        }
        if (!options->logging) s.chat.reset();
        else if (!s.chat || s.chat->directory != options->chatPath || s.chat->format != options->chatFormat) {
            auto chat = std::make_shared<ChatSession>();
            chat->directory = options->chatPath;
            chat->format = options->chatFormat;
            s.chat = std::move(chat);
        }
        s.options = std::move(options);
        s.note = "Capturas y chat configurados";
    } catch (...) {
        std::lock_guard lock(s.mutex);
        s.note = "Error al configurar capturas y chat";
    }
}

bool request() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.options || !s.options->screenshots || s.closing || s.screenshots >= maxScreenshots) return false;
    try {
        s.pending.push_back({s.options, std::time(nullptr), GetTickCount64() + 5000});
        ++s.screenshots;
        s.note = "Captura solicitada";
        return true;
    } catch (...) {
        return false;
    }
}

void draw(IDirect3DDevice9* device) {
    auto& s = state();
    Pending capture;
    {
        std::lock_guard lock(s.mutex);
        if (s.closing || s.pending.empty()) return;
        capture = std::move(s.pending.front());
        s.pending.pop_front();
    }
    Image image;
    image.requested = capture;
    try {
        const bool ok = readback(device, image);
        std::lock_guard lock(s.mutex);
        if (ok && !s.closing) {
            s.work.emplace_back(std::move(image));
            s.ready.notify_one();
        } else if (!s.closing && GetTickCount64() < capture.expires) {
            s.pending.push_front(std::move(capture));
        } else {
            --s.screenshots;
            s.note = "No se pudo capturar la imagen";
        }
    } catch (...) {
        std::lock_guard lock(s.mutex);
        --s.screenshots;
        s.note = "Error al leer la captura";
    }
}

void line(std::string_view text) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.chat || s.closing || text.empty()) return;
    if (s.chatLines >= maxChatLines) {
        s.note = "Cola del registro de chat saturada";
        return;
    }
    try {
        s.work.emplace_back(ChatLine{s.chat, std::time(nullptr), std::string(text)});
        ++s.chatLines;
        s.ready.notify_one();
    } catch (...) {
        s.note = "Error al registrar chat";
    }
}

void shutdown() {
    auto& s = state();
    {
        std::lock_guard lock(s.mutex);
        s.closing = true;
        s.screenshots -= s.pending.size();
        s.pending.clear();
        s.chat.reset();
        s.options.reset();
        s.ready.notify_one();
    }
    if (s.writer.joinable()) s.writer.join();
}

std::string status() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    return s.note;
}
}
