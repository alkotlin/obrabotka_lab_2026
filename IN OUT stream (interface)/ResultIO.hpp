#pragma once
// ResultIO.hpp: МНК по столбцам RawTable и возврат результатов для построения графиков.
// Самодостаточен: считает сам на чистых double и не зависит от LeastSquares.hpp, Eigen, lsqcpp и Au.
// Все данные возвращаются через структуры, чтобы их можно было подтянуть в программу для графиков.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>
#include "TableIO.hpp"

struct LinearFitRaw {               // результат подгонки на чистых числах
    double a = 0, da = 0;           // наклон и его погрешность
    double b = 0, db = 0;           // свободный член и его погрешность
    double r2 = 0;                  // R²
    double chi2 = 0;                // χ²
    int    dof = 0;                 // степени свободы n-2
    double redChi2 = 0;             // χ²/df
};

struct FitResult {                  // результат подгонки вместе с исходными данными
    RawColumn x, y;                 // копии столбцов (точки с погрешностями)
    bool weighted = false;          // true = взвешенный МНК
    bool scaled = false;            // true = погрешности умножены на √(χ²/df)
    std::size_t n = 0;              // число точек
    LinearFitRaw raw;               // a, da, b, db, R², χ², df
    
    std::string unitA() const { return x.unit == y.unit ? "1" : y.unit + "/" + x.unit; }
    bool goodFit() const { return weighted && raw.dof > 0 && raw.redChi2 >= 0.5 && raw.redChi2 <= 1.5; }
};

struct LinePoints {                 // две точки прямой для построения графика
    double x1, y1;                  // начало (с запасом 5% слева)
    double x2, y2;                  // конец (с запасом 5% справа)
};

namespace rio_detail {
    inline std::string fmt(double v, int prec = 6) {
        std::ostringstream ss;
        ss << std::setprecision(prec) << v;
        return ss.str();
    }

    inline LinearFitRaw olsRaw(const std::vector<double>& x, const std::vector<double>& y) {
        const std::size_t n = x.size();
        if (n != y.size()) throw InputError("x и y разной длины");
        if (n < 3) throw InputError("обычный МНК: нужно минимум 3 точки, а есть " + std::to_string(n));
        
        double xm = 0, ym = 0;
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
        const double s2 = ssRes / r.dof;
        r.da = std::sqrt(s2 / Sxx);
        r.db = std::sqrt(s2 * (1.0 / static_cast<double>(n) + xm * xm / Sxx));
        r.r2 = Syy > 0 ? 1.0 - ssRes / Syy : 1.0;
        r.chi2 = ssRes; r.redChi2 = s2;
        return r;
    }

    inline LinearFitRaw wolsRaw(const std::vector<double>& x, const std::vector<double>& y,
                                const std::vector<double>& sy, bool scale, bool& scaledOut) {
        const std::size_t n = x.size();
        if (n != y.size() || n != sy.size()) throw InputError("x, y и погрешности разной длины");
        if (n < 2) throw InputError("взвешенный МНК: нужно минимум 2 точки, а есть " + std::to_string(n));
        
        double S = 0, Sx = 0, Sy = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (!(sy[i] > 0.0)) throw InputError("взвешенный МНК: погрешность y у точки №" + std::to_string(i + 1) + " должна быть > 0");
            const double w = 1.0 / (sy[i] * sy[i]);
            S += w; Sx += w * x[i]; Sy += w * y[i];
        }
        
        const double xw = Sx / S, yw = Sy / S;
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
        scaledOut = scale && r.dof > 0;
        const double f = scaledOut ? r.redChi2 : 1.0;
        r.da = std::sqrt(f / Sxx);
        r.db = std::sqrt(f * (1.0 / S + xw * xw / Sxx));
        r.r2 = Syy > 0 ? 1.0 - r.chi2 / Syy : 1.0;
        return r;
    }

    inline std::string withErr(double v, double e) {
        std::ostringstream ss;
        if (!(e > 0) || !std::isfinite(e)) { ss << std::setprecision(6) << v << " ± 0"; return ss.str(); }
        const int exp10 = static_cast<int>(std::floor(std::log10(e)));
        const int decimals = std::min(15, std::max(0, 1 - exp10));
        ss << std::fixed << std::setprecision(decimals) << v << " ± " << e;
        return ss.str();
    }
}

inline bool hasErrors(const RawColumn& c) {
    for (double e : c.errors) if (!(e > 0)) return false;
    return !c.errors.empty();
}

inline const RawColumn& findColumn(const RawTable& t, std::string name) {
    std::string have;
    for (const auto& c : t.cols) {
        if (c.name == name) return c;
        have += (have.empty() ? "'" : ", '") + c.name + "'";
    }
    throw InputError("в таблице нет величины '" + name + "' (есть: " + have + ")");
}

inline const RawColumn& findColumn(const RawTable& t, const char* name) {
    return findColumn(t, std::string(name));
}

inline FitResult fitColumns(const RawColumn& x, const RawColumn& y, bool weighted, bool scaleErrors = true) {
    if (x.values.size() != y.values.size())
        throw InputError("у '" + x.name + "' и '" + y.name + "' разное число точек (" +
                        std::to_string(x.values.size()) + " и " + std::to_string(y.values.size()) + ")");
    
    FitResult r;
    r.x = x; r.y = y; r.weighted = weighted; r.n = x.values.size();
    
    if (weighted) {
        if (!hasErrors(y)) throw InputError("взвешенный МНК: у '" + y.name + "' должны быть заданы погрешности > 0");
        r.raw = rio_detail::wolsRaw(x.values, y.values, y.errors, scaleErrors, r.scaled);
    } else {
        r.raw = rio_detail::olsRaw(x.values, y.values);
    }
    return r;
}

// Вывод отчёта в терминал (или любой ostream)
inline void writeReport(std::ostream& os, const FitResult& r) {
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

// Возвращает две точки прямой с запасом 5% по краям для построения графика
inline LinePoints getLinePoints(const FitResult& r) {
    const auto mm = std::minmax_element(r.x.values.begin(), r.x.values.end());
    double lo = *mm.first, hi = *mm.second, span = hi - lo;
    if (span == 0) span = 1;
    lo -= 0.05 * span; hi += 0.05 * span;
    
    LinePoints lp;
    lp.x1 = lo; lp.y1 = r.raw.a * lo + r.raw.b;
    lp.x2 = hi; lp.y2 = r.raw.a * hi + r.raw.b;
    return lp;
}