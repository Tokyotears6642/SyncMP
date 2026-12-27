#include "packs.hpp"
#include "../vendor/json/json.hpp"
#include <windows.h>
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
        fs::remove_all(root);
        std::cout << "OK native local syncpack\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        std::cerr << root.string() << '\n';
        return 1;
    }
}
