#include <windows.h>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    auto module = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) { std::cerr << "Loader DLL could not load: " << GetLastError() << '\n'; return 1; }
    // These are the literal GetProcAddress names used by the x86 EuroScope host.
    auto init = GetProcAddress(module, "?EuroScopePlugInInit@@YAXPAPAVCPlugIn@EuroScopePlugIn@@@Z");
    auto exit = GetProcAddress(module, "?EuroScopePlugInExit@@YAXXZ");
    bool valid = init && exit;
    FreeLibrary(module);
    if (!valid) { std::cerr << "EuroScope host ABI entrypoints missing or inconsistent\n"; return 1; }
    std::cout << "EuroScope decorated host exports verified\n";
    return 0;
}
