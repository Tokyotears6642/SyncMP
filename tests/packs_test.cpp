#include "packs.hpp"
#include "../vendor/json/json.hpp"
#include <windows.h>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace syncmp::packs;
using Json = nlohmann::json;

void check(bool value, const char* label) {
    if (!value) throw std::runtime_error(label);
}
template<class Action> void rejects(Action action, const char* label) {
    try { action(); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error(label);
}
Json readMeta(const fs::path& target) {
    Json meta;
    std::ifstream(target / ".syncmp.json") >> meta;
    return meta;
}
void writeMeta(const fs::path& target, const Json& meta) {
    std::ofstream(target / ".syncmp.json", std::ios::trunc) << meta.dump();
}

void makeResource(const fs::path& path, uint32_t kind, uint32_t size = 12) {
    fs::create_directories(path.parent_path());
    uint32_t header[]{kind, size - 12, 0};
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(header), sizeof header);
    fs::resize_file(path, size);
}

void testExport(const fs::path& root, const fs::path& fixtures) {
    auto nick = root / "Characters" / "Owner";
    auto skinDff = nick / "skin.dff", skinTxd = nick / "skin.txd";
    auto car = nick / "Vehicles" / "sultan.txd";
    auto accessory = nick / "Accessories" / "hat.dff", texture = nick / "Accessories" / "hat.txd";
    auto anchor = root / "Settings" / "Accessories" / "owner--hat.ini";
    auto cover = root / "Covers" / "cover.JPEG";
    for (auto p : {skinDff, accessory}) makeResource(p, 0x10);
    for (auto p : {skinTxd, car, texture}) makeResource(p, 0x16);
    fs::create_directories(anchor.parent_path());
    std::ofstream(anchor) << "bone=3\nx=0.5\n";
    fs::create_directories(cover.parent_path());
    std::ofstream(cover, std::ios::binary).write("\xff\xd8", 2);
    ExportRequest request{"Test Export", "Nombre", "Autor", "1.0", {
        {"Skins/default.dff", skinDff}, {"Skins/default.txd", skinTxd}, {"Vehicles/sultan.txd", car},
        {"Accessories/hat.dff", accessory}, {"Accessories/hat.txd", texture}, {"Accessories/hat.ini", anchor}}, cover};
    auto first = exportPack(root, request);
    check(first == root / "Exports" / "Test_Export-1.0.syncpack", "export path");
    auto target = root / "Packs" / "Test_Export";
    check(install(root, first), "install exported pack");
    auto manifest = readMeta(target)["manifest"];
    check(manifest["nick"] == "Test_Export" && manifest["author"] == "Autor" &&
          manifest["preview"] == "preview.jpg" && manifest["files"].size() == 7, "export manifest");
    check(fs::exists(target / "Accessories" / "hat.ini") && fs::exists(target / "Vehicles" / "sultan.txd") &&
          !fs::exists(target / "Vehicles" / "sultan.dff"), "export inventory");
    auto second = exportPack(root, request);
    check(second != first && fs::exists(first) && fs::exists(second) && !install(root, second), "unique export name");
    fs::copy_file(first, fixtures / "native-export.syncpack", fs::copy_options::overwrite_existing);
    check(remove(root, "Test_Export"), "remove exported pack");

    auto bad = request;
    bad.files.pop_back();
    bad.files.push_back({"Skins/DEFAULT.dff", skinDff});
    rejects([&] { exportPack(root, bad); }, "duplicate export path");
    bad = request;
    bad.files.erase(bad.files.begin());
    rejects([&] { exportPack(root, bad); }, "incomplete exported pair");
    bad = request;
    auto outside = root / "unrelated.dff";
    makeResource(outside, 0x10);
    bad.files[0].source = outside;
    rejects([&] { exportPack(root, bad); }, "outside library exported");
    bad = request;
    bad.files[0].path = "Skins/../bad.dff";
    rejects([&] { exportPack(root, bad); }, "unsafe export path");
    bad = request;
    bad.nick = "../Test";
    rejects([&] { exportPack(root, bad); }, "unsafe export nick");
    auto alias = nick / "Skins" / "linked.dff";
    fs::create_directories(alias.parent_path());
    check(CreateHardLinkW(alias.c_str(), skinDff.c_str(), nullptr), "export hardlink fixture");
    bad = request;
    bad.files[0].source = alias;
    rejects([&] { exportPack(root, bad); }, "hardlinked source exported");
    fs::remove(alias);
    auto invalidCover = cover.parent_path() / "bad.png";
    std::ofstream(invalidCover) << "bad";
    bad = request;
    bad.preview = invalidCover;
    rejects([&] { exportPack(root, bad); }, "invalid cover exported");
    fs::resize_file(car, 33 * 1024 * 1024);
    rejects([&] { exportPack(root, request); }, "overlarge resource exported");
    for (const auto& entry : fs::directory_iterator(root / "Exports"))
        check(entry.path() == first || entry.path() == second, "failed export residue");

    // A full-size 34 MiB vehicle must round-trip using the stored ZIP method.
    auto model = nick / "Vehicles" / "sultan.dff";
    makeResource(model, 0x10, 17 * 1024 * 1024);
    makeResource(car, 0x16, 17 * 1024 * 1024);
    ExportRequest large{"Large", "Coche", "Autor", "1", {{"Vehicles/sultan.dff", model}, {"Vehicles/sultan.txd", car}}, {}};
    auto archive = exportPack(root, large);
    check(fs::file_size(archive) > 32 * 1024 * 1024 && install(root, archive), "large export/install");
    check(fs::file_size(root / "Packs" / "Large" / "Vehicles" / "sultan.txd") == 17 * 1024 * 1024,
          "large installed resource");
    check(remove(root, "Large"), "remove large pack");
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    auto fixtures = fs::absolute(argv[1]);
    auto root = fixtures / ("test-root-" + std::to_string(GetCurrentProcessId()));
    try {
        check(fs::create_directory(root), "temporary root");
        std::string hash1, hash2;
        std::ifstream(fixtures / "hashes.txt") >> hash1 >> hash2;
        check(hash1.size() == 64 && hash2.size() == 64, "fixture hashes");
        auto one = fixtures / "one.syncpack", two = fixtures / "two.syncpack";
        auto target = root / "Packs" / "Test_Nick";
        fs::create_directories(target);
        rejects([&] { install(root, one); }, "manual folder overwritten");
        rejects([&] { remove(root, "Test_Nick"); }, "manual folder removed");
        check(fs::is_directory(target), "manual folder lost");
        fs::remove(target);
        check(install(root, one), "initial install");
        check(readMeta(target)["sha256"] == hash1 && !readMeta(target).contains("origin"), "local metadata");
        check(!install(root, one), "identical");
        check(install(root, two), "update");
        check(readMeta(target)["sha256"] == hash2, "updated archive hash");
        // Legacy local metadata remains compatible, without preserving its obsolete field on update.
        for (const auto& origin : {Json(nullptr), Json("")}) {
            auto meta = readMeta(target);
            meta["origin"] = origin;
            writeMeta(target, meta);
            check(!install(root, two), "legacy local metadata rejected");
        }
        check(install(root, one) && !readMeta(target).contains("origin"), "legacy local update");
        check(install(root, two), "restore current pack");
        // Simulate interruption after the old directory has been moved away.
        auto pending = root / ".syncmp" / "install-test-recovery";
        auto journal = [&] {
            fs::create_directory(pending);
            std::ofstream(pending / "journal.json") << "{\"nick\":\"Test_Nick\",\"new_sha256\":\"" << hash1
                << "\",\"old_sha256\":\"" << hash2 << "\"}";
        };
        journal();
        fs::rename(target, pending / "old");
        check(!install(root, two), "recover old pack");
        check(!fs::exists(pending), "recovery residue");
        for (auto name : {"bad-pair", "bad-hash", "bad-path", "bad-duplicate", "bad-manifest",
                          "bad-symlink", "bad-anchor", "bad-crc"}) {
            auto bad = fixtures / (std::string(name) + ".syncpack");
            check(fs::exists(bad), "missing malformed fixture");
            rejects([&] { install(root, bad); }, name);
            check(!install(root, two), "invalid pack changed prior installation");
        }
        auto dff = target / "Skins" / "default.dff";
        std::ofstream(dff, std::ios::app | std::ios::binary) << "tamper";
        rejects([&] { install(root, two); }, "modified file admitted");
        rejects([&] { remove(root, "Test_Nick"); }, "modified directory removed");
        fs::resize_file(dff, fs::file_size(dff) - 6);
        check(!install(root, two), "restored file");
        auto hardlink = root / "linked.dff";
        check(CreateHardLinkW(hardlink.c_str(), dff.c_str(), nullptr) != FALSE, "create hardlink");
        rejects([&] { install(root, two); }, "hardlinked file admitted");
        rejects([&] { remove(root, "Test_Nick"); }, "hardlinked directory removed");
        fs::remove(hardlink);
        // Old remote packs require an explicit uninstall before any local replacement.
        auto remote = readMeta(target);
        remote["origin"] = "https://example.org|example.org:7777";
        writeMeta(target, remote);
        rejects([&] { install(root, two); }, "identical remote pack adopted");
        rejects([&] { install(root, one); }, "remote pack overwritten");
        check(readMeta(target) == remote && fs::exists(dff), "remote pack changed");
        journal();
        fs::rename(target, pending / "old");
        rejects([&] { install(root, one); }, "remote backup reactivated");
        check(!fs::exists(target) && readMeta(pending / "old") == remote &&
              fs::exists(pending / "journal.json"), "remote backup lost");
        // Manual recovery for this test only; production preserves remote recovery data for review.
        fs::rename(pending / "old", target);
        fs::remove_all(pending);
        check(remove(root, "test_nick") && !remove(root, "Test_Nick"), "explicit remove remote pack");
        check(install(root, one), "local install after explicit remote removal");
        check(remove(root, "Test_Nick"), "remove local pack");
        testExport(root, fixtures);
        fs::remove_all(root);
        std::cout << "OK native local syncpack\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        std::cerr << root.string() << '\n';
        return 1;
    }
}
