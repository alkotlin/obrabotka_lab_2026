#pragma once
// ConsoleUtf8.hpp: автоматически включает UTF-8 в консоли Windows.
// В Git Bash / MSYS2 ничего не делает (терминал уже в UTF-8, переключение ломает вывод).
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#endif

namespace console_utf8 {
#ifdef _WIN32
struct Guard {
    UINT oldOut;
    UINT oldIn;
    Guard() : oldOut(0), oldIn(0) {
        const char* msystem = std::getenv("MSYSTEM");
        if (msystem && *msystem) return;
        oldOut = GetConsoleOutputCP();
        oldIn  = GetConsoleCP();
        if (oldOut != 0) SetConsoleOutputCP(CP_UTF8);
        if (oldIn  != 0) SetConsoleCP(CP_UTF8);
    }
    ~Guard() {
        if (oldOut != 0) SetConsoleOutputCP(oldOut);
        if (oldIn  != 0) SetConsoleCP(oldIn);
    }
};
#else
struct Guard {};
#endif
inline Guard guard;
} // namespace console_utf8