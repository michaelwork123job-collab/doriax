// (c) Eduardo Doria and contributors
// SPDX-License-Identifier: MIT

#include "DoriaxWin.h"

#ifdef BREACHPOINT_DIAGNOSTICS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <exception>
#include <filesystem>

static LONG WINAPI reportCrash(EXCEPTION_POINTERS* info) {
    if (info && info->ExceptionRecord) {
        std::fprintf(stderr, "Fatal Windows exception: 0x%08lx\n",
                     info->ExceptionRecord->ExceptionCode);
        std::fflush(stderr);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

int main(int argc, char* argv[]) {
#ifdef BREACHPOINT_DIAGNOSTICS
    wchar_t path[32768]{};
    DWORD n = GetModuleFileNameW(nullptr, path, 32768);
    if (n && n < 32768) {
        std::error_code ec;
        std::filesystem::current_path(std::filesystem::path(path).parent_path(), ec);
    }
    FILE* log = nullptr;
    freopen_s(&log, "Breachpoint-startup.log", "w", stdout);
    freopen_s(&log, "Breachpoint-error.log", "w", stderr);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(reportCrash);
    std::puts("Breachpoint: native entry");
    try {
        int result = DoriaxWin::init(argc, argv);
        std::printf("Breachpoint: exit %d\n", result);
        if (result && !GetEnvironmentVariableW(L"BREACHPOINT_SMOKE", nullptr, 0))
            MessageBoxW(nullptr, L"Startup failed. See Breachpoint-startup.log and Breachpoint-error.log in the game folder.", L"Breachpoint", MB_OK | MB_ICONERROR);
        return result;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "C++ startup exception: %s\n", e.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "Unknown startup exception\n");
        return 1;
    }
#else
    return DoriaxWin::init(argc, argv);
#endif
}
