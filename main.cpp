#include "ConsoleUtf8.hpp" // Обязательно первым для правильного вывода ± и ²
#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <stdexcept>

#include <Eigen/Dense>
#include <lsqcpp/lsqcpp.hpp>

#include "Matrix.h"
#include "PhysValue.h"
#include "LeastSquares.hpp"
#include "MNK_base.h"
#include "Plotter.hpp"
#include "au_all_units.hh"

Matrix ExcelEnter(const std::string& path, std::size_t count = 0);

// Универсальный функтор невязки поверх любого Model<UX, UY>
template <typename UX, typename UY>
struct ModelResidualFunctor {
    static constexpr bool ComputesJacobian = false;

    inline static std::vector<double> x_data;
    inline static std::vector<double> y_data;
    inline static std::vector<double> sy_data;
    inline static const Model<UX, UY>* model_ptr = nullptr;

    template<typename Scalar, int Inputs, int Outputs>
    void operator()(const Eigen::Matrix<Scalar, Inputs, 1> &xval,
                    Eigen::Matrix<Scalar, Outputs, 1> &fval) const {
        if (!model_ptr) {
            throw std::runtime_error("ModelResidualFunctor: model_ptr не задан");
        }
        std::vector<double> params(static_cast<std::size_t>(xval.size()));
        for (int i = 0; i < xval.size(); ++i) {
            params[static_cast<std::size_t>(i)] = static_cast<double>(xval(i));
        }

        fval.resize(static_cast<Eigen::Index>(x_data.size()));
        for (std::size_t i = 0; i < x_data.size(); ++i) {
            double y_pred = model_ptr->evaluate(x_data[i], params);
            double diff = y_data[i] - y_pred;
            bool has_weights = (sy_data.size() == x_data.size()) && (sy_data[i] > 0.0);
            fval(static_cast<Eigen::Index>(i)) = has_weights ? (diff / sy_data[i]) : diff;
        }
    }
};

int main() {
    std::cout << "=== ЛАБОРАТОРНАЯ РАБОТА: ОБРАБОТКА ДАННЫХ ===\n\n";

    constexpr std::size_t N = 12;
    const std::string filename = "Example.xlsx";

    try {
        // 1. ЧТЕНИЕ ДАННЫХ ИЗ EXCEL
        std::cout << "1. Чтение данных из " << filename << "...\n";
        Matrix data = ExcelEnter(filename, N);

        auto* row_l = dynamic_cast<Row<au::Meters, N>*>(&data[0]);
        auto* row_t = dynamic_cast<Row<au::Seconds, N>*>(&data[1]);

        if (!row_l || !row_t) {
            throw std::runtime_error("Ошибка: Не удалось привести типы строк. Проверь единицы измерения в Excel (должны быть 'meters' и 'seconds').");
        }

        std::cout << "\n[Исходные данные]\n";
        data.print();

        // Извлекаем значения и погрешности для графиков (с сохранением погрешностей)
        std::vector<double> t_vals(N), l_vals(N), t_errs(N), l_errs(N);
        for (std::size_t i = 0; i < N; ++i) {
            t_vals[i] = (*row_t)[i].value.in(au::Seconds{});
            l_vals[i] = (*row_l)[i].value.in(au::Meters{});
            t_errs[i] = (*row_t)[i].error.in(au::Seconds{});
            l_errs[i] = (*row_l)[i].error.in(au::Meters{});
        }

        // 2. КОСВЕННЫЕ РАСЧЁТЫ ПО ТОЧКАМ
        std::cout << "\n2. Косвенные расчеты по точкам (операции над PhysValue)\n";

        std::cout << "Скорость v = l / t:\n";
        for (std::size_t i = 0; i < N; ++i) {
            auto v = (*row_l)[i] / (*row_t)[i];
            std::cout << "  Точка " << i + 1 << ": v = "
                      << v.value.in(au::meters / au::seconds) << " ± "
                      << v.error.in(au::meters / au::seconds) << " м/с\n";
        }

        std::cout << "\nПриращение пути (l[i] - l[i-1]):\n";
        for (std::size_t i = 1; i < N; ++i) {
            auto delta_l = (*row_l)[i] - (*row_l)[i - 1];
            std::cout << "  l[" << i << "] - l[" << i - 1 << "] = "
                      << delta_l.value.in(au::meters) << " ± "
                      << delta_l.error.in(au::meters) << " м\n";
        }

        // 3. ЛИНЕЙНЫЙ МНК + ГРАФИК ПРЯМОЙ С ПОГРЕШНОСТЯМИ
        std::cout << "\n3. Линейный МНК (Зависимость l от t)\n";

        std::cout << "\n--- Обычный МНК (без учета погрешностей) ---\n";
        auto fit_ols = fitMatrix<au::Seconds, au::Meters, N>(data, 1, 0, false);
        fit_ols.print();

        std::cout << "\n--- Взвешенный МНК (с учетом погрешностей) ---\n";
        auto fit_wols = fitMatrix<au::Seconds, au::Meters, N>(data, 1, 0, true);
        fit_wols.print();

        LabPlotter::plotLinearFitRows<au::Seconds, au::Meters, N>(
            *row_t, *row_l, fit_wols,
            "t", "s", "l", "m",
            "Линейный МНК: l(t)",
            "linear_fit.png"
        );

        // 4. НЕЛИНЕЙНАЯ МОДЕЛЬ ЧЕРЕЗ Model + operator()(x) И ЗАДАННЫЕ КОЭФФИЦИЕНТЫ
        std::cout << "\n4. Нелинейный МНК и кривая модели через operator()\n";

        using ExpModel = ExponentialModel<au::Seconds, au::Meters>;
        using ExpFunctor = ModelResidualFunctor<au::Seconds, au::Meters>;

        ExpModel exp_model;
        std::vector<double> guess_vec = exp_model.getInitialGuess(t_vals, l_vals);

        ExpFunctor::x_data = t_vals;
        ExpFunctor::y_data = l_vals;
        ExpFunctor::sy_data = l_errs;
        ExpFunctor::model_ptr = &exp_model;

        lsqcpp::LevenbergMarquardtX<double, ExpFunctor> opt;
        Eigen::VectorXd guess(2);
        guess << guess_vec[0], guess_vec[1];

        auto result = opt.minimize(guess);
        std::cout << "A = " << result.xval(0) << "\n";
        std::cout << "alpha = " << result.xval(1) << "\n";
        std::cout << "chi2 = " << result.fval.squaredNorm() << "\n";

        // Вариант А: строим кривую по подобранным коэффициентам через operator()(x)
        exp_model.setParams({result.xval(0), result.xval(1)});
        LabPlotter::plotModelCurve(
            t_vals, l_vals, t_errs, l_errs,
            exp_model,
            "t", "s", "l", "m",
            "Аппроксимация экспонентой: l(t)",
            "exp_fit.png"
        );

        // Вариант Б: задаём свои коэффициенты вручную и строим график через тот же operator()(x)
        // exp_model.setParams({2.5, 0.05});
        // LabPlotter::plotModelCurve(
        //     t_vals, l_vals, t_errs, l_errs,
        //     exp_model,
        //     "t", "s", "l", "m",
        //     "Заданная экспоненциальная модель: l(t)",
        //     "exp_custom.png"
        // );

    } catch (const std::exception& e) {
        std::cerr << "\n[ОШИБКА] " << e.what() << "\n";
        return 1;
    }

    std::cout << "\n=== РАСЧЕТ ЗАВЕРШЕН ===\n";
    return 0;
}