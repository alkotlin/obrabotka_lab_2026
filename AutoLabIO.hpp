#pragma once
// AutoLabIO.hpp: IO-интерфейс с авто-расчётом погрешностей + мост к МНК проекта.
// Поддерживает прямой вызов конкретного режима ввода (1=клавиатура, 2=CSV, 3=Excel).

#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <limits>
#include <sstream>

#include <Eigen/Dense>
#include <lsqcpp/lsqcpp.hpp>

#include "Matrix.h"
#include "PhysValue.h"
#include "LeastSquares.hpp"
#include "au_all_units.hh"

#include "ConsoleUtf8.hpp"
#include "TableIO.hpp"
#include "AutoErrors.hpp"
#include "ResultIO.hpp"

extern Matrix ExcelEnter(const std::string& path, std::size_t count = 0);

namespace AutoLabIO {

static std::size_t dispLen(const std::string& s) {
    std::size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

static std::string pad(const std::string& s, std::size_t w) {
    return s + std::string(w > dispLen(s) ? w - dispLen(s) : 0, ' ');
}

static std::string rep(const std::string& s, std::size_t n) {
    std::string r;
    for (std::size_t i = 0; i < n; ++i) r += s;
    return r;
}

static std::string cell(double v, double e) {
    std::ostringstream ss;
    int k = 6;
    if (e > 0) k = std::max(0, std::min(10, static_cast<int>(std::lround(-std::log10(e / READING_ERROR_FACTOR)))));
    ss.setf(std::ios::fixed); ss.precision(k); ss << v;
    std::ostringstream es; es << e;
    return ss.str() + " ± " + es.str();
}

inline void printTable(const RawTable& t, std::ostream& out) {
    std::size_t rows = 0;
    for (const auto& c : t.cols) rows = std::max(rows, c.values.size());

    std::vector<std::vector<std::string>> col(t.cols.size() + 1);
    col[0].push_back("№");
    for (std::size_t i = 0; i < rows; ++i) col[0].push_back(std::to_string(i + 1));

    for (std::size_t j = 0; j < t.cols.size(); ++j) {
        const auto& c = t.cols[j];
        col[j + 1].push_back(c.name + ", " + c.unit);
        for (std::size_t i = 0; i < rows; ++i) {
            col[j + 1].push_back(i < c.values.size() ? cell(c.values[i], c.errors[i]) : " ");
        }
    }

    std::vector<std::size_t> w(col.size(), 0);
    for (std::size_t j = 0; j < col.size(); ++j)
        for (const auto& s : col[j]) w[j] = std::max(w[j], dispLen(s));

    auto line = [&](const char* l, const char* m, const char* r) {
        out << "   " << l;
        for (std::size_t j = 0; j < w.size(); ++j)
            out << rep("─", w[j] + 2) << (j + 1 < w.size() ? m : r);
        out << "\n";
    };
    auto row = [&](std::size_t i) {
        out << "  │";
        for (std::size_t j = 0; j < w.size(); ++j)
            out << " " << pad(col[j][i], w[j]) << " │";
        out << "\n";
    };

    line("┌", "┬", "┐"); row(0); line("├", "┼", "┤");
    for (std::size_t i = 1; i <= rows; ++i) row(i);
    line("└", "┴", "┘");
}

template <typename Unit, std::size_t N>
static bool tryExtractRow(const IRow& irow, const std::string& name, const std::string& unit, RawColumn& out) {
    auto* row = dynamic_cast<const Row<Unit, N>*>(&irow);
    if (!row) return false;
    out.name = name;
    out.unit = unit;
    out.values.resize(N);
    out.errors.resize(N);
    for (std::size_t i = 0; i < N; ++i) {
        out.values[i] = (*row)[i].value.in(Unit{});
        out.errors[i] = (*row)[i].error.in(Unit{});
    }
    return true;
}

template <std::size_t N>
static bool extractRowByUnit(const IRow& irow, const std::string& name, const std::string& unit, RawColumn& out) {
    if      (unit == "m"   || unit == "м")   return tryExtractRow<au::Meters,    N>(irow, name, unit, out);
    else if (unit == "s"   || unit == "с")   return tryExtractRow<au::Seconds,   N>(irow, name, unit, out);
    else if (unit == "V"   || unit == "В")   return tryExtractRow<au::Volts,     N>(irow, name, unit, out);
    else if (unit == "A"   || unit == "А")   return tryExtractRow<au::Amperes,   N>(irow, name, unit, out);
    else if (unit == "K"   || unit == "К")   return tryExtractRow<au::Kelvins,   N>(irow, name, unit, out);
    else if (unit == "kg"  || unit == "кг")  return tryExtractRow<au::Kilograms, N>(irow, name, unit, out);
    else if (unit == "Hz"  || unit == "Гц")  return tryExtractRow<au::Hertz,     N>(irow, name, unit, out);
    else if (unit == "Ohm" || unit == "Ом")  return tryExtractRow<au::Ohms,      N>(irow, name, unit, out);
    else {
        throw std::runtime_error("Неизвестная единица '" + unit + "'. Добавь её в маппинг extractRowByUnit.");
    }
}

inline RawTable matrixToRawTable(const Matrix& m, std::size_t N) {
    RawTable t;
    for (std::size_t i = 0; i < m.rowCount(); ++i) {
        std::cout << "  Строка " << (i + 1) << " из " << m.rowCount() << ":\n";
        std::cout << "    Название: " << std::flush;
        std::string name; std::getline(std::cin, name);
        std::cout << "    Единица (m/s/V/A/K/kg/Hz/Ohm): " << std::flush;
        std::string unit; std::getline(std::cin, unit);

        RawColumn col;
        if (!extractRowByUnit<N>(m[i], name, unit, col)) {
            throw std::runtime_error("Не удалось привести строку '" + name + "' к типу с единицей '" + unit + "'.");
        }
        t.cols.push_back(std::move(col));
    }
    return t;
}

template <typename UX, typename UY>
LinearFitResult<UX, UY> fitRawColumns(const RawColumn& xCol, const RawColumn& yCol, bool weighted = true) {
    if (xCol.values.size() != yCol.values.size() || xCol.values.empty()) {
        throw std::runtime_error("Массивы X и Y должны быть одинаковой длины и не пустыми");
    }

    std::vector<double> xs, ys, sy;
    xs.reserve(xCol.values.size());
    ys.reserve(yCol.values.size());
    sy.reserve(yCol.values.size());

    for (size_t i = 0; i < xCol.values.size(); ++i) {
        xs.push_back(xCol.values[i]);
        ys.push_back(yCol.values[i]);
        sy.push_back(weighted ? yCol.errors[i] : 0.0);
    }

    return detail::wrapLSQ<UX, UY>(xs, ys, weighted ? sy : std::vector<double>{});
}

inline void fitAndPrintAuto(const RawColumn& xCol, const RawColumn& yCol) {
    auto callFit = [&](auto ux, auto uy) {
        using UX = decltype(ux);
        using UY = decltype(uy);
        auto fit = fitRawColumns<UX, UY>(xCol, yCol, true);
        fit.print();
    };

    if      (xCol.unit == "m"  && yCol.unit == "s")  callFit(au::Meters{},    au::Seconds{});
    else if (xCol.unit == "s"  && yCol.unit == "m")  callFit(au::Seconds{},   au::Meters{});
    else if (xCol.unit == "V"  && yCol.unit == "A")  callFit(au::Volts{},     au::Amperes{});
    else if (xCol.unit == "A"  && yCol.unit == "V")  callFit(au::Amperes{},   au::Volts{});
    else if (xCol.unit == "K"  && yCol.unit == "s")  callFit(au::Kelvins{},   au::Seconds{});
    else if (xCol.unit == "kg" && yCol.unit == "m")  callFit(au::Kilograms{}, au::Meters{});
    else if (xCol.unit == "м"  && yCol.unit == "с")  callFit(au::Meters{},    au::Seconds{});
    else if (xCol.unit == "с"  && yCol.unit == "м")  callFit(au::Seconds{},   au::Meters{});
    else {
        std::cout << "  [!] Комбинация '" << xCol.unit << "' / '" << yCol.unit
                  << "' не в маппинге. Запуск в безразмерном режиме (au::si::One).\n";
        callFit(au::si::One{}, au::si::One{});
    }
}

// mode = 0: показать меню и спросить. mode = 1,2,3: выполнить сразу.
inline void runAutoLab(int mode = 0) {
    if (mode == 0) {
        std::cout << "\n=== ВВОД ДАННЫХ С АВТО-РАСЧЕТОМ ПОГРЕШНОСТЕЙ ===\n\n";
        std::cout << "Режим ввода:\n";
        std::cout << "  [1] Пошаговый ввод с клавиатуры\n";
        std::cout << "  [2] Вставка CSV из буфера обмена\n";
        std::cout << "  [3] Загрузить из Excel-файла\n> ";
        if (!(std::cin >> mode)) throw std::runtime_error("Некорректный ввод");
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }

    RawTable t;
    if (mode == 1) {
        t = readTableConsoleAuto(std::cin, std::cout);
    }
    else if (mode == 2) {
        std::cout << "  Вставьте данные. Завершите: Ctrl+D (Linux/Mac) или Ctrl+Z+Enter (Windows).\n> ";
        t = parseTableAuto(std::cin);
    }
    else if (mode == 3) {
        std::cout << "  Имя файла (например, data.xlsx): " << std::flush;
        std::string path; std::getline(std::cin, path);
        if (path.empty()) throw std::runtime_error("Имя файла не указано");
        
        std::cout << "  Количество строк (точек) в файле: " << std::flush;
        std::size_t N = 0;
        if (!(std::cin >> N) || N == 0) throw std::runtime_error("Некорректное количество строк");
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        std::cout << "\n  Чтение '" << path << "'...\n";
        Matrix m = ExcelEnter(path, N);
        std::cout << "\n  Укажи название и единицу для каждой строки файла:\n";
        t = matrixToRawTable(m, N);
    }
    else {
        throw std::runtime_error("Неверный режим");
    }

    std::cout << "\n── Принятая таблица ──\n";
    printTable(t, std::cout);

    if (t.cols.size() >= 2) {
        std::cout << "\n── Результаты МНК (Взвешенный, авто-подбор единиц) ──\n";
        fitAndPrintAuto(t.cols[0], t.cols[1]);
    }

    std::cout << "\n=== РАСЧЕТ ЗАВЕРШЕН ===\n";
}

} // namespace AutoLabIO