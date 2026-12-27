#include "chatlog.hpp"
#include <windows.h>
#include <algorithm>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <memory>
#include <mutex>
#include <functional>
#include <thread>

namespace syncmp::chatlog {
namespace {
namespace fs = std::filesystem;
constexpr size_t maxChatLines = 4096;
constexpr wchar_t defaultFormat[] = L"%d_%m_%Y_%H_%M_%S";

struct Options {
    bool logging = true;
    fs::path chatPath;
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

struct ChatLine {
    std::shared_ptr<ChatSession> session;
    std::time_t when;
    std::string text;
};

struct State {
    std::mutex mutex;
    std::condition_variable ready;
    std::shared_ptr<ChatSession> chat;
    std::deque<ChatLine> work;
    std::thread writer;
    size_t chatLines = 0;
    bool closing = false;
    std::string note = "Registro de chat sin configurar";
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

void writerLoop(State& s) {
    for (;;) {
        ChatLine task;
        {
            std::unique_lock lock(s.mutex);
            s.ready.wait(lock, [&] { return s.closing || !s.work.empty(); });
            if (s.work.empty()) break;
            task = std::move(s.work.front());
            s.work.pop_front();
        }
        bool ok = false;
        try {
            ok = storeLine(task);
        } catch (...) {}
        std::lock_guard lock(s.mutex);
        --s.chatLines;
        if (!ok) s.note = "Error al escribir el registro de chat";
    }
}
}

void configure(const fs::path& game, const fs::path& ini) {
    auto& s = state();
    try {
        auto options = std::make_shared<Options>();
        const auto path = fs::absolute(game / ini);
        options->logging = enabled(path, L"ChatLogging", L"Enabled", true);
        options->chatFormat = value(path, L"ChatLogging", L"ChatlogFormat", defaultFormat);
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
        s.note = "Registro de chat configurado";
    } catch (...) {
        std::lock_guard lock(s.mutex);
        s.note = "Error al configurar el registro de chat";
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
        s.chat.reset();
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
