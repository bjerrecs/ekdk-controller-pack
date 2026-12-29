#include "Update.h"
#include <windows.h>
// Match the native x86 SDK C++ entrypoint ABI expected by EuroScope.
#define EuroScopePlugInInit EKDKSdkInitDeclaration
#define EuroScopePlugInExit EKDKSdkExitDeclaration
#include <EuroScopePlugIn.h>
#undef EuroScopePlugInInit
#undef EuroScopePlugInExit
#include <mutex>
#include <algorithm>
#include <vector>

namespace {
HMODULE self{}, payload{};
std::mutex lifecycle;
using Init = void (*)(EuroScopePlugIn::CPlugIn**);
using Exit = void (*)();
Exit exitPayload{};

// Same flow as the FlightStrips loader: ask first, download on OK. Unlike there,
// Cancel or a failed download keeps the installed version running.
void Tell(const std::wstring& text, UINT icon) { MessageBoxW(GetActiveWindow(), text.c_str(), L"EKDK Controller Pack", MB_OK | icon); }
bool Ask(const std::string& installed, const std::string& latest) {
    std::wstring version(latest.begin(), latest.end()), current(installed.begin(), installed.end());
    auto text = current.empty()
        ? L"This will download EKDK Controller Pack " + version + L".\r\n\r\nSelect OK to continue."
        : L"EKDK Controller Pack " + version + L" is available. You have " + current +
            L".\r\n\r\nSelect OK to update now, or Cancel to keep using " + current + L".";
    return MessageBoxW(GetActiveWindow(), text.c_str(), L"EKDK Controller Pack", MB_OKCANCEL | MB_ICONINFORMATION) == IDOK;
}
void Missing(ekdk::update::Result result) {
    using ekdk::update::Result;
    if (result == Result::Declined) Tell(L"The download was cancelled. The plugin will not be loaded.", MB_ICONWARNING);
    else Tell(L"The plugin could not be downloaded and will not be loaded.\r\n\r\nCheck the internet connection and that the plugin folder can be written to, then load it again.", MB_ICONERROR);
}
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { self = module; DisableThreadLibraryCalls(module); }
    return TRUE;
}
__declspec(dllexport) void EuroScopePlugInInit(EuroScopePlugIn::CPlugIn** plugin) {
    if (!plugin) return;
    *plugin = nullptr;
    std::lock_guard guard(lifecycle);
    if (payload) return;
    try {
        wchar_t filename[32768]{};
        auto length = GetModuleFileNameW(self, filename, 32768);
        if (!length || length >= 32768) return;
        auto root = std::filesystem::path(filename).parent_path();
        const auto update = ekdk::update::Check(root, {}, Ask);
        const auto usable = !ekdk::update::SelectPayload(root).empty();
        if (!usable) { Missing(update); return; }
        if (update == ekdk::update::Result::Failed)
            Tell(L"The update could not be installed. The version you already have will be used.", MB_ICONWARNING);
        std::vector<std::pair<ekdk::update::Version, std::filesystem::path>> candidates;
        for (const auto& entry : std::filesystem::directory_iterator(root / "versions")) {
            auto version = ekdk::update::ParseVersion(entry.path().filename().string());
            if (version && entry.is_directory() && !entry.is_symlink())
                candidates.emplace_back(*version, entry.path() / "EKDKReferenceCore.dll");
        }
        std::sort(candidates.rbegin(), candidates.rend());
        for (const auto& candidate : candidates) {
        payload = LoadLibraryExW(candidate.second.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!payload) continue;
        auto init = reinterpret_cast<Init>(GetProcAddress(payload, "?EuroScopePlugInInit@@YAXPAPAVCPlugIn@EuroScopePlugIn@@@Z"));
        exitPayload = reinterpret_cast<Exit>(GetProcAddress(payload, "?EuroScopePlugInExit@@YAXXZ"));
        if (!init || !exitPayload) { FreeLibrary(payload); payload = nullptr; exitPayload = nullptr; continue; }
        try { init(plugin); } catch (...) { *plugin = nullptr; }
        if (*plugin) return;
        try { exitPayload(); } catch (...) {}
        FreeLibrary(payload); payload = nullptr; exitPayload = nullptr;
        }
    } catch (...) {
        if (payload) FreeLibrary(payload);
        payload = nullptr; exitPayload = nullptr;
    }
}
__declspec(dllexport) void EuroScopePlugInExit() {
    std::lock_guard guard(lifecycle);
    if (exitPayload) { try { exitPayload(); } catch (...) {} }
    if (payload) FreeLibrary(payload);
    payload = nullptr; exitPayload = nullptr;
}
