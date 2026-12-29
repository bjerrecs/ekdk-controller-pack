#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <array>
#include <functional>

namespace ekdk::update {
using Version = std::array<unsigned, 3>;
std::optional<Version> ParseVersion(std::string_view text);
std::string Sha256(std::string_view bytes);
bool IsX86Dll(std::string_view bytes);
std::filesystem::path SelectPayload(const std::filesystem::path& root);
// Failure leaves all existing version directories untouched.
using Fetch = std::function<std::string(const std::wstring&, size_t)>;
// Asked before a new version is downloaded; installed is empty on a first install.
using Confirm = std::function<bool(const std::string& installed, const std::string& latest)>;
// Unavailable: nothing could be offered (offline, no release). Failed: accepted but not installed.
enum class Result { Current, Updated, Declined, Failed, Unavailable };
Result Check(const std::filesystem::path& root, Fetch fetch = {}, Confirm confirm = {}) noexcept;
}
