#pragma once
// ResultIO.hpp: МНК по столбцам RawTable и экспорт результатов (отчёт, точки, прямая, скрипт графика).
// Самодостаточен: считает сам на чистых double и не зависит от LeastSquares.hpp, Eigen, lsqcpp и Au.
// Поэтому число точек и единицы могут быть известны только во время выполнения.
// Конвенции те же, что в LeastSquares.hpp: y = a*x + b, вес точки 1/σ_y², а погрешности взвешенного МНК
// масштабируются на χ²/df (как cov = χ²/df · (JᵀWJ)⁻¹ в wrapLSQ), чтобы числа совпадали с основным расчётом.
// Использование:  auto fit = fitColumns(findColumn(t, "l"), findColumn(t, "t"), true);
//                 writeReport(std::cout, fit);  writeFitFiles("out/lab1", fit);

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

#include "TableIO.hpp"

struct LinearFitRaw {               // результат подгонки на чистых числах
    double a = 0, da = 0;           // наклон и его погрешность
    double b = 0, db = 0;           // свободный член и его погрешность
    double r2 = 0;                  // R² (у взвешенного МНК тоже взвешенный)
    double chi2 = 0;                // сумма квадратов остатков: взвешенный = Σ((y-ax-b)/σ)², обычный = Σ(y-ax-b)²
    int    dof = 0;                 // степени свободы n-2
    double redChi2 = 0;             // chi2/dof (0, если dof <= 0)
};

namespace rio_detail {

inline std::string fmt(double v, int prec = 6)          // число в текст без изменения состояния чужих потоков
{
    std::ostringstream ss;
    ss << std::setprecision(prec) << v;
    return ss.str();
}

inline LinearFitRaw olsRaw(const std::vector<double>& x, const std::vector<double>& y)   // обычный МНК
{
    const std::size_t n = x.size();
    if (n != y.size()) throw InputError("x и y разной длины");
    if (n < 3) throw InputError("обычный МНК: нужно минимум 3 точки, а есть " + std::to_string(n));

    double xm = 0, ym = 0;                                  // средние (считаем от центра: меньше потерь точности)
    for (std::size_t i = 0; i < n; ++i) { xm += x[i]; ym += y[i]; }
    xm /= static_cast<double>(n); ym /= static_cast<double>(n);

    double Sxx = 0, Sxy = 0, Syy = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double dx = x[i] - xm, dy = y[i] - ym;
        Sxx += dx * dx; Sxy += dx * dy; Syy += dy * dy;
    }
    if (!(Sxx > 0)) throw InputError("все значения x одинаковы: прямую провести нельзя");

    LinearFitRaw r;
    r.a = Sxy / Sxx;
    r.b = ym - r.a * xm;
    double ssRes = 0;
    for (std::size_t i = 0; i < n; ++i) { const double e = y[i] - r.a * x[i] - r.b; ssRes += e * e; }

    r.dof = static_cast<int>(n) - 2;
    const double s2 = ssRes / r.dof;                        // дисперсия точки
    r.da = std::sqrt(s2 / Sxx);
    r.db = std::sqrt(s2 * (1.0 / static_cast<double>(n) + xm * xm / Sxx));
    r.r2 = Syy > 0 ? 1.0 - ssRes / Syy : 1.0;
    r.chi2 = ssRes; r.redChi2 = s2;
    return r;
}

// Взвешенный МНК. scale = true: погрешности умножаются на sqrt(χ²/df) (если df > 0), иначе берутся из заданных σ_y.
inline LinearFitRaw wolsRaw(const std::vector<double>& x, const std::vector<double>& y,
                            const std::vector<double>& sy, bool scale, bool& scaledOut)
{
    const std::size_t n = x.size();
    if (n != y.size() || n != sy.size()) throw InputError("x, y и погрешности разной длины");
    if (n < 2) throw InputError("взвешенный МНК: нужно минимум 2 точки, а есть " + std::to_string(n));

    double S = 0, Sx = 0, Sy = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (!(sy[i] > 0.0))                                 // ловит 0, отрицательные и NaN
            throw InputError("взвешенный МНК: погрешность y у точки №" + std::to_string(i + 1) + " должна быть > 0");
        const double w = 1.0 / (sy[i] * sy[i]);
        S += w; Sx += w * x[i]; Sy += w * y[i];
    }
    const double xw = Sx / S, yw = Sy / S;                  // взвешенные средние

    double Sxx = 0, Sxy = 0, Syy = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 1.0 / (sy[i] * sy[i]), dx = x[i] - xw, dy = y[i] - yw;
        Sxx += w * dx * dx; Sxy += w * dx * dy; Syy += w * dy * dy;
    }
    if (!(Sxx > 0)) throw InputError("все значения x одинаковы: прямую провести нельзя");

    LinearFitRaw r;
    r.a = Sxy / Sxx;
    r.b = yw - r.a * xw;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 1.0 / (sy[i] * sy[i]), e = y[i] - r.a * x[i] - r.b;
        r.chi2 += w * e * e;
    }
    r.dof = static_cast<int>(n) - 2;
    r.redChi2 = r.dof > 0 ? r.chi2 / r.dof : 0.0;

    scaledOut = scale && r.dof > 0;                         // при df = 0 масштабировать нечем
    const double f = scaledOut ? r.redChi2 : 1.0;
    r.da = std::sqrt(f / Sxx);
    r.db = std::sqrt(f * (1.0 / S + xw * xw / Sxx));
    r.r2 = Syy > 0 ? 1.0 - r.chi2 / Syy : 1.0;
    return r;
}

inline std::string withErr(double v, double e)  // "2.005 ± 0.035": погрешность с 2 значащими цифрами, значение до того же знака
{
    std::ostringstream ss;
    if (!(e > 0) || !std::isfinite(e)) { ss << std::setprecision(6) << v << " ± 0"; return ss.str(); }
    const int exp10 = static_cast<int>(std::floor(std::log10(e)));
    const int decimals = std::min(15, std::max(0, 1 - exp10));
    ss << std::fixed << std::setprecision(decimals) << v << " ± " << e;
    return ss.str();
}

inline std::string baseName(const std::string& path)    // имя файла без папок
{
    const auto p = path.find_last_of("/\\");
    return p == std::string::npos ? path : path.substr(p + 1);
}

inline std::string py(const std::string& s)             // экранирование для строки Python/matplotlib
{
    std::string r;
    for (char c : s) {
        if (c == '\n') { r += "\\n"; continue; }
        if (c == '\r') continue;
        if (c == '\\' || c == '"') r += '\\';
        if (c == '$') r += "\\\\";                      // "$" не должен включать mathtext
        r += c;
    }
    return r;
}

inline std::ofstream openOut(const std::string& path)   // открыть файл на запись или кинуть понятную ошибку
{
    std::ofstream f(path, std::ios::binary);
    if (!f) throw InputError("не удалось создать файл '" + path + "' (папка должна существовать)");
    return f;
}

} // namespace rio_detail

struct FitResult {                  // результат подгонки вместе с исходными данными
    RawColumn x, y;                 // копии столбцов
    bool weighted = false;          // true = взвешенный МНК
    bool scaled = false;            // true = погрешности взвешенного МНК умножены на sqrt(χ²/df)
    std::size_t n = 0;              // число точек
    LinearFitRaw raw;               // a, da, b, db, R², χ², df
    std::string unitA() const { return x.unit == y.unit ? "1" : y.unit + "/" + x.unit; }  // единица наклона текстом
    bool goodFit() const            // то же окно 0.5..1.5, что LinearFitResult::isGoodFit (только для взвешенного)
    { return weighted && raw.dof > 0 && raw.redChi2 >= 0.5 && raw.redChi2 <= 1.5; }
};

inline bool hasErrors(const RawColumn& c)   // все погрешности > 0: можно считать взвешенный МНК
{
    for (double e : c.errors) if (!(e > 0)) return false;
    return !c.errors.empty();
}

inline const RawColumn& findColumn(const RawTable& t, std::string name)   // величина по имени
{
    std::string have;
    for (const auto& c : t.cols) {
        if (c.name == name) return c;
        have += (have.empty() ? "'" : ", '") + c.name + "'";
    }
    throw InputError("в таблице нет величины '" + name + "' (есть: " + have + ")");
}

inline const RawColumn& findColumn(const RawTable& t, const char* name)   // для findColumn(t, "x") без временной строки
{
    return findColumn(t, std::string(name));
}

// scaleErrors касается только взвешенного МНК: true = как в LeastSquares.hpp (умножить на sqrt(χ²/df)),
// false = погрешности строго из заданных σ_y.
inline FitResult fitColumns(const RawColumn& x, const RawColumn& y, bool weighted, bool scaleErrors = true)
{
    if (x.values.size() != y.values.size())
        throw InputError("у '" + x.name + "' и '" + y.name + "' разное число точек (" +
                         std::to_string(x.values.size()) + " и " + std::to_string(y.values.size()) + ")");
    FitResult r;
    r.x = x; r.y = y; r.weighted = weighted; r.n = x.values.size();
    if (weighted) {
        if (!hasErrors(y)) throw InputError("взвешенный МНК: у '" + y.name + "' должны быть заданы погрешности > 0");
        r.raw = rio_detail::wolsRaw(x.values, y.values, y.errors, scaleErrors, r.scaled);   // веса 1/σ_y²
    } else {
        r.raw = rio_detail::olsRaw(x.values, y.values);
    }
    return r;
}

inline void writeReport(std::ostream& os, const FitResult& r)   // текстовый отчёт
{
    using namespace rio_detail;
    std::string method = "обычный МНК (погрешности y не используются)";
    if (r.weighted)
        method = std::string("взвешенный МНК (веса 1/σ_y²") +
                 (r.scaled ? ", погрешности умножены на √(χ²/df))" : ")");

    std::string text;
    text += "Линейная аппроксимация y = a*x + b\n";
    text += "x: " + r.x.name + " [" + r.x.unit + "],  y: " + r.y.name + " [" + r.y.unit + "]\n";
    text += "Метод: " + method + "\n";
    text += "Точек: " + std::to_string(r.n) + "\n";
    text += "a = " + withErr(r.raw.a, r.raw.da) + " [" + r.unitA() + "]\n";
    text += "b = " + withErr(r.raw.b, r.raw.db) + " [" + r.y.unit + "]\n";
    text += "R² = " + fmt(r.raw.r2) + "\n";
    if (r.weighted && r.raw.dof > 0)
        text += "χ² = " + fmt(r.raw.chi2) + ", df = " + std::to_string(r.raw.dof) +
                ", χ²/df = " + fmt(r.raw.redChi2) +
                (r.goodFit() ? " (модель адекватна данным)" : " (плохое соответствие)") + "\n";
    os << text;
}

// Все файлы результата с общим префиксом (папка в префиксе должна существовать, например "out/lab1")
inline void writeFitFiles(const std::string& prefix, const FitResult& r)
{
    using namespace rio_detail;
    const std::string rep = prefix + "_report.txt", pts = prefix + "_points.dat",
                      lin = prefix + "_line.dat",   scr = prefix + "_plot.py", png = prefix + "_plot.png";

    { auto f = openOut(rep); writeReport(f, r); }                       // отчёт

    { auto f = openOut(pts);                                            // точки: x y sx sy
      f << "# " << r.x.name << "[" << r.x.unit << "] " << r.y.name << "[" << r.y.unit << "] err_x err_y\n"
        << std::setprecision(12);
      for (std::size_t i = 0; i < r.n; ++i)
          f << r.x.values[i] << " " << r.y.values[i] << " " << r.x.errors[i] << " " << r.y.errors[i] << "\n"; }

    { auto f = openOut(lin);                                            // две точки прямой с запасом 5% по краям
      const auto mm = std::minmax_element(r.x.values.begin(), r.x.values.end());
      double lo = *mm.first, hi = *mm.second, span = hi - lo;
      if (span == 0) span = 1;
      lo -= 0.05 * span; hi += 0.05 * span;
      f << "# x y\n" << std::setprecision(12)
        << lo << " " << r.raw.a * lo + r.raw.b << "\n" << hi << " " << r.raw.a * hi + r.raw.b << "\n"; }

    { auto f = openOut(scr);                                            // скрипт: python <prefix>_plot.py
      f << "# -*- coding: utf-8 -*-\n"
        << "# Строит график по файлам рядом: pip install numpy matplotlib\n"
        << "import os\nimport numpy as np\nimport matplotlib.pyplot as plt\n\n"
        << "os.chdir(os.path.dirname(os.path.abspath(__file__)))   # файлы данных лежат рядом со скриптом\n"
        << "p = np.loadtxt(\"" << py(baseName(pts)) << "\", ndmin=2, encoding=\"utf-8\")\n"
        << "l = np.loadtxt(\"" << py(baseName(lin)) << "\", ndmin=2, encoding=\"utf-8\")\n"
        << "plt.errorbar(p[:, 0], p[:, 1], xerr=p[:, 2], yerr=p[:, 3], fmt=\"o\", capsize=3, label=\"данные\")\n"
        << "plt.plot(l[:, 0], l[:, 1], label=\"y = a·x + b\")\n"
        << "plt.xlabel(\"" << py(r.x.name + ", " + r.x.unit) << "\")\n"
        << "plt.ylabel(\"" << py(r.y.name + ", " + r.y.unit) << "\")\n"
        << "plt.grid(True)\nplt.legend()\n"
        << "plt.savefig(\"" << py(baseName(png)) << "\", dpi=200)\nplt.show()\n"; }
}
