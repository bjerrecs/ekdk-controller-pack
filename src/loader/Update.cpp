#include "Update.h"
#include "../common/Approaches.h"
#include "../common/Http.h"
#include <bcrypt.h>
#include <nlohmann/json.hpp>
#include <charconv>
#include <fstream>
#include <vector>
#include <cstring>
#pragma comment(lib, "bcrypt.lib")

namespace ekdk::update {
namespace fs = std::filesystem;
constexpr wchar_t Repository[] = L"https://github.com/bjerrecs/ekdk-controller-pack";
constexpr wchar_t Releases[] = L"https://api.github.com/repos/bjerrecs/ekdk-controller-pack/releases?per_page=20";
constexpr size_t MaxPayload = 32 * 1024 * 1024;
std::optional<Version> ParseVersion(std::string_view text) {
    Version result{};
    for (size_t i = 0; i < 3; ++i) {
        auto end = text.find('.');
        auto part = text.substr(0, end);
        if (part.empty() || (part.size() > 1 && part.front() == '0')) return {};
        auto parsed = std::from_chars(part.data(), part.data() + part.size(), result[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != part.data() + part.size()) return {};
        if (i == 2) { if (end != text.npos) return {}; }
        else { if (end == text.npos) return {}; text.remove_prefix(end + 1); }
    }
    return result;
}
std::string Sha256(std::string_view bytes) {
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA256 unavailable");
    unsigned char digest[32]{};
    auto status = BCryptHash(algorithm, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()), digest, sizeof(digest));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) throw std::runtime_error("SHA256 failed");
    std::string hex; constexpr char digits[] = "0123456789abcdef";
    for (auto byte : digest) { hex += digits[byte >> 4]; hex += digits[byte & 15]; }
    return hex;
}
bool IsX86Dll(std::string_view bytes) {
    auto word = [&](size_t offset) { unsigned short n{}; if (offset + 2 <= bytes.size()) std::memcpy(&n, bytes.data() + offset, 2); return n; };
    if (bytes.size() < 64 || word(0) != IMAGE_DOS_SIGNATURE) return false;
    unsigned long offset{}; std::memcpy(&offset, bytes.data() + 0x3c, 4);
    if (offset > bytes.size() || bytes.size() - offset < 26) return false;
    return bytes.substr(offset, 4) == std::string_view("PE\0\0", 4) &&
        word(offset + 4) == IMAGE_FILE_MACHINE_I386 &&
        (word(offset + 22) & IMAGE_FILE_DLL) && word(offset + 24) == IMAGE_NT_OPTIONAL_HDR32_MAGIC;
}
static std::string Read(const fs::path& path) {
    if (fs::file_size(path) > MaxPayload) throw std::runtime_error("Payload too large");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Payload unreadable");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
fs::path SelectPayload(const fs::path& root) {
    fs::path selected; Version best{};
    const auto versions = root / "versions";
    if (!fs::exists(versions)) return {};
    for (const auto& entry : fs::directory_iterator(versions)) {
        auto version = ParseVersion(entry.path().filename().string());
        if (!version || !entry.is_directory() || entry.is_symlink()) continue;
        auto dll = entry.path() / "EKDKReferenceCore.dll";
        try {
            if ((!selected.empty() && *version <= best) || fs::is_symlink(dll) || !IsX86Dll(Read(dll))) continue;
            selected = dll; best = *version;
        } catch (...) {}
    }
    return selected;
}
static void CheckApproaches(const fs::path& root,const nlohmann::json& releases,const Fetch& fetch){
    auto today=approaches::Now();
    std::string newest;
    for(const auto& release:releases){
        if(release.value("draft",true)||release.value("prerelease",true))continue;
        auto tag=release.value("tag_name","");
        if(!tag.starts_with("airac-"))continue;
        auto stamp=tag.substr(6);
        if(approaches::ValidStamp(stamp) && stamp<=today && stamp>newest)newest=stamp;
    }
    if(newest.empty())return;
    auto folder=root/"data"/"airac";
    auto destination=folder/(newest+".json");
    if(fs::exists(destination))return;
    auto prefix=std::wstring(Repository)+L"/releases/download/airac-"+std::wstring(newest.begin(),newest.end())+L"/approaches.json";
    auto digest=fetch(prefix+L".sha256",128);
    while(!digest.empty() && (digest.back()=='\n'||digest.back()=='\r'))digest.pop_back();
    auto bytes=fetch(prefix,approaches::limit);
    if(Sha256(bytes)!=digest)return;
    auto package=nlohmann::json::parse(bytes);approaches::Validate(package);
    if(package.at("effective")!=newest)return;
    fs::create_directories(folder);
    auto temporary=folder/(newest+".tmp");
    std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
    output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));output.close();
    if(!output || Sha256(Read(temporary))!=digest)throw std::runtime_error("Approach data write failed");
    fs::rename(temporary,destination);
}
Result Check(const fs::path& root, Fetch fetch, Confirm confirm) noexcept {
    fs::path staging;
    auto result = Result::Unavailable;
    try {
        // A per-install file lock prevents concurrent EuroScope starts from racing promotion.
        HANDLE lock = CreateFileW((root / L"update.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lock == INVALID_HANDLE_VALUE) return result;
        struct Lock { HANDLE value; ~Lock() { CloseHandle(value); } } guard{lock};
        if (!fetch) fetch = [](const std::wstring& url, size_t limit) { return HttpGet(url, limit); };
        auto releases = nlohmann::json::parse(fetch(Releases, 512 * 1024));
        if (!releases.is_array()) return result;
        try { CheckApproaches(root,releases,fetch); } catch(const std::exception&) {}
        std::string name;
        Version newest{};
        for (const auto& release : releases) {
            if (release.value("draft", true) || release.value("prerelease", true)) continue;
            auto tag = release.value("tag_name", "");
            if (!tag.starts_with("v")) continue;
            auto parsed = ParseVersion(tag.substr(1));
            if (parsed && (name.empty() || *parsed > newest)) { name = tag.substr(1); newest = *parsed; }
        }
        if (name.empty()) return result;
        auto current = SelectPayload(root);
        auto minimum = ParseVersion(EKDK_VERSION);
        if (!minimum || newest < *minimum) return result;
        auto installed = current.empty() ? std::string() : current.parent_path().filename().string();
        if (!installed.empty() && newest <= *ParseVersion(installed)) return Result::Current;
        const auto prefix = std::wstring(Repository) + L"/releases/download/v" + std::wstring(name.begin(), name.end()) + L"/";
        // Assets are uploaded a few minutes after the release appears: nothing is
        // offered until the manifest, which is uploaded last, can be read.
        auto manifest = nlohmann::json::parse(fetch(prefix + L"manifest.json", 16384));
        if (manifest.at("version") != name || manifest.at("architecture") != "x86") return result;
        auto expected = manifest.at("sha256").get<std::string>();
        if (expected.size() != 64 || expected.find_first_not_of("0123456789abcdef") != std::string::npos) return result;
        if (confirm && !confirm(installed, name)) return Result::Declined;
        result = Result::Failed;
        auto payload = fetch(prefix + L"EKDKReferenceCore.dll", MaxPayload);
        if (!IsX86Dll(payload) || Sha256(payload) != expected) return result;
        fs::create_directories(root / "versions");
        auto destination = root / "versions" / name;
        // Newer than every usable version, so an existing folder holds a damaged copy.
        if (fs::exists(destination)) fs::remove_all(destination);
        staging = root / "versions" / (".staging-" + std::to_string(GetCurrentProcessId()));
        fs::remove_all(staging);
        if (!fs::create_directory(staging)) return result;
        {
            std::ofstream output(staging / "EKDKReferenceCore.dll", std::ios::binary);
            output.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            output.close(); if (!output) throw std::runtime_error("Payload write failed");
        }
        if (Sha256(Read(staging / "EKDKReferenceCore.dll")) != expected) throw std::runtime_error("Staging verification failed");
        fs::rename(staging, destination); staging.clear();
        result = Result::Updated;
    } catch (...) { /* Offline, read-only, malformed metadata: keep the installed version. */ }
    if (!staging.empty()) { std::error_code ignored; fs::remove_all(staging, ignored); }
    return result;
}
}
