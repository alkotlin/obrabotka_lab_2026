#pragma once

#include <matplot/matplot.h>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>

#include "ResultIO.hpp"
#include "LeastSquares.hpp"

namespace LabPlotter {

inline void plotLinearFitRaw(
    const std::vector<double>& x,
    const std::vector<double>& y,
    const std::vector<double>& x_err,
    const std::vector<double>& y_err,
    double a, double da, double b, double db,
    const LinePoints& lp,
    const std::string& x_name, const std::string& x_unit,
    const std::string& y_name, const std::string& y_unit,
    const std::string& unit_a,
    const std::string& plot_title = "Линейная аппроксимация (МНК)",
    const std::string& save_filename = ""
) {
    using namespace matplot;
    if (x.empty() || y.empty()) return;

    std::vector<double> x_line = {lp.x1, lp.x2};
    std::vector<double> y_line = {lp.y1, lp.y2};

    std::ostringstream fit_lbl;
    fit_lbl << std::setprecision(4)
            << "МНК: " << y_name << " = (" << a << " ± " << da << ")·" << x_name
            << (b >= 0 ? " + " : " - ") << std::abs(b) << " [" << unit_a << "]";

    auto fig = figure(true);
    fig->size(950, 700);

    auto p = plot(x_line, y_line, "-b");
    p->line_width(2.0);
    hold(on);

    if (std::any_of(y_err.begin(), y_err.end(), [](double e) { return e > 0.0; })) {
        auto eby = errorbar(x, y, y_err, error_bar::type::vertical, "or");
        eby->marker_size(5).marker_face_color("red").line_style("");
    } else {
        plot(x, y, "or")->marker_size(5).marker_face_color("red");
    }

    if (std::any_of(x_err.begin(), x_err.end(), [](double e) { return e > 0.0; })) {
        errorbar(x, y, x_err, error_bar::type::horizontal, "r")->line_style("");
    }

    title(plot_title);
    xlabel(x_name + (x_unit.empty() ? "" : ", " + x_unit));
    ylabel(y_name + (y_unit.empty() ? "" : ", " + y_unit));
    grid(on);
    gca()->minor_grid(true);

    auto leg = legend({fit_lbl.str(), "Экспериментальные данные"});
    leg->location(legend::general_alignment::topleft);

    if (!save_filename.empty()) save(save_filename);
    show();
}

// Для интерактивного режима (AutoLabIO.hpp)
inline void plotFitResult(
    const FitResult& res,
    const std::string& plot_title = "Линейная аппроксимация (МНК)",
    const std::string& save_filename = ""
) {
    plotLinearFitRaw(
        res.x.values, res.y.values, res.x.errors, res.y.errors,
        res.raw.a, res.raw.da, res.raw.b, res.raw.db,
        getLinePoints(res),
        res.x.name, res.x.unit, res.y.name, res.y.unit, res.unitA(),
        plot_title, save_filename
    );
}

// Для классического режима (main.cpp)
template <typename UX, typename UY, std::size_t N>
void plotLinearFitRows(
    const Row<UX, N>& x_row, const Row<UY, N>& y_row,
    const LinearFitResult<UX, UY>& fit,
    const std::string& x_name, const std::string& x_unit,
    const std::string& y_name, const std::string& y_unit,
    const std::string& plot_title = "Линейная аппроксимация (МНК)",
    const std::string& save_filename = ""
) {
    using UnitK = typename LinearFitResult<UX, UY>::UnitK;
    std::vector<double> x(N), y(N), x_err(N), y_err(N);
    for (std::size_t i = 0; i < N; ++i) {
        x[i]     = x_row[i].value.in(UX{});
        y[i]     = y_row[i].value.in(UY{});
        x_err[i] = x_row[i].error.in(UX{});
        y_err[i] = y_row[i].error.in(UY{});
    }

    auto [min_it, max_it] = std::minmax_element(x.begin(), x.end());
    double lo = *min_it, hi = *max_it;
    double span = (hi - lo == 0.0) ? 1.0 : (hi - lo);
    double a = fit.k.value.in(UnitK{});
    double b = fit.b.value.in(UY{});
    LinePoints lp{lo - 0.05 * span, a * (lo - 0.05 * span) + b,
                  hi + 0.05 * span, a * (hi + 0.05 * span) + b};

    std::string unit_a = (x_unit == y_unit) ? "1" : (y_unit + "/" + x_unit);
    plotLinearFitRaw(
        x, y, x_err, y_err,
        a, fit.k.error.in(UnitK{}),
        b, fit.b.error.in(UY{}),
        lp,
        x_name, x_unit, y_name, y_unit, unit_a,
        plot_title, save_filename
    );
}

} // namespace LabPlotter
