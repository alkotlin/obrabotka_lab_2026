#pragma once
// ConsoleUtf8.hpp: автоматически включает UTF-8 в консоли Windows (чинит "┬▒" вместо "±" и кириллицу).
// Достаточно написать #include "ConsoleUtf8.hpp" в main.cpp, вызывать ничего не нужно.
// Windows: переключает кодовую страницу ВЫВОДА и ВВОДА консоли на UTF-8 и возвращает старые при выходе.
//   Ввод нужен для readTableConsole: без него русские имена и единицы (м, с, К) приходят в CP866 и не совпадают с UTF-8.
// Linux/macOS: ничего делать не нужно, терминалы уже работают в UTF-8.
// Требует C++17 (inline-переменная внизу файла).

#ifdef _WIN32                      // только Windows (MinGW, MSVC)
  #ifndef NOMINMAX
    #define NOMINMAX               // чтобы макросы min/max из windows.h не ломали Au и std
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN    // меньше лишнего из windows.h
  #endif
  #include <windows.h>             // Set/GetConsoleOutputCP, Set/GetConsoleCP (идёт вместе с компилятором)
#endif

namespace console_utf8 {

#ifdef _WIN32
struct Guard {
    UINT oldOut;                                // кодовая страница вывода до запуска (0 = консоли нет)
    UINT oldIn;                                 // кодовая страница ввода до запуска (0 = консоли нет)
    Guard() : oldOut(GetConsoleOutputCP()), oldIn(GetConsoleCP()) {
        if (oldOut != 0) SetConsoleOutputCP(CP_UTF8);   // вывод в UTF-8 (чинит "±" и кириллицу)
        if (oldIn  != 0) SetConsoleCP(CP_UTF8);         // ввод в UTF-8 (кириллица через std::cin)
    }
    ~Guard() {
        if (oldOut != 0) SetConsoleOutputCP(oldOut);    // вернуть как было, чтобы не портить окно cmd
        if (oldIn  != 0) SetConsoleCP(oldIn);
    }
};
#else
struct Guard {};                                // Linux/macOS: ничего не делаем
#endif

inline Guard guard;                             // создаётся до main() и удаляется после выхода (C++17)

} // namespace console_utf8
