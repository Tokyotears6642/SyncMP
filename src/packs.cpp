#include "packs.hpp"
#include "../vendor/json/json.hpp"
#include "../vendor/miniz/miniz_tinfl.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace syncmp::packs {
namespace {
using Json = nlohmann::json;
using Bytes = std::vector<unsigned char>;
using Files = std::map<std::string, Bytes>;
constexpr size_t maxArchive = 80 * 1024 * 1024, maxContent = 64 * 1024 * 1024;
constexpr size_t maxResource = 32 * 1024 * 1024, maxMeta = 256 * 1024;
constexpr size_t maxFiles = 256;
constexpr auto manifestName = "manifest.json";
constexpr auto metaName = ".syncmp.json";

void need(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

std::string fold(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

bool reserved(const std::string& s) {
    auto name = fold(s.substr(0, s.find('.')));
    return name == "con" || name == "prn" || name == "aux" || name == "nul" ||
        (name.size() == 4 && (name.starts_with("com") || name.starts_with("lpt")) &&
         name[3] >= '1' && name[3] <= '9');
}

bool validNick(const std::string& s) {
    return !s.empty() && s.size() <= 24 && s.back() != '.' && !reserved(s) &&
        s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$@.[]()=-") == s.npos;
}

bool validName(const std::string& s) {
    return !s.empty() && s.size() <= 48 && !reserved(s) &&
        s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == s.npos;
}

bool validHash(const std::string& s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}

bool category(const std::string& s) {
    return s == "Skins" || s == "Vehicles" || s == "Weapons" || s == "Accessories";
}

bool preview(const std::string& s) { return s == "preview.png" || s == "preview.jpg"; }

void resourcePath(const std::string& path) {
    if (preview(path)) return;
    auto slash = path.find('/');
    auto dot = path.rfind('.');
    need(slash != path.npos && dot != path.npos && dot > slash &&
         category(path.substr(0, slash)) && validName(path.substr(slash + 1, dot - slash - 1)),
         "Ruta de recurso no permitida.");
    auto ext = path.substr(dot);
    need(ext == ".dff" || ext == ".txd" || (ext == ".ini" && path.starts_with("Accessories/")),
         "Extension de recurso no permitida.");
}

std::wstring utf16(std::string_view s) {
    if (s.empty()) return {};
    auto n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    need(n > 0, "Texto UTF-8 invalido.");
    std::wstring result(n, L'\0');
    need(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), result.data(), n) == n,
         "Texto UTF-8 invalido.");
    return result;
}

void display(const Json& value, size_t max) {
    need(value.is_string(), "Nombre, autor o version invalidos.");
    auto text = utf16(value.get<std::string>());
    size_t count = 0;
    bool nonspace = false;
    for (auto c : text) {
        need(c >= 32 && c != 127, "Nombre, autor o version invalidos.");
        if (c < 0xdc00 || c > 0xdfff) ++count;
        WORD type = 0;
        GetStringTypeW(CT_CTYPE1, &c, 1, &type);
        if (!(type & C1_SPACE)) nonspace = true;
    }
    need(nonspace && count <= max, "Nombre, autor o version invalidos.");
}

std::string trim(std::string s) {
    auto begin = s.find_first_not_of(" \t\r\n\v\f");
    return begin == s.npos ? "" : s.substr(begin, s.find_last_not_of(" \t\r\n\v\f") - begin + 1);
}

void anchor(const Bytes& data) {
    need(data.size() <= 4096, "INI demasiado grande.");
    std::string text(data.begin(), data.end());
    utf16(text);
    if (text.starts_with("\xef\xbb\xbf")) text.erase(0, 3);
    static const std::regex section(R"(\[[A-Za-z0-9_-]{1,32}\])");
    static const std::regex number(R"([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)");
    static const std::set<std::string> allowed{"bone","x","y","z","rx","ry","rz","sx","sy","sz"};
    std::set<std::string> seen;
    for (size_t start = 0; start < text.size();) {
        auto end = text.find_first_of("\r\n", start);
        auto line = trim(text.substr(start, end == text.npos ? end : end - start));
        start = end == text.npos ? text.size() : end + 1;
        if (line.empty() || line.front() == '#' || line.front() == ';' ||
            std::regex_match(line, section)) continue;
        auto eq = line.find('=');
        need(eq != line.npos, "INI de anclaje invalido.");
        auto key = fold(trim(line.substr(0, eq)));
        auto value = trim(line.substr(eq + 1));
        need(allowed.contains(key) && seen.insert(key).second && std::regex_match(value, number),
             "INI de anclaje invalido.");
        need(std::isfinite(std::strtod(value.c_str(), nullptr)), "INI de anclaje invalido.");
    }
    need(!seen.empty(), "INI de anclaje sin campos.");
}

uint16_t u16(const Bytes& b, size_t p) {
    need(p <= b.size() && b.size() - p >= 2, "ZIP truncado.");
    return uint16_t(b[p]) | (uint16_t(b[p + 1]) << 8);
}

uint32_t u32(const Bytes& b, size_t p) {
    return uint32_t(u16(b, p)) | (uint32_t(u16(b, p + 2)) << 16);
}

void resource(const std::string& path, const Bytes& data) {
    resourcePath(path);
    need(!data.empty() && data.size() <= maxResource, "Tamano de recurso invalido.");
    if (preview(path)) {
        static const Bytes png{0x89,'P','N','G',13,10,26,10}, jpg{0xff,0xd8};
        auto& sig = path.ends_with(".png") ? png : jpg;
        need(data.size() <= 2 * 1024 * 1024 && data.size() >= sig.size() &&
             std::equal(sig.begin(), sig.end(), data.begin()), "Vista previa invalida.");
    } else if (path.ends_with(".ini")) {
        anchor(data);
    } else {
        need(data.size() >= 12 && u32(data, 0) == (path.ends_with(".dff") ? 0x10 : 0x16) &&
             u32(data, 4) <= data.size() - 12, "Cabecera RenderWare invalida.");
    }
}

template<class Inventory> void pairs(const Inventory& files) {
    std::map<std::string, std::set<std::string>> stems;
    for (const auto& [path, data] : files) {
        if (preview(path)) continue;
        auto dot = path.rfind('.');
        stems[fold(path.substr(0, dot))].insert(path.substr(dot + 1));
    }
    need(!stems.empty(), "El pack no contiene recursos.");
    for (const auto& [stem, extensions] : stems) {
        if (stem.starts_with("vehicles/") && extensions == std::set<std::string>{"txd"}) continue;
        need(extensions.contains("dff") && extensions.contains("txd"), "Falta un par DFF/TXD.");
    }
}

std::string sha256(const Bytes& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    Bytes buffer;
    struct Guard {
        BCRYPT_ALG_HANDLE& alg;
        BCRYPT_HASH_HANDLE& hash;
        ~Guard() { if (hash) BCryptDestroyHash(hash); if (alg) BCryptCloseAlgorithmProvider(alg, 0); }
    } guard{alg, hash};
    DWORD length = 0, n = 0;
    need(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
         BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&length),
                           sizeof length, &n, 0) >= 0, "SHA-256 no disponible.");
    buffer.resize(length);
    std::array<unsigned char, 32> digest{};
    need(BCryptCreateHash(alg, &hash, buffer.data(), length, nullptr, 0, 0) >= 0 &&
         BCryptHashData(hash, const_cast<PUCHAR>(data.data()), ULONG(data.size()), 0) >= 0 &&
         BCryptFinishHash(hash, digest.data(), ULONG(digest.size()), 0) >= 0, "SHA-256 fallido.");
    std::string result;
    for (auto b : digest) {
        result += "0123456789abcdef"[b >> 4];
        result += "0123456789abcdef"[b & 15];
    }
    return result;
}

uint32_t crc32(const Bytes& data) {
    static const auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < values.size(); ++i) {
            auto v = i;
            for (int j = 0; j < 8; ++j) v = (v >> 1) ^ (0xedb88320u & (0u - (v & 1)));
            values[i] = v;
        }
        return values;
    }();
    uint32_t crc = 0xffffffff;
    for (auto byte : data) crc = table[(crc ^ byte) & 255] ^ (crc >> 8);
    return crc ^ 0xffffffff;
}

Json parse(const Bytes& data) {
    std::vector<std::set<std::string>> keys;
    return Json::parse(data.begin(), data.end(), [&](int depth, Json::parse_event_t event, Json& node) {
        need(depth <= 10, "JSON demasiado profundo.");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::key)
            need(keys.back().insert(node.get<std::string>()).second, "Clave JSON duplicada.");
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        return true;
    });
}

bool fields(const Json& value, std::initializer_list<const char*> names) {
    if (!value.is_object() || value.size() != names.size()) return false;
    for (auto key : names) if (!value.contains(key)) return false;
    return true;
}

std::string validateManifest(const Json& m, const Files& files) {
    need(fields(m, {"format","nick","name","author","version","preview","files"}) &&
         m["format"].is_number_integer() && m["format"] == 1 && m["nick"].is_string(),
         "Manifiesto invalido.");
    auto nick = m["nick"].get<std::string>();
    need(validNick(nick), "Nick no valido.");
    display(m["name"], 120);
    display(m["author"], 120);
    display(m["version"], 64);
    auto& view = m["preview"];
    auto png = files.contains("preview.png"), jpg = files.contains("preview.jpg");
    need((!png && !jpg && view.is_null()) || (png && !jpg && view == "preview.png") ||
         (jpg && !png && view == "preview.jpg"), "Vista previa inconsistente.");
    auto& inventory = m["files"];
    need(inventory.is_array() && inventory.size() == files.size(), "Inventario incompleto.");
    std::set<std::string> seen;
    for (const auto& item : inventory) {
        need(fields(item, {"path","size","sha256"}) && item["path"].is_string() &&
             item["size"].is_number_integer() && item["sha256"].is_string(), "Entrada de manifiesto invalida.");
        auto path = item["path"].get<std::string>();
        auto digest = item["sha256"].get<std::string>();
        auto it = files.find(path);
        need(seen.insert(path).second && it != files.end() && validHash(digest) &&
             item["size"] == it->second.size() && sha256(it->second) == digest,
             "Inventario o SHA-256 inconsistente.");
    }
    pairs(files);
    return nick;
}

struct Pack { Json manifest; Files files; std::string digest, nick; };

Pack unpack(const Bytes& zip) {
    Pack pack;
    pack.digest = sha256(zip);
    need(zip.size() >= 22, "ZIP invalido.");
    size_t end = zip.size() - 22;
    while (u32(zip, end) != 0x06054b50 || end + 22 + u16(zip, end + 20) != zip.size()) {
        need(end && zip.size() - end < 65557, "Directorio ZIP no encontrado.");
        --end;
    }
    size_t count = u16(zip, end + 10), central = u32(zip, end + 16), centralSize = u32(zip, end + 12);
    need(u16(zip, end + 4) == 0 && u16(zip, end + 6) == 0 && u16(zip, end + 8) == count &&
         count > 1 && count <= maxFiles + 1 && central <= end && centralSize == end - central,
         "Directorio ZIP invalido.");
    size_t pos = central, total = 0;
    std::set<std::string> seen;
    std::vector<std::pair<size_t, size_t>> spans;
    for (size_t i = 0; i < count; ++i) {
        need(pos <= end && end - pos >= 46 && u32(zip, pos) == 0x02014b50, "Entrada ZIP invalida.");
        auto flags = u16(zip, pos + 8), method = u16(zip, pos + 10);
        auto crc = u32(zip, pos + 16), packed = u32(zip, pos + 20), size = u32(zip, pos + 24);
        auto nameLen = u16(zip, pos + 28), extraLen = u16(zip, pos + 30), commentLen = u16(zip, pos + 32);
        auto attrs = u32(zip, pos + 38), local = u32(zip, pos + 42);
        auto kind = (attrs >> 16) & 0170000;
        need(!(flags & ~0x080e) && (method == 0 || method == 8) &&
             u16(zip, pos + 34) == 0 && !(attrs & 0x410) && (kind == 0 || kind == 0100000) &&
             size && size <= maxResource && packed && nameLen &&
             size_t(nameLen) + extraLen + commentLen <= end - pos - 46,
             "Entrada ZIP no permitida.");
        std::string path(zip.begin() + pos + 46, zip.begin() + pos + 46 + nameLen);
        need(seen.insert(fold(path)).second, "Entrada ZIP duplicada.");
        if (path == manifestName) need(size <= 128 * 1024, "Manifiesto demasiado grande.");
        else resourcePath(path);
        total += size;
        need(total <= maxContent, "Contenido descomprimido demasiado grande.");
        pos += 46 + size_t(nameLen) + extraLen + commentLen;
        need(local <= central && central - local >= 30 && u32(zip, local) == 0x04034b50 &&
             u16(zip, local + 6) == flags && u16(zip, local + 8) == method &&
             u16(zip, local + 26) == nameLen, "Cabecera local ZIP invalida.");
        size_t offset = size_t(local) + 30 + nameLen + u16(zip, local + 28);
        need(offset <= central && packed <= central - offset &&
             std::equal(path.begin(), path.end(), zip.begin() + local + 30), "Ruta ZIP inconsistente.");
        auto localCrc = u32(zip, local + 14), localPacked = u32(zip, local + 18), localSize = u32(zip, local + 22);
        size_t last = offset + packed;
        if (flags & 8) {
            need((!localCrc || localCrc == crc) && (!localPacked || localPacked == packed) &&
                 (!localSize || localSize == size), "Cabecera ZIP inconsistente.");
            if (central - last >= 16 && u32(zip, last) == 0x08074b50) last += 4;
            need(central - last >= 12 && u32(zip, last) == crc && u32(zip, last + 4) == packed &&
                 u32(zip, last + 8) == size, "Descriptor ZIP inconsistente.");
            last += 12;
        } else {
            need(localCrc == crc && localPacked == packed && localSize == size, "Cabecera ZIP inconsistente.");
        }
        spans.emplace_back(local, last);
        Bytes content(size);
        if (method == 0) {
            need(packed == size, "Tamano ZIP inconsistente.");
            std::copy_n(zip.begin() + offset, size, content.begin());
        } else {
            tinfl_decompressor stream;
            tinfl_init(&stream);
            size_t in = packed, out = size;
            need(tinfl_decompress(&stream, zip.data() + offset, &in, content.data(), content.data(), &out,
                                  TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE &&
                 in == packed && out == size, "Deflate invalido.");
        }
        need(crc32(content) == crc, "CRC ZIP inconsistente.");
        if (path == manifestName) pack.manifest = parse(content);
        else { resource(path, content); pack.files.emplace(path, std::move(content)); }
    }
    need(pos == end, "Directorio ZIP inconsistente.");
    std::sort(spans.begin(), spans.end());
    size_t next = 0;
    for (auto [first, last] : spans) {
        need(first == next, "Entradas ZIP superpuestas o extranas.");
        next = last;
    }
    need(next == central, "ZIP inconsistente.");
    pack.nick = validateManifest(pack.manifest, pack.files);
    return pack;
}

struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE h) : value(h) {}
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    operator HANDLE() const { return value; }
    bool valid() const { return value != INVALID_HANDLE_VALUE; }
};

std::string filename(const fs::path& p) {
    auto utf = p.filename().u8string();
    return {reinterpret_cast<const char*>(utf.data()), utf.size()};
}

DWORD attrs(const fs::path& path) {
    auto a = GetFileAttributesW(path.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) {
        auto error = GetLastError();
        need(error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND, "No se pudo inspeccionar la ruta.");
        return a;
    }
    need(!(a & FILE_ATTRIBUTE_REPARSE_POINT), "Enlace o junction no permitido.");
    return a;
}

bool present(const fs::path& path) { return attrs(path) != INVALID_FILE_ATTRIBUTES; }

void directory(const fs::path& path) {
    auto a = attrs(path);
    need(a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY), "Directorio inseguro o ausente.");
}

fs::path checked(const fs::path& input, bool create) {
    auto path = fs::absolute(input).lexically_normal();
    need(!path.empty() && !path.root_path().empty(), "Ruta invalida.");
    auto current = path.root_path();
    directory(current);
    auto relative = path.relative_path();
    for (auto it = relative.begin(); it != relative.end(); ++it) {
        if (it->empty()) continue;
        current /= *it;
        bool last = std::next(it) == relative.end();
        auto a = attrs(current);
        if (a == INVALID_FILE_ATTRIBUTES && create) {
            need(CreateDirectoryW(current.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS,
                 "No se pudo crear directorio.");
            a = attrs(current);
        }
        if (!last || create)
            need(a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY), "Directorio inseguro o ausente.");
    }
    return path;
}

void regularHandle(const Handle& file) {
    BY_HANDLE_FILE_INFORMATION info{};
    need(file.valid() && GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, &info) &&
         !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) &&
         info.nNumberOfLinks == 1, "Archivo ausente o inseguro.");
}

Bytes readFile(const fs::path& path, size_t maximum) {
    auto safe = checked(path, false);
    Handle file(CreateFileW(safe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    regularHandle(file);
    LARGE_INTEGER size{};
    need(GetFileSizeEx(file, &size) && size.QuadPart >= 0 && uint64_t(size.QuadPart) <= maximum,
         "Archivo demasiado grande.");
    Bytes result(static_cast<size_t>(size.QuadPart));
    DWORD bytes = 0;
    need(ReadFile(file, result.data(), DWORD(result.size()), &bytes, nullptr) && bytes == result.size(),
         "Lectura de archivo fallida.");
    return result;
}

void writeFile(const fs::path& path, const Bytes& data) {
    auto safe = checked(path, false);
    Handle file(CreateFileW(safe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    regularHandle(file);
    DWORD bytes = 0;
    need(WriteFile(file, data.data(), DWORD(data.size()), &bytes, nullptr) &&
         bytes == data.size() && FlushFileBuffers(file), "Escritura de archivo fallida.");
}

void writeJson(const fs::path& path, const Json& json) {
    auto text = json.dump();
    writeFile(path, Bytes(text.begin(), text.end()));
}

struct Lock {
    Handle file;
    OVERLAPPED overlap{};
    explicit Lock(const fs::path& path)
        : file(CreateFileW(checked(path, false).c_str(), GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_FLAG_OPEN_REPARSE_POINT, nullptr)) {
        regularHandle(file);
        need(LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &overlap), "No se pudo bloquear Packs.");
        LARGE_INTEGER size{};
        need(GetFileSizeEx(file, &size), "No se pudo inspeccionar el bloqueo.");
        if (!size.QuadPart) {
            DWORD written = 0;
            need(WriteFile(file, "0", 1, &written, nullptr) && written == 1, "No se pudo preparar el bloqueo.");
        }
    }
    ~Lock() { UnlockFileEx(file, 0, 1, 0, &overlap); }
};

fs::path findTarget(const fs::path& packs, const std::string& nick) {
    need(validNick(nick), "Nick no valido.");
    auto wnick = utf16(nick);
    fs::path result;
    for (const auto& e : fs::directory_iterator(packs)) {
        auto name = e.path().filename().wstring();
        if (CompareStringOrdinal(name.c_str(), int(name.size()), wnick.c_str(), int(wnick.size()), TRUE) != CSTR_EQUAL)
            continue;
        need(result.empty(), "Existen carpetas de Nick ambiguas.");
        result = e.path();
    }
    return result.empty() ? packs / wnick : result;
}

Files localFiles(const fs::path& folder) {
    directory(folder);
    Files files;
    std::set<std::string> seen;
    size_t total = 0;
    auto add = [&](const std::string& path, const fs::path& physical) {
        resourcePath(path);
        need(seen.insert(fold(path)).second && files.size() < maxFiles, "Inventario de instalacion invalido.");
        auto data = readFile(physical, maxResource);
        resource(path, data);
        total += data.size();
        need(total <= maxContent, "Contenido instalado demasiado grande.");
        files.emplace(path, std::move(data));
    };
    for (auto& entry : fs::directory_iterator(folder)) {
        auto name = filename(entry.path());
        if (name == metaName) continue;
        if (preview(name)) { add(name, entry.path()); continue; }
        need(category(name), "Elemento de instalacion no administrado.");
        directory(entry.path());
        for (auto& child : fs::directory_iterator(entry.path())) {
            auto leaf = filename(child.path());
            auto dot = leaf.rfind('.');
            if (dot != leaf.npos) leaf = leaf.substr(0, dot) + fold(leaf.substr(dot));
            add(name + "/" + leaf, child.path());
        }
    }
    return files;
}

Json localMeta(const fs::path& path, const std::string& nick) {
    if (!present(path)) return nullptr;
    directory(path);
    if (!present(path / metaName)) return nullptr;
    auto meta = parse(readFile(path / metaName, maxMeta));
    need((fields(meta, {"manifest","sha256"}) || fields(meta, {"manifest","sha256","origin"})) &&
         meta["sha256"].is_string() && validHash(meta["sha256"].get<std::string>()) &&
         (!meta.contains("origin") || meta["origin"].is_null() || meta["origin"].is_string()),
         "Metadatos de instalacion invalidos.");
    auto actual = validateManifest(meta["manifest"], localFiles(path));
    need(fold(actual) == fold(nick), "Identidad del pack instalado invalida.");
    return meta;
}

std::string metaOrigin(const Json& meta) {
    return meta.contains("origin") && meta["origin"].is_string() ? meta["origin"].get<std::string>() : "";
}

void move(const fs::path& from, const fs::path& to) {
    auto src = checked(from, false), dst = checked(to, false);
    need(!present(dst) && MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_WRITE_THROUGH),
         "No se pudo mover la carpeta del pack.");
}

void safeTree(const fs::path& path) {
    auto a = attrs(path);
    if (a == INVALID_FILE_ATTRIBUTES) return;
    if (a & FILE_ATTRIBUTE_DIRECTORY) {
        for (const auto& child : fs::directory_iterator(path)) safeTree(child.path());
    } else {
        Handle file(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        regularHandle(file);
    }
}

void discard(const fs::path& path) {
    safeTree(path);
    fs::remove_all(path);
}

fs::path workspace(const fs::path& local, const std::string& prefix) {
    for (int attempt = 0; attempt < 8; ++attempt) {
        std::array<unsigned char, 16> random{};
        need(BCryptGenRandom(nullptr, random.data(), ULONG(random.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0,
             "No se pudo crear directorio temporal.");
        std::string name = prefix;
        for (auto b : random) { name += "0123456789abcdef"[b >> 4]; name += "0123456789abcdef"[b & 15]; }
        auto path = local / name;
        if (CreateDirectoryW(path.c_str(), nullptr)) return path;
        need(GetLastError() == ERROR_ALREADY_EXISTS, "No se pudo crear directorio temporal.");
    }
    throw std::runtime_error("No se pudo crear directorio temporal.");
}

bool samePart(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), int(a.size()), b.c_str(), int(b.size()), TRUE) == CSTR_EQUAL;
}

std::vector<std::wstring> relativeParts(const fs::path& path, const fs::path& base) {
    auto part = path.begin();
    for (const auto& expected : base) {
        if (part == path.end() || !samePart(part->wstring(), expected.wstring())) return {};
        ++part;
    }
    std::vector<std::wstring> parts;
    for (; part != path.end(); ++part) {
        auto text = part->wstring();
        need(!text.empty() && text.back() != L'.' && text.back() != L' ' &&
             text.find_first_of(L":<>\"|?*") == text.npos, "Ruta de origen insegura.");
        parts.push_back(std::move(text));
    }
    return parts;
}

fs::path librarySource(const fs::path& root, const ExportFile& entry) {
    auto path = checked(entry.source, false);
    auto slash = entry.path.find('/'), dot = entry.path.rfind('.');
    auto cat = utf16(entry.path.substr(0, slash)), ext = utf16(entry.path.substr(dot));
    need(samePart(path.extension().wstring(), ext), "La extension del origen no coincide.");
    auto p = relativeParts(path, root);
    auto at = [&](size_t i, const wchar_t* text) { return i < p.size() && samePart(p[i], text); };
    auto folder = [&](size_t i) {
        return (p.size() == i + 2 && samePart(p[i], cat)) ||
               (p.size() == i + 1 && cat == L"Skins" && samePart(path.stem().wstring(), L"skin"));
    };
    bool allowed = (at(0, L"Global") && folder(1)) ||
                   ((at(0, L"Characters") || at(0, L"Players") || at(0, L"Packs")) && folder(2)) ||
                   (at(0, L"Plates") && p.size() == 2 && cat == L"Vehicles") ||
                   (at(0, L"Servers") && ((at(2, L"Global") && folder(3)) ||
                    (at(2, L"Characters") && folder(4)) ||
                    (at(2, L"Plates") && p.size() == 4 && cat == L"Vehicles"))) ||
                   (at(0, L"Settings") && at(1, L"Accessories") && p.size() == 3 &&
                    cat == L"Accessories" && ext == L".ini");
    if (allowed && at(0, L"Packs")) {
        auto metadata = root / p[0] / p[1] / metaName;
        if (present(metadata)) {
            auto meta = parse(readFile(metadata, maxMeta));
            need(meta.is_object() && (!meta.contains("origin") || meta["origin"].is_null() || meta["origin"] == ""),
                 "El pack remoto no esta disponible para exportar.");
        }
    }
    if (p.empty()) {
        auto legacy = relativeParts(path, root.parent_path());
        allowed = legacy.size() >= 2 && (samePart(legacy[0], L"custom_models") ||
                                         samePart(legacy[0], L"custom_vehicles"));
    }
    need(allowed, "El archivo seleccionado no pertenece a la biblioteca de SyncMP.");
    return path;
}

void append16(Bytes& data, uint16_t value) {
    data.push_back(static_cast<unsigned char>(value));
    data.push_back(static_cast<unsigned char>(value >> 8));
}

void append32(Bytes& data, uint32_t value) {
    append16(data, static_cast<uint16_t>(value));
    append16(data, static_cast<uint16_t>(value >> 16));
}

class StoredZip {
    const Handle& file;
    uint32_t offset = 0;
    struct Entry { std::string path; uint32_t crc, size, offset; };
    std::vector<Entry> entries;

    void write(const Bytes& bytes) {
        DWORD written = 0;
        need(bytes.size() <= maxArchive - offset, "El syncpack supera 80 MiB.");
        need(WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr) && written == bytes.size(),
             "No se pudo escribir el syncpack.");
        offset += written;
    }

public:
    explicit StoredZip(const Handle& output) : file(output) {}

    void add(const std::string& path, const Bytes& data) {
        Entry entry{path, crc32(data), uint32_t(data.size()), offset};
        Bytes header;
        append32(header, 0x04034b50);
        append16(header, 20); // required version
        append16(header, 0);  // flags
        append16(header, 0);  // stored
        append16(header, 0);  // time
        append16(header, 33); // 1980-01-01
        append32(header, entry.crc);
        append32(header, entry.size);
        append32(header, entry.size);
        append16(header, uint16_t(path.size()));
        append16(header, 0);
        header.insert(header.end(), path.begin(), path.end());
        write(header);
        write(data);
        entries.push_back(std::move(entry));
    }

    void finish() {
        auto central = offset;
        for (const auto& entry : entries) {
            Bytes header;
            append32(header, 0x02014b50);
            append16(header, 20);
            append16(header, 20);
            append16(header, 0);
            append16(header, 0);
            append16(header, 0);
            append16(header, 33);
            append32(header, entry.crc);
            append32(header, entry.size);
            append32(header, entry.size);
            append16(header, uint16_t(entry.path.size()));
            append16(header, 0); // extra
            append16(header, 0); // comment
            append16(header, 0); // disk
            append16(header, 0); // internal attributes
            append32(header, 0); // external attributes
            append32(header, entry.offset);
            header.insert(header.end(), entry.path.begin(), entry.path.end());
            write(header);
        }
        Bytes end;
        append32(end, 0x06054b50);
        append16(end, 0);
        append16(end, 0);
        append16(end, uint16_t(entries.size()));
        append16(end, uint16_t(entries.size()));
        append32(end, offset - central);
        append32(end, central);
        append16(end, 0);
        write(end);
        need(FlushFileBuffers(file), "No se pudo guardar el syncpack.");
    }
};

std::wstring exportName(const std::string& nick, const std::string& version) {
    auto safe = utf16(version);
    for (auto& c : safe) {
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
              (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' || c == L'_')) c = L'_';
    }
    return utf16(nick) + L"-" + safe;
}

fs::path exportImpl(const fs::path& input, const ExportRequest& request) {
    auto root = checked(input, false);
    directory(root);
    auto nick = request.nick;
    std::replace(nick.begin(), nick.end(), ' ', '_');
    need(validNick(nick), "Nick no valido.");
    display(request.name, 120);
    display(request.author, 120);
    display(request.version, 64);
    need(request.files.size() <= maxFiles, "Demasiados archivos seleccionados.");
    std::map<std::string, fs::path> sources;
    std::set<std::string> seen;
    for (const auto& entry : request.files) {
        need(!preview(entry.path), "La vista previa debe seleccionarse por separado.");
        resourcePath(entry.path);
        need(seen.insert(fold(entry.path)).second, "Nombres de recursos duplicados.");
        sources.emplace(entry.path, librarySource(root, entry));
    }
    pairs(sources);
    Json cover = nullptr;
    if (!request.preview.empty()) {
        auto path = checked(request.preview, false);
        auto relative = relativeParts(path, root / "Covers");
        auto ext = path.extension().wstring();
        need(!relative.empty() && (samePart(ext, L".png") || samePart(ext, L".jpg") || samePart(ext, L".jpeg")),
             "Selecciona una vista previa PNG o JPEG de la carpeta Covers.");
        auto name = samePart(ext, L".png") ? "preview.png" : "preview.jpg";
        cover = name;
        sources.emplace(name, path);
    }
    need(sources.size() <= maxFiles, "Demasiados archivos seleccionados.");

    auto exports = checked(root / "Exports", true);
    auto work = workspace(exports, ".export-");
    auto temporary = work / "pack.tmp";
    try {
        {
            Handle file(CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            regularHandle(file);
            StoredZip zip(file);
            Json manifest = {{"format", 1}, {"nick", nick}, {"name", request.name}, {"author", request.author},
                             {"version", request.version}, {"preview", cover}, {"files", Json::array()}};
            size_t total = 0;
            for (const auto& [path, source] : sources) {
                auto limit = preview(path) ? size_t(2 * 1024 * 1024) : path.ends_with(".ini") ? size_t(4096) : maxResource;
                auto data = readFile(source, std::min(limit, maxContent - total));
                resource(path, data);
                total += data.size();
                manifest["files"].push_back({{"path", path}, {"size", data.size()}, {"sha256", sha256(data)}});
                zip.add(path, data);
            }
            auto text = manifest.dump();
            need(text.size() <= 128 * 1024 && text.size() <= maxContent - total,
                 "El contenido del syncpack supera el limite permitido.");
            zip.add(manifestName, Bytes(text.begin(), text.end()));
            zip.finish();
        }
        auto base = exportName(nick, request.version);
        for (unsigned i = 1; i <= 10000; ++i) {
            auto name = base + (i == 1 ? L"" : L"-" + std::to_wstring(i)) + L".syncpack";
            auto output = exports / name;
            if (MoveFileExW(temporary.c_str(), output.c_str(), MOVEFILE_WRITE_THROUGH)) {
                discard(work);
                return output;
            }
            auto error = GetLastError();
            need(error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS ||
                 GetFileAttributesW(output.c_str()) != INVALID_FILE_ATTRIBUTES,
                 "No se pudo guardar el syncpack en Exports.");
        }
        throw std::runtime_error("No se pudo elegir un nombre libre para el syncpack.");
    } catch (...) {
        discard(work);
        throw;
    }
}

void recover(const fs::path& path, const fs::path& packs) {
    directory(path);
    auto backup = path / "old", journalFile = path / "journal.json";
    if (!present(journalFile)) {
        need(!present(backup), "Hay una copia de recuperacion pendiente.");
        discard(path);
        return;
    }
    auto journal = parse(readFile(journalFile, 4096));
    need(fields(journal, {"nick","new_sha256","old_sha256"}) && journal["nick"].is_string() &&
         journal["new_sha256"].is_string() && validHash(journal["new_sha256"].get<std::string>()) &&
         (journal["old_sha256"].is_null() ||
          (journal["old_sha256"].is_string() && validHash(journal["old_sha256"].get<std::string>()))),
         "Registro de recuperacion invalido.");
    auto nick = journal["nick"].get<std::string>();
    auto target = findTarget(packs, nick);
    if (present(backup)) {
        auto old = localMeta(backup, nick);
        need(!old.is_null() && old["sha256"] == journal["old_sha256"], "Copia de recuperacion inconsistente.");
        need(metaOrigin(old).empty(), "Se conserva un pack remoto pendiente de revision manual.");
        if (!present(target)) move(backup, target);
        else {
            auto current = localMeta(target, nick);
            need(!current.is_null() && metaOrigin(current).empty() && current["sha256"] == journal["new_sha256"],
                 "Se conserva una copia de recuperacion pendiente.");
        }
    } else if (!journal["old_sha256"].is_null()) {
        need(present(target), "Una instalacion previa requiere revision.");
        auto current = localMeta(target, nick);
        need(!current.is_null() && metaOrigin(current).empty() && (current["sha256"] == journal["old_sha256"] ||
             current["sha256"] == journal["new_sha256"]), "Una instalacion previa requiere revision.");
    }
    discard(path);
}

void recoverPending(const fs::path& local, const fs::path& packs) {
    std::vector<fs::path> pending;
    for (const auto& entry : fs::directory_iterator(local))
        if (filename(entry.path()).starts_with("install-")) pending.push_back(entry.path());
    for (const auto& path : pending) recover(path, packs);
}

struct Layout {
    fs::path local, packs;
    Lock lock;
    explicit Layout(const fs::path& root)
        : local(checked(root / ".syncmp", true)), packs(checked(root / "Packs", true)), lock(local / "install.lock") {
        recoverPending(local, packs);
    }
};

bool installImpl(const fs::path& root, const fs::path& archive) {
    auto pack = unpack(readFile(archive, maxArchive));
    Layout layout(root);
    auto target = findTarget(layout.packs, pack.nick);
    auto old = localMeta(target, pack.nick);
    need(!present(target) || !old.is_null(), "La carpeta de destino no esta administrada por SyncMP.");
    if (!old.is_null()) {
        need(metaOrigin(old).empty(), "El pack remoto existente requiere desinstalacion explicita.");
        if (old["sha256"] == pack.digest) return false;
    }
    auto work = workspace(layout.local, "install-");
    try {
        auto staged = checked(work / "new", true);
        for (const auto& [path, data] : pack.files) {
            auto destination = staged / fs::path(path);
            checked(destination.parent_path(), true);
            writeFile(destination, data);
        }
        Json meta = {{"manifest", pack.manifest}, {"sha256", pack.digest}};
        writeJson(staged / metaName, meta);
        need(!localMeta(staged, pack.nick).is_null(), "Instalacion temporal invalida.");
        need(localMeta(target, pack.nick) == old && (old.is_null() ? !present(target) : present(target)),
             "La carpeta instalada ha cambiado.");
        auto backup = work / "old";
        writeJson(work / "journal.tmp", {{"nick", filename(target)}, {"new_sha256", pack.digest},
                  {"old_sha256", old.is_null() ? Json(nullptr) : old["sha256"]}});
        move(work / "journal.tmp", work / "journal.json");
        if (!old.is_null()) move(target, backup);
        move(staged, target);
    } catch (...) {
        recover(work, layout.packs);
        throw;
    }
    recover(work, layout.packs);
    return true;
}

bool removeImpl(const fs::path& root, const std::string& nick) {
    Layout layout(root);
    auto target = findTarget(layout.packs, nick);
    if (!present(target)) return false;
    need(!localMeta(target, nick).is_null(), "La carpeta no esta administrada por SyncMP.");
    auto work = workspace(layout.local, "remove-");
    move(target, work / "removed");
    discard(work);
    return true;
}
}

fs::path exportPack(const fs::path& root, const ExportRequest& request) {
    try { return exportImpl(root, request); }
    catch (const Json::exception&) { throw std::runtime_error("JSON o metadatos invalidos."); }
    catch (const fs::filesystem_error&) { throw std::runtime_error("No se pudo acceder a la biblioteca o a Exports."); }
}

bool install(const fs::path& root, const fs::path& archive) {
    try { return installImpl(root, archive); }
    catch (const Json::exception&) { throw std::runtime_error("JSON o metadatos invalidos."); }
}

bool remove(const fs::path& root, const std::string& nick) {
    try { return removeImpl(root, nick); }
    catch (const Json::exception&) { throw std::runtime_error("JSON o metadatos invalidos."); }
}

}
