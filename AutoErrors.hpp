#pragma once
// AutoErrors.hpp: погрешности считает программа, пользователь вводит ТОЛЬКО измеренные значения.
// Правило (погрешность отсчёта): записанное значение показывает цену последнего знака, погрешность = 0.5 * этот знак.
//   2,1 -> ±0.05     2,10 -> ±0.005     12 -> ±0.5     1,5e-3 -> ±0.00005
// Поэтому пишите значения с тем числом знаков, которое реально даёт прибор: "2,0", а не "2" (нули в конце важны).
// Коэффициент 0.5 меняется так: #define READING_ERROR_FACTOR 1.0 до подключения заголовка (1.0 = цена деления).
// Если в CSV во второй строке величины указаны свои погрешности (паспорт прибора), они используются вместо расчёта.
// Зависит только от TableIO.hpp (RawTable, makeColumn, InputError и т.д.).

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

#include "TableIO.hpp"

#ifndef READING_ERROR_FACTOR
#define READING_ERROR_FACTOR 0.5    // доля цены последнего знака, которую берём как погрешность отсчёта
#endif

inline int decimalPlaces(std::string token)             // сколько знаков после запятой написал пользователь
{
    for (char& c : token) if (c == ',') c = '.';        // запятая = точка
    int exp10 = 0;
    const auto e = token.find_first_of("eE");           // порядок: 1.5e-3
    if (e != std::string::npos) { exp10 = std::atoi(token.c_str() + e + 1); token.erase(e); }
    int frac = 0;
    const auto dot = token.find('.');
    if (dot != std::string::npos) frac = static_cast<int>(token.size() - dot - 1);   // цифры после точки
    return frac - exp10;                                // может быть < 0 (для 1.5e3: 1 - 3 = -2 -> цена знака 100)
}

inline double readingError(const std::string& token)    // погрешность одного записанного значения
{
    return READING_ERROR_FACTOR * std::pow(10.0, -decimalPlaces(token));
}

// Из потока/файла: формат тот же (две строки на величину), но во второй строке достаточно одной единицы.
inline RawTable parseTableAuto(std::istream& in, const UnitCheck& unitOk = nullptr)
{
    using namespace tio_detail;
    RawTable t;
    std::string line;
    std::size_t lineNo = 0, headNo = 0;
    char delim = 0;
    bool havePending = false;
    std::vector<std::string> head;
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);     // BOM из Excel
        const std::string tl = trim(line);
        if (tl.empty() || tl[0] == '#') continue;
        if (!delim) delim = detectDelimiter(tl);
        const auto cells = split(tl, delim);
        if (!havePending) { head = cells; headNo = lineNo; havePending = true; continue; }
        RawColumn c = makeColumn(head, headNo, cells, lineNo, delim, unitOk);            // значения, единица, явные погрешности
        if (cells.size() == 1)                                                           // погрешности не заданы -> считаем сами
            for (std::size_t i = 0; i < c.values.size(); ++i) c.errors[i] = readingError(head[i + 1]);
        t.cols.push_back(std::move(c));
        havePending = false;
    }
    if (havePending)
        throw InputError(at(headNo) + "у величины '" + (head.empty() ? "" : head[0]) + "' нет второй строки (единица)");
    if (t.cols.empty())
        throw InputError("в данных нет ни одной величины (файл пуст или в нём только комментарии)");
    validateTable(t);
    return t;
}

inline RawTable readTableFileAuto(const std::string& path, const UnitCheck& unitOk = nullptr)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) throw InputError("не удалось открыть файл '" + path + "'");
    return parseTableAuto(f, unitOk);
}

// Ввод с клавиатуры по шагам: название, единица, значения. Погрешности программа считает сама.
// Заставку и подсказку печатает вызывающий код (см. console_demo.cpp), здесь только вопросы и проверка.
inline RawTable readTableConsoleAuto(std::istream& in, std::ostream& out, const UnitCheck& unitOk = nullptr)
{
    using namespace tio_detail;
    auto ask = [&](const std::string& prompt) {         // подсказка + строка (конец потока -> InputAborted)
        out << prompt << std::flush;
        std::string s;
        if (!std::getline(in, s)) throw InputAborted();
        return trim(s);
    };
    auto fail = [&](const std::string& msg) { out << "  ✗ " << msg << "\n"; };    // сообщение об ошибке

    RawTable t;
    for (;;) {
        out << "\n  ── Величина " << t.cols.size() + 1 << " (пустое название = конец ввода) ──\n";
        RawColumn c;
        c.name = ask("  Название:  ");
        if (c.name.empty()) {
            if (t.cols.empty()) { fail("введите хотя бы одну величину."); continue; }
            break;                                                              // конец ввода
        }
        bool dup = false;
        for (const auto& o : t.cols) dup = dup || o.name == c.name;
        if (dup) { fail("величина '" + c.name + "' уже введена."); continue; }

        for (;;) {                                      // единица
            c.unit = ask("  Единица:   ");
            if (c.unit.empty()) { fail("единица не указана."); continue; }
            if (unitOk && !unitOk(c.unit)) { fail("неизвестная единица '" + c.unit + "'."); continue; }
            break;
        }
        for (;;) {                                      // значения (пока не введены корректно)
            try {
                std::istringstream ss(ask("  Значения:  "));
                std::string tok;
                c.values.clear(); c.errors.clear();
                while (ss >> tok) {
                    c.values.push_back(parseNumber(tok, ';', 0));       // десятичная запятая допустима
                    c.errors.push_back(readingError(tok));              // погрешность по записи числа
                }
                if (c.values.empty()) throw InputError("нужно хотя бы одно значение");
                break;
            } catch (const InputAborted&) {
                throw;
            } catch (const InputError& e) {
                fail(std::string(e.what()) + ". Попробуйте ещё раз.");
            }
        }
        const auto mm = std::minmax_element(c.errors.begin(), c.errors.end());  // что именно посчитала программа
        std::ostringstream ss;
        ss << "  ✓ принято: " << c.values.size() << " знач., погрешность ";
        if (*mm.first == *mm.second) ss << "±" << *mm.first;
        else ss << "от ±" << *mm.first << " до ±" << *mm.second;
        out << ss.str() << "\n";
        t.cols.push_back(std::move(c));
    }
    validateTable(t);
    return t;
}