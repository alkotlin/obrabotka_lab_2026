#pragma once

#include <matplot/matplot.h>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>

#include "LeastSquares.hpp"
#include "MNK_base.h"

struct LinePoints {
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
};

namespace LabPlotter {

namespace detail_plot {

inline bool hasPositiveErrors(const std::vector<double>& err, std::size_t expected_size) {
    return err.size() == expected_size &&
           std::any_of(err.begin(), err.end(), [](double e) {
               return std::isfinite(e) && e > 0.0;
           });
}

inline void drawPointsWithErrors(
    const std::vector<double>& x,
    const std::vector<double>& y,
    const std::vector<double>& x_err,
    const std::vector<double>& y_err
) {
    using namespace matplot;

    const bool has_y_err = hasPositiveErrors(y_err, y.size());
    const bool has_x_err = hasPositiveErrors(x_err, x.size());

    if (has_y_err) {
        auto eby = errorbar(x, y, y_err, error_bar::type::vertical);
        eby->color("red")
           .marker("o")
           .marker_size(5)
           .marker_face_color("red")
           .line_style("none");
    } else {
        auto pts = plot(x, y, "o");
        pts->color("red")
           .marker("o")
           .marker_size(5)
           .marker_face_color("red")
           .line_style("none");
    }

    if (has_x_err) {
        hold(on);
        auto ebx = errorbar(x, y, x_err, error_bar::type::horizontal);
        ebx->color("red")
           .marker("none")
           .line_style("none");
    }
}

inline void finalizeFigure(
    const std::string& plot_title,
    const std::string& x_name, const std::string& x_unit,
    const std::string& y_name, const std::string& y_unit,
    const std::string& curve_label,
    const std::string& save_filename,
    bool show_window
) {
    using namespace matplot;

    title(plot_title);
    xlabel(x_name + (x_unit.empty() ? "" : ", " + x_unit));
    ylabel(y_name + (y_unit.empty() ? "" : ", " + y_unit));
    grid(on);
    gca()->minor_grid(true);

    auto leg = legend({curve_label, "Экспериментальные данные (±погрешности)"});
    leg->location(legend::general_alignment::topleft);

    if (!save_filename.empty()) {
        save(save_filename);
    }
    if (show_window) {
        show();
    }
}

} // namespace detail_plot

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
    const std::string& save_filename = "",
    bool show_window = false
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

    detail_plot::drawPointsWithErrors(x, y, x_err, y_err);

    hold(on);
    auto p = plot(x_line, y_line, "-b");
    p->line_width(2.0);

    detail_plot::finalizeFigure(
        plot_title, x_name, x_unit, y_name, y_unit,
        fit_lbl.str(), save_filename, show_window
    );
}

template <typename UX, typename UY, std::size_t N>
void plotLinearFitRows(
    const Row<UX, N>& x_row, const Row<UY, N>& y_row,
    const LinearFitResult<UX, UY>& fit,
    const std::string& x_name, const std::string& x_unit,
    const std::string& y_name, const std::string& y_unit,
    const std::string& plot_title = "Линейная аппроксимация (МНК)",
    const std::string& save_filename = "",
    bool show_window = false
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
    double x1 = lo - 0.05 * span;
    double x2 = hi + 0.05 * span;
    double a = fit.k.value.in(UnitK{});
    double b = fit.b.value.in(UY{});
    LinePoints lp{x1, a * x1 + b, x2, a * x2 + b};

    std::string unit_a = (x_unit == y_unit) ? "1" : (y_unit + "/" + x_unit);
    plotLinearFitRaw(
        x, y, x_err, y_err,
        a, fit.k.error.in(UnitK{}),
        b, fit.b.error.in(UY{}),
        lp,
        x_name, x_unit, y_name, y_unit, unit_a,
        plot_title, save_filename, show_window
    );
}

// Построение любой модели из иерархии Model<UX, UY> через model(xi) (operator())
template <typename UX, typename UY>
inline void plotModelCurve(
    const std::vector<double>& x,
    const std::vector<double>& y,
    const std::vector<double>& x_err,
    const std::vector<double>& y_err,
    const Model<UX, UY>& model,
    const std::string& x_name, const std::string& x_unit,
    const std::string& y_name, const std::string& y_unit,
    const std::string& plot_title,
    const std::string& save_filename = "",
    std::size_t num_samples = 200,
    bool show_window = false
) {
    using namespace matplot;
    if (x.empty() || y.empty() || num_samples == 0) return;

    auto [min_it, max_it] = std::minmax_element(x.begin(), x.end());
    double lo = *min_it;
    double hi = *max_it;
    double span = (hi - lo == 0.0) ? 1.0 : (hi - lo);
    double x_start = lo - 0.05 * span;
    double x_end   = hi + 0.05 * span;

    std::vector<double> x_grid(num_samples), y_curve(num_samples);
    for (std::size_t i = 0; i < num_samples; ++i) {
        double t = (num_samples > 1)
            ? static_cast<double>(i) / static_cast<double>(num_samples - 1)
            : 0.0;
        double xi = x_start + t * (x_end - x_start);
        x_grid[i]  = xi;
        y_curve[i] = model(xi);
    }

    std::ostringstream lbl;
    lbl << model.getName();
    const auto& params = model.getParams();
    if (!params.empty()) {
        lbl << " [";
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (i > 0) lbl << ", ";
            lbl << "p" << i << "=" << std::setprecision(4) << params[i];
        }
        lbl << "]";
    }

    auto fig = figure(true);
    fig->size(950, 700);

    detail_plot::drawPointsWithErrors(x, y, x_err, y_err);

    hold(on);
    auto p = plot(x_grid, y_curve, "-b");
    p->line_width(2.0);

    detail_plot::finalizeFigure(
        plot_title, x_name, x_unit, y_name, y_unit,
        lbl.str(), save_filename, show_window
    );
}

} // namespace LabPlotter