#pragma once
// TableIO.hpp: ввод и вывод таблиц измерений (пункт 6 плана). Не зависит от Au и остального проекта.
// Формат CSV/TSV: разделитель (; , или табуляция) определяется сам. Каждая величина занимает 2 строки:
//   x;1;2;3             <- имя и значения
//   m;0.01;0.01;0.01    <- единица и погрешности (одно число = для всех значений, ничего = 0)
// Пустые строки и строки, начинающиеся с #, пропускаются.
// При разделителе ; или табуляции можно писать десятичную запятую (1,5), как экспортирует русский Excel.
// Файл .xlsx читается функцией readTableXlsx (объявлена внизу, реализована в Excel.cpp, где подключён OpenXLSX).
// Все строки в UTF-8 (имена и единицы могут быть на русском).

#include <cctype>      // std::isspace
#include <cmath>       // std::isfinite
#include <cstddef>     // std::size_t
#include <cstdlib>     // std::strtod
#include <fstream>     // файлы
#include <functional>  // std::function для проверки единиц
#include <iomanip>     // std::setprecision
#include <istream>
#include <ostream>
#include <set>         // проверка уникальности имён
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>     // std::move
#include <vector>

struct RawColumn {                  // одна величина без привязки к типам Au
    std::string name;               // имя (x, y, T ...)
    std::string unit;               // единица текстом (m, s, K ...)
    std::vector<double> values;     // значения
    std::vector<double> errors;     // погрешности, всегда того же размера, что values
};

struct RawTable { std::vector<RawColumn> cols; };   // таблица = набор величин

class InputError : public std::runtime_error {      // ошибка ввода с понятным текстом для пользователя
public: using std::runtime_error::runtime_error;
};

class InputAborted : public InputError {            // ввод прерван (конец потока: Ctrl+Z / Ctrl+D)
public: InputAborted() : InputError("ввод прерван") {}
};

using UnitCheck = std::function<bool(const std::string&)>;   // проверка единицы (nullptr = не проверять)

namespace tio_detail {

inline std::string trim(const std::string& s)       // убрать пробелы по краям (и неразрывные пробелы UTF-8 из Excel)
{
    std::size_t b = 0, e = s.size();
    auto isNbsp = [&](std::size_t i) {              // 0xC2 0xA0 = U+00A0
        return static_cast<unsigned char>(s[i]) == 0xC2 && static_cast<unsigned char>(s[i + 1]) == 0xA0;
    };
    for (;;) {
        if (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
        else if (e - b >= 2 && isNbsp(b)) b += 2;
        else break;
    }
    for (;;) {
        if (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
        else if (e - b >= 2 && isNbsp(e - 2)) e -= 2;
        else break;
    }
    return s.substr(b, e - b);
}

inline std::string at(std::size_t lineNo)           // префикс "строка N: " (для консоли пусто)
{
    return lineNo ? "строка " + std::to_string(lineNo) + ": " : "";
}

inline char detectDelimiter(const std::string& line)    // разделитель по первой строке данных
{
    if (line.find(';') != std::string::npos) return ';';
    if (line.find('\t') != std::string::npos) return '\t';
    return ',';
}

inline std::vector<std::string> split(const std::string& line, char d)  // разбить строку на ячейки
{
    std::vector<std::string> cells;
    std::string cell;
    std::istringstream ss(line);
    while (std::getline(ss, cell, d)) cells.push_back(trim(cell));
    while (!cells.empty() && cells.back().empty()) cells.pop_back();    // Excel любит лишние ";;;" в конце
    return cells;
}

inline double parseNumber(std::string s, char delim, std::size_t lineNo)    // строка -> число с проверкой
{
    if (delim != ',') for (char& c : s) if (c == ',') c = '.';              // десятичная запятая -> точка
    if (s.empty()) throw InputError(at(lineNo) + "пустая ячейка вместо числа");
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size() || !std::isfinite(v))                   // мусор в конце, nan или inf
        throw InputError(at(lineNo) + "'" + s + "' не является числом");
    return v;
}

// Собирает погрешности: пусто -> нули, одно число -> для всех, иначе ровно столько же, сколько значений
inline std::vector<double> fitErrors(std::vector<double> errs, std::size_t n, const std::string& name, std::size_t lineNo)
{
    for (double e : errs)
        if (e < 0) throw InputError(at(lineNo) + "отрицательная погрешность у '" + name + "'");
    if (errs.empty()) return std::vector<double>(n, 0.0);
    if (errs.size() == 1) return std::vector<double>(n, errs[0]);
    if (errs.size() != n)
        throw InputError(at(lineNo) + "у '" + name + "' значений " + std::to_string(n) +
                         ", а погрешностей " + std::to_string(errs.size()) + " (нужно 0, 1 или " + std::to_string(n) + ")");
    return errs;
}

inline RawColumn makeColumn(const std::vector<std::string>& head, std::size_t headNo,
                            const std::vector<std::string>& second, std::size_t secondNo,
                            char delim, const UnitCheck& unitOk)     // две строки -> одна величина
{
    RawColumn c;
    c.name = head.empty() ? "" : head[0];
    if (c.name.empty()) throw InputError(at(headNo) + "у величины нет имени");
    if (head.size() < 2) throw InputError(at(headNo) + "у величины '" + c.name + "' нет значений");
    c.unit = second.empty() ? "" : second[0];
    if (c.unit.empty()) throw InputError(at(secondNo) + "не указана единица величины '" + c.name + "'");
    if (unitOk && !unitOk(c.unit)) throw InputError(at(secondNo) + "неизвестная единица '" + c.unit + "'");
    for (std::size_t i = 1; i < head.size(); ++i) c.values.push_back(parseNumber(head[i], delim, headNo));
    std::vector<double> errs;
    for (std::size_t i = 1; i < second.size(); ++i) errs.push_back(parseNumber(second[i], delim, secondNo));
    c.errors = fitErrors(errs, c.values.size(), c.name, secondNo);
    return c;
}

inline std::string num(double v, bool decimalComma = false)   // число в текст (до 15 значащих цифр)
{
    std::ostringstream ss;
    ss << std::setprecision(15) << v;
    std::string s = ss.str();
    if (decimalComma) for (char& c : s) if (c == '.') c = ',';
    return s;
}

inline std::string jsonEscape(const std::string& s) // экранирование для JSON
{
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\') { r += '\\'; r += c; }
        else if (c == '\n') r += "\\n";
        else if (c == '\t') r += "\\t";
        else if (static_cast<unsigned char>(c) < 0x20) r += ' ';           // прочие управляющие символы
        else r += c;
    }
    return r;
}

inline bool endsWith(const std::string& s, const std::string& suf)
{
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

} // namespace tio_detail

// Проверка таблицы целиком: не пуста, размеры согласованы, имена не повторяются
inline void validateTable(const RawTable& t)
{
    if (t.cols.empty()) throw InputError("таблица пуста");
    std::set<std::string> names;
    for (const auto& c : t.cols) {
        if (c.values.empty()) throw InputError("у величины '" + c.name + "' нет значений");
        if (c.values.size() != c.errors.size()) throw InputError("у величины '" + c.name + "' число значений и погрешностей разное");
        if (!names.insert(c.name).second) throw InputError("имя '" + c.name + "' встречается дважды");
    }
}

// ---------------------------- ЧТЕНИЕ ---------------------------------------

inline RawTable parseTable(std::istream& in, const UnitCheck& unitOk = nullptr)  // из любого потока
{
    using namespace tio_detail;
    RawTable t;
    std::string line;
    std::size_t lineNo = 0, headNo = 0;
    char delim = 0;                                 // определим по первой строке данных
    bool havePending = false;                      // ждём вторую строку величины?
    std::vector<std::string> head;
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();                  // конец строки Windows
        if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);   // BOM из Excel
        const std::string tl = trim(line);
        if (tl.empty() || tl[0] == '#') continue;                                   // пропуск пустых и комментариев
        if (!delim) delim = detectDelimiter(tl);
        const auto cells = split(tl, delim);
        if (!havePending) { head = cells; headNo = lineNo; havePending = true; }
        else { t.cols.push_back(makeColumn(head, headNo, cells, lineNo, delim, unitOk)); havePending = false; }
    }
    if (havePending)
        throw InputError(at(headNo) + "у величины '" + (head.empty() ? "" : head[0]) + "' нет второй строки (единица и погрешности)");
    validateTable(t);
    return t;
}

inline RawTable parseTableString(const std::string& text, const UnitCheck& unitOk = nullptr)  // из строки
{
    std::istringstream ss(text);
    return parseTable(ss, unitOk);
}

inline RawTable readTableFile(const std::string& path, const UnitCheck& unitOk = nullptr)     // из CSV/TSV файла
{
    std::ifstream f(path, std::ios::binary);
    if (!f) throw InputError("не удалось открыть файл '" + path + "'");
    return parseTable(f, unitOk);
}

// Из .xlsx: формат как у Example.xlsx (первый лист; строка 1: имя, единица, имя, единица ...;
// ниже по столбцам: значения, погрешности, значения, погрешности ...). Реализация в Excel.cpp (нужен OpenXLSX).
RawTable readTableXlsx(const std::string& path, const UnitCheck& unitOk = nullptr);

// Интерактивный ввод. in/out параметрами, чтобы можно было тестировать. При ошибке просит повторить.
// Для кириллицы в консоли Windows нужен ConsoleUtf8.hpp (он переключает и ввод, и вывод на UTF-8).
inline RawTable readTableConsole(std::istream& in, std::ostream& out, const UnitCheck& unitOk = nullptr)
{
    using namespace tio_detail;
    auto ask = [&](const std::string& prompt) {         // вывести подсказку и прочитать строку
        out << prompt << std::flush;
        std::string s;
        if (!std::getline(in, s)) throw InputAborted();
        return trim(s);
    };
    auto numbers = [&](const std::string& s) {          // строка -> числа (разделитель пробел)
        std::vector<double> v;
        std::istringstream ss(s);
        std::string tok;
        while (ss >> tok) v.push_back(parseNumber(tok, ';', 0));
        return v;
    };

    RawTable t;
    out << "Ввод таблицы. Пустое имя величины завершает ввод. Десятичный разделитель: точка или запятая.\n";
    for (;;) {
        RawColumn c;
        c.name = ask("Имя величины (пусто = конец): ");
        if (c.name.empty()) break;
        bool dup = false;
        for (const auto& o : t.cols) dup = dup || o.name == c.name;
        if (dup) { out << "Ошибка: величина '" << c.name << "' уже введена.\n"; continue; }

        for (;;) {                                      // единица
            c.unit = ask("Единица (например m, s, K или м, с, К): ");
            if (c.unit.empty()) { out << "Ошибка: единица не указана.\n"; continue; }
            if (unitOk && !unitOk(c.unit)) { out << "Ошибка: неизвестная единица '" << c.unit << "'.\n"; continue; }
            break;
        }
        for (;;) {                                      // значения
            try {
                c.values = numbers(ask("Значения через пробел: "));
                if (c.values.empty()) throw InputError("нужно хотя бы одно значение");
                break;
            } catch (const InputAborted&) {
                throw;
            } catch (const InputError& e) {
                out << "Ошибка: " << e.what() << ". Попробуйте ещё раз.\n";
            }
        }
        for (;;) {                                      // погрешности
            try {
                c.errors = fitErrors(numbers(ask("Погрешности (одно число для всех, или по одному на значение, пусто = 0): ")),
                                     c.values.size(), c.name, 0);
                break;
            } catch (const InputAborted&) {
                throw;
            } catch (const InputError& e) {
                out << "Ошибка: " << e.what() << ". Попробуйте ещё раз.\n";
            }
        }
        t.cols.push_back(std::move(c));
    }
    validateTable(t);
    return t;
}

// ---------------------------- ЗАПИСЬ ---------------------------------------

// Тот же формат, что на входе. decimalComma = десятичная запятая (для русского Excel с разделителем ';').
inline void writeTableCsv(const RawTable& t, std::ostream& os, char delim = ';', bool decimalComma = false)
{
    using namespace tio_detail;
    if (decimalComma && delim == ',') throw InputError("десятичная запятая несовместима с разделителем ','");
    for (const auto& c : t.cols) {
        os << c.name;
        for (double v : c.values) os << delim << num(v, decimalComma);
        os << "\n" << c.unit;
        for (double e : c.errors) os << delim << num(e, decimalComma);
        os << "\n";
    }
}

inline void writeTableJson(const RawTable& t, std::ostream& os)    // {"columns":[{name,unit,values,errors}]}
{
    using namespace tio_detail;
    auto arr = [&](const std::vector<double>& v) {
        std::string s = "[";
        for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + num(v[i]);
        return s + "]";
    };
    os << "{\n  \"columns\": [\n";
    for (std::size_t i = 0; i < t.cols.size(); ++i) {
        const auto& c = t.cols[i];
        os << "    {\"name\": \"" << jsonEscape(c.name) << "\", \"unit\": \"" << jsonEscape(c.unit)
           << "\", \"values\": " << arr(c.values) << ", \"errors\": " << arr(c.errors) << "}"
           << (i + 1 < t.cols.size() ? "," : "") << "\n";
    }
    os << "  ]\n}\n";
}

// Формат по расширению: .json или CSV. forExcel (только для CSV): в начало файла пишется BOM, а числа с запятой,
// чтобы русский Excel открыл кириллицу и числа правильно; наше чтение понимает оба варианта.
inline void writeTableFile(const std::string& path, const RawTable& t, bool forExcel = true)
{
    std::ofstream f(path, std::ios::binary);
    if (!f) throw InputError("не удалось создать файл '" + path + "'");
    if (tio_detail::endsWith(path, ".json")) { writeTableJson(t, f); return; }
    if (forExcel) f << "\xEF\xBB\xBF";
    writeTableCsv(t, f, ';', forExcel);
}
