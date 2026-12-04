#pragma once
#include <cmath>
#include <cstddef>
#include <ostream>
#include <stdexcept>
#include <vector>
#include <iostream>
#include <string>
#include <memory>

#include <Eigen/Dense>
#include <lsqcpp/lsqcpp.hpp>

#include "Matrix.h"
#include "PhysValue.h"


// Структура результата и вывод 
template <typename UnitX, typename UnitY>
struct LinearFitResult {
    using UnitK = typename decltype(au::QuantityD<UnitY>{} / au::QuantityD<UnitX>{})::Unit;
    using UnitB = UnitY;

    PhysValue<UnitK> k;  // коэффицент наклона 
    PhysValue<UnitB> b;  // свободный член 
    double chi_squared = 0;
    int degrees_of_freedom = 0;
    double reduced_chi_squared = 0;

    bool isGoodFit() const { 
        return reduced_chi_squared >= 0.5 && reduced_chi_squared <= 1.5; 
    }
    
    void print() const {
        std::cout << "=== Результаты аппроксимации ===\n";
        std::cout << "k = " << k << "\n";
        std::cout << "b = " << b << "\n";
        std::cout << "χ² = " << chi_squared << ", df = " << degrees_of_freedom 
                  << ", χ²/df = " << reduced_chi_squared << "\n";
        if (isGoodFit()) std::cout << "Модель адекватна данным\n";
        else std::cout << "Плохое соответствие\n";
        std::cout << "================================\n";
    }
};

// Внутренняя математика (namespace detail)
namespace detail { 

struct LinearError {
    static constexpr bool ComputesJacobian = false; // чтобы решал  численно 

    // inline позволяет определить статические поля прямо внутри структуры и иметь единый экземпляр на всю программу. Это нужно потому, что lsqcpp::LevenbergMarquardtX создаёт/использует функтор через конструктор по умолчанию без передачи параметров в конструктор.
    inline static std::vector<double> x;
    inline static std::vector<double> y;
    inline static std::vector<double> sy;

    template<typename Scalar, int Inputs, int Outputs>
    void operator()(const Eigen::Matrix<Scalar, Inputs, 1> &xval, Eigen::Matrix<Scalar, Outputs, 1> &fval) const {
        fval.resize(x.size());
        for (size_t i = 0; i < x.size(); ++i) {
            double y_pred = xval(0) * x[i] + xval(1);
            fval(i) = sy.empty() ? (y[i] - y_pred) : (y[i] - y_pred) / sy[i];  // взвешенный мнк считается если погрешность не 0
        }
    }
};

template <typename UX, typename UY>
LinearFitResult<UX, UY> wrapLSQ(const std::vector<double>& x_in, const std::vector<double>& y_in, const std::vector<double>& sy_in) {
    // 1. Загружаем данные в статические поля структуры
    LinearError::x = x_in;
    LinearError::y = y_in;
    LinearError::sy = sy_in;

    // 2. Создаем оптимизатор
    lsqcpp::LevenbergMarquardtX<double, LinearError> opt;
    
    Eigen::VectorXd guess(2);
    guess << 1.0, 0.0;  // начальное приближение ( можно менять )

    // 3. Запускаем
    auto res = opt.minimize(guess); // градиентный спуск + 

    double chi2 = res.fval.squaredNorm();
    int dof = x_in.size() - 2;
    double red_chi2 = (dof > 0) ? chi2 / dof : 0;

    // 4. Считаем погрешности
    Eigen::MatrixXd J(x_in.size(), 2);
    Eigen::VectorXd W = Eigen::VectorXd::Ones(x_in.size());
    for (size_t i = 0; i < x_in.size(); ++i) {
        J(i, 0) = x_in[i]; 
        J(i, 1) = 1.0;
        if (!sy_in.empty()) W(i) = 1.0 / (sy_in[i] * sy_in[i]);
    }
    
    Eigen::Matrix2d cov = Eigen::Matrix2d::Zero();
    Eigen::Matrix2d JtWJ = J.transpose() * W.asDiagonal() * J;
    
    if (std::abs(JtWJ.determinant()) > 1e-15) {
        cov = red_chi2 * JtWJ.inverse();
    }
    
    using UnitK = typename LinearFitResult<UX, UY>::UnitK;
    
    PhysValue<UnitK> k_val(
        au::QuantityMaker<UnitK>{}(res.xval(0)),
        au::QuantityMaker<UnitK>{}(std::sqrt(cov(0,0)))
    );
    
    PhysValue<UY> b_val(
        au::QuantityMaker<UY>{}(res.xval(1)),
        au::QuantityMaker<UY>{}(std::sqrt(cov(1,1)))
    );

    LinearFitResult<UX, UY> f{k_val, b_val, chi2, dof, red_chi2};
    
    return f;
}

} // <--- ЗДЕСЬ ЗАКРЫВАЕТСЯ namespace detail. ВСЁ, БОЛЬШЕ НИЧЕГО ВНУТРИ НЕГО НЕТ!

// ============================================================================
// 3. Публичные функции (они находятся в глобальном пространстве имен)
// ============================================================================

template <typename UX, typename UY, std::size_t N>
LinearFitResult<UX, UY> fitOLS(const Row<UX, N>& x, const Row<UY, N>& y) {
    std::vector<double> xs(N), ys(N);
    for (std::size_t i = 0; i < N; ++i) {
        xs[i] = x[i].value.in(UX{});
        ys[i] = y[i].value.in(UY{});
    }
    return detail::wrapLSQ<UX, UY>(xs, ys, {});
}

template <typename UX, typename UY, std::size_t N>
LinearFitResult<UX, UY> fitWOLS(const Row<UX, N>& x, const Row<UY, N>& y) {
    std::vector<double> xs(N), ys(N), sy(N);
    for (std::size_t i = 0; i < N; ++i) {
        xs[i] = x[i].value.in(UX{});
        ys[i] = y[i].value.in(UY{});
        sy[i] = y[i].error.in(UY{});
    }
    return detail::wrapLSQ<UX, UY>(xs, ys, sy);
}

template <typename UX, typename UY, std::size_t N>
LinearFitResult<UX, UY> fitMatrix(const Matrix& m, size_t idx_x, size_t idx_y, bool weighted = false) {
    auto* row_x = dynamic_cast<const Row<UX, N>*>(&m[idx_x]);
    auto* row_y = dynamic_cast<const Row<UY, N>*>(&m[idx_y]);

    if (!row_x || !row_y) {
        throw std::runtime_error("Ошибка приведения типов в fitMatrix");
    }
    
    return weighted ? fitWOLS(*row_x, *row_y) : fitOLS(*row_x, *row_y);
}