#pragma once
#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <limits>
#include <sstream>

#include "Matrix.h"
#include "PhysValue.h"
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
        for (std::size_t i = 0; i < rows; ++i)
            col[j + 1].push_back(i < c.values.size() ? cell(c.values[i], c.errors[i]) : " ");
    }

    std::vector<std::size_t> w(col.size(), 0);
    for (std::size_t j = 0; j < col.size(); ++j)
        for (const auto& s : col[j]) w[j] = std::max(w[j], dispLen(s));

    // Фикс: отступ "  " (2 пробела) — совпадает с row
    auto line = [&](const char* l, const char* m, const char* r) {
        out << "  " << l;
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
    else if (unit == "Hz"  || unit == "Гц")  return tryExtractRow<au::Hertz,     N>(irow, name, unit, out);
    else if (unit == "Ohm" || unit == "Ом")  return tryExtractRow<au::Ohms,      N>(irow, name, unit, out);
    else {
        throw std::runtime_error("Неизвестная единица '" + unit + "'.");
    }
}

template <std::size_t K, std::size_t Max>
static bool extractRowDispatch(std::size_t N, const IRow& irow, const std::string& name, const std::string& unit, RawColumn& out) {
    if (K == N) return extractRowByUnit<K>(irow, name, unit, out);
    if constexpr (K < Max) return extractRowDispatch<K + 1, Max>(N, irow, name, unit, out);
    return false;
}

inline RawTable matrixToRawTable(const Matrix& m, std::size_t N) {
    RawTable t;
    for (std::size_t i = 0; i < m.rowCount(); ++i) {
        std::cout << "  Строка " << (i + 1) << " из " << m.rowCount() << ":\n";
        std::cout << "    Название: " << std::flush;
        std::string name; std::getline(std::cin, name);
        std::cout << "    Единица (m/s/V/A/K/Hz/Ohm): " << std::flush;
        std::string unit; std::getline(std::cin, unit);
        RawColumn col;
        if (!extractRowDispatch<1, 50>(N, m[i], name, unit, col)) {
            throw std::runtime_error("Не удалось привести строку '" + name + "' (N=" + std::to_string(N) + ", unit='" + unit + "').");
        }
        t.cols.push_back(std::move(col));
    }
    return t;
}

inline void fitAndPrintAuto(const RawColumn& xCol, const RawColumn& yCol) {
    auto fit = fitColumns(xCol, yCol, true);
    writeReport(std::cout, fit);
}

} // namespace AutoLabIO