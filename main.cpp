#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <stdexcept>
#include <limits>

#include <Eigen/Dense>
#include <unsupported/Eigen/LevenbergMarquardt>

#include "Matrix.h"
#include "PhysValue.h"
#include "au_all_units.hh"
#include "ConsoleUtf8.hpp"
#include "ResultIO.hpp"
#include "AutoLabIO.hpp"
#include "TableIO.hpp"

extern Matrix ExcelEnter(const std::string& path, std::size_t count);

// ─────────────────────────────────────────────────────────────────────
// Сигнал возврата в меню
// ─────────────────────────────────────────────────────────────────────
struct GoToMenu : std::runtime_error {
    GoToMenu() : std::runtime_error("menu") {}
};

// ─────────────────────────────────────────────────────────────────────
// Ввод с проверкой спец-команды "?" → меню
// ─────────────────────────────────────────────────────────────────────

// Читает строку. "?" → меню, пустой ввод → повтор запроса.
static std::string readLine(const std::string& prompt) {
    while (true) {
        std::cout << prompt << std::flush;
        std::string s;
        if (!std::getline(std::cin, s)) throw GoToMenu();
        if (s == "?") throw GoToMenu();
        if (s.empty()) {
            std::cerr << "  [!] Пустой ввод. (? — меню)\n";
            continue;
        }
        return s;
    }
}

// Читает число в диапазоне. "?" → меню, пустой ввод → повтор.
static int readInt(const std::string& prompt, int lo, int hi) {
    while (true) {
        std::cout << prompt << std::flush;
        std::string s;
        if (!std::getline(std::cin, s)) throw GoToMenu();
        if (s == "?") throw GoToMenu();
        if (s.empty()) {
            std::cerr << "  [!] Пустой ввод. (? — меню)\n";
            continue;
        }
        try {
            int v = std::stoi(s);
            if (v < lo || v > hi) {
                std::cerr << "  [!] Число должно быть от " << lo << " до " << hi
                          << ". (? — меню)\n";
                continue;
            }
            return v;
        } catch (...) {
            std::cerr << "  [!] Некорректный ввод. (? — меню)\n";
        }
    }
}

// ─────────────────────────────────────────────────────────────────────
// Функтор для Eigen LM (экспонента y = A * exp(-alpha * x))
// ─────────────────────────────────────────────────────────────────────
struct ExponentialFunctor {
    const std::vector<double>& x_data;
    const std::vector<double>& y_data;

    ExponentialFunctor(const std::vector<double>& x, const std::vector<double>& y)
        : x_data(x), y_data(y) {}

    typedef double Scalar;
    typedef Eigen::Matrix<double, Eigen::Dynamic, 1> InputType;
    typedef Eigen::Matrix<double, Eigen::Dynamic, 1> ValueType;
    typedef Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic> JacobianType;
    typedef Eigen::ColPivHouseholderQR<JacobianType> QRSolver;

    int inputs() const { return 2; }
    int values() const { return static_cast<int>(x_data.size()); }

    int operator()(const InputType& x, ValueType& fvec) const {
        double A = x(0);
        double alpha = x(1);
        for (int i = 0; i < values(); ++i)
            fvec(i) = y_data[i] - A * std::exp(-alpha * x_data[i]);
        return 0;
    }

    int df(const InputType& x, JacobianType& fjac) {
        double A = x(0);
        double alpha = x(1);
        int m = values();
        fjac.resize(m, inputs());
        for (int i = 0; i < m; ++i) {
            double e = std::exp(-alpha * x_data[i]);
            fjac(i, 0) = -e;
            fjac(i, 1) = A * x_data[i] * e;
        }
        return 0;
    }
};

// ─────────────────────────────────────────────────────────────────────
// Режим [1]: оригинальный (data.xlsx, 12 точек, м/с)
// ─────────────────────────────────────────────────────────────────────
void runOriginalLab() {
    std::cout << "\n=== ЛАБОРАТОРНАЯ РАБОТА: ОБРАБОТКА ДАННЫХ (Оригинальный режим) ===\n\n";
    constexpr std::size_t N = 12;
    const std::string filename = "data.xlsx";

    std::cout << "1. Чтение данных из " << filename << "...\n";
    Matrix data = ExcelEnter(filename, N);

    if (data.rowCount() != N) {
        throw std::runtime_error(
            "В файле " + filename + " найдено " + std::to_string(data.rowCount()) +
            " строк, а ожидается " + std::to_string(N) + ".");
    }

    auto* row_l = dynamic_cast<Row<au::Meters, N>*>(&data[0]);
    auto* row_t = dynamic_cast<Row<au::Seconds, N>*>(&data[1]);
    if (!row_l || !row_t)
        throw std::runtime_error("Ошибка: не удалось привести типы строк (должны быть 'meters' и 'seconds').");

    std::cout << "\n[Исходные данные]\n";
    data.print();

    std::cout << "\n2. Косвенные расчеты\n";
    std::cout << "Скорость v = l / t:\n";
    for (std::size_t i = 0; i < N; ++i) {
        double l_val = (*row_l)[i].value.in(au::Meters{});
        double l_err = (*row_l)[i].error.in(au::Meters{});
        double t_val = (*row_t)[i].value.in(au::Seconds{});
        double t_err = (*row_t)[i].error.in(au::Seconds{});
        double v = l_val / t_val;
        double dv = v * std::sqrt(std::pow(l_err / l_val, 2) + std::pow(t_err / t_val, 2));
        std::cout << "  Точка " << i+1 << ": v = " << v << " ± " << dv << " м/с\n";
    }

    std::cout << "\nПриращение пути (l[i] - l[i-1]):\n";
    for (std::size_t i = 1; i < N; ++i) {
        double l1 = (*row_l)[i].value.in(au::Meters{});
        double l0 = (*row_l)[i-1].value.in(au::Meters{});
        double e1 = (*row_l)[i].error.in(au::Meters{});
        double e0 = (*row_l)[i-1].error.in(au::Meters{});
        double dl = l1 - l0;
        double ddl = std::sqrt(e1*e1 + e0*e0);
        std::cout << "  l[" << i << "] - l[" << i-1 << "] = " << dl << " ± " << ddl << " м\n";
    }

    std::cout << "\n3. Линейный МНК (Зависимость l от t)\n";
    RawColumn xCol, yCol;
    xCol.name = "t"; xCol.unit = "s";
    yCol.name = "l"; yCol.unit = "m";
    xCol.values.resize(N); xCol.errors.resize(N);
    yCol.values.resize(N); yCol.errors.resize(N);
    for (std::size_t i = 0; i < N; ++i) {
        xCol.values[i] = (*row_t)[i].value.in(au::Seconds{});
        xCol.errors[i] = (*row_t)[i].error.in(au::Seconds{});
        yCol.values[i] = (*row_l)[i].value.in(au::Meters{});
        yCol.errors[i] = (*row_l)[i].error.in(au::Meters{});
    }
    std::cout << "\n--- Взвешенный МНК (с учетом погрешностей) ---\n";
    auto fit = fitColumns(xCol, yCol, true);
    writeReport(std::cout, fit);

    std::cout << "\n4. Нелинейный МНК (Аппроксимация экспонентой)\n";
    std::vector<double> xs(N), ys(N);
    for (std::size_t i = 0; i < N; ++i) {
        xs[i] = (*row_t)[i].value.in(au::Seconds{});
        ys[i] = (*row_l)[i].value.in(au::Meters{});
    }
    ExponentialFunctor functor(xs, ys);
    Eigen::LevenbergMarquardt<ExponentialFunctor> lm(functor);
    Eigen::VectorXd guess(2);
    guess << ys[0], 0.1;
    int info = lm.minimize(guess);
    std::cout << "A = " << guess(0) << "\n";
    std::cout << "alpha = " << guess(1) << "\n";
    std::cout << "Status: " << (info == 1 ? "Success" : "Failed (code " + std::to_string(info) + ")") << "\n";

    std::cout << "\n=== РАСЧЕТ ЗАВЕРШЕН ===\n";
}

// ─────────────────────────────────────────────────────────────────────
// Режим [2]: ввод с клавиатуры (авто-погрешности)
// ─────────────────────────────────────────────────────────────────────
static void runKeyboard() {
    std::cout << "\n=== ВВОД С КЛАВИАТУРЫ (авто-расчёт погрешностей) ===\n";
    std::cout << "  (? — меню, Ctrl+C — завершить)\n\n";
    RawTable t = readTableConsoleAuto(std::cin, std::cout);
    std::cout << "\n── Таблица ──\n";
    AutoLabIO::printTable(t, std::cout);
    if (t.cols.size() >= 2) {
        std::cout << "\n── МНК ──\n";
        AutoLabIO::fitAndPrintAuto(t.cols[0], t.cols[1]);
    }
    std::cout << "\n=== РАСЧЁТ ЗАВЕРШЁН ===\n";
}

// ─────────────────────────────────────────────────────────────────────
// Режим [3]: вставка CSV
// ─────────────────────────────────────────────────────────────────────
static void runCSV() {
    std::cout << "\n=== ВСТАВКА CSV ===\n";
    std::cout << "  Вставьте данные. Завершите: Ctrl+D (Linux/Mac) или Ctrl+Z+Enter (Windows).\n";
    std::cout << "  (Ctrl+C — завершить программу)\n";
    RawTable t = parseTableAuto(std::cin);
    std::cout << "\n── Таблица ──\n";
    AutoLabIO::printTable(t, std::cout);
    if (t.cols.size() >= 2) {
        std::cout << "\n── МНК ──\n";
        AutoLabIO::fitAndPrintAuto(t.cols[0], t.cols[1]);
    }
    std::cout << "\n=== РАСЧЁТ ЗАВЕРШЁН ===\n";
}

// ─────────────────────────────────────────────────────────────────────
// Режим [4]: загрузка из Excel (с защитой на каждом шаге)
// ─────────────────────────────────────────────────────────────────────
static void runExcel() {
    std::cout << "\n=== ЗАГРУЗКА ИЗ EXCEL ===\n";
    std::cout << "  (? — выход в меню)\n\n";

    std::string path = readLine("  Имя файла (например, data.xlsx): ");
    int n = readInt("  Количество строк (1..50): ", 1, 50);
    std::size_t N = static_cast<std::size_t>(n);

    std::cout << "\n  Чтение '" << path << "'...\n";
    Matrix m = ExcelEnter(path, N);

    if (m.rowCount() != N) {
        throw std::runtime_error(
            "В файле '" + path + "' найдено " + std::to_string(m.rowCount()) +
            " строк, а указано N=" + std::to_string(N) + ".");
    }

    std::cout << "\n  Укажи название и единицу для каждой строки:\n";
    RawTable t;
    for (std::size_t i = 0; i < m.rowCount(); ++i) {
        std::cout << "  Строка " << (i + 1) << " из " << m.rowCount() << ":\n";
        std::string name = readLine("    Название: ");
        std::string unit = readLine("    Единица (m/s/V/A/K/Hz/Ohm): ");

        RawColumn col;
        if (!AutoLabIO::extractRowDispatch<1, 50>(N, m[i], name, unit, col)) {
            throw std::runtime_error(
                "Не удалось привести строку '" + name +
                "' (N=" + std::to_string(N) + ", unit='" + unit + "').");
        }
        t.cols.push_back(std::move(col));
    }

    std::cout << "\n── Таблица ──\n";
    AutoLabIO::printTable(t, std::cout);
    if (t.cols.size() >= 2) {
        std::cout << "\n── МНК ──\n";
        AutoLabIO::fitAndPrintAuto(t.cols[0], t.cols[1]);
    }
    std::cout << "\n=== РАСЧЁТ ЗАВЕРШЁН ===\n";
}

// ─────────────────────────────────────────────────────────────────────
// Главное меню (плоское, с циклом)
// ─────────────────────────────────────────────────────────────────────
static void printMenu() {
    std::cout << "\n╔══════════════════════════════════════════════════════════╗\n";
    std::cout << "║       ЛАБОРАТОРНАЯ РАБОТА: ОБРАБОТКА ДАННЫХ (2026)       ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════╝\n\n";
    std::cout << "  [1] Оригинальный режим: data.xlsx (12 точек, м/с)\n";
    std::cout << "  [2] Ввод с клавиатуры (авто-расчёт погрешностей)\n";
    std::cout << "  [3] Вставка CSV из буфера обмена\n";
    std::cout << "  [4] Загрузка из любого Excel-файла\n";
    std::cout << "  [5] Выход\n\n";
}

int main() {
    while (true) {
        printMenu();
        int choice = 0;
        try {
            choice = readInt("> ", 1, 5);
        } catch (const GoToMenu&) {
            continue;
        } catch (const std::exception& e) {
            std::cerr << "\n  [✗] " << e.what() << "\n";
            continue;
        }

        try {
            switch (choice) {
                case 1: runOriginalLab(); break;
                case 2: runKeyboard();    break;
                case 3: runCSV();         break;
                case 4: runExcel();       break;
                case 5:
                    std::cout << "Завершение работы.\n";
                    return 0;
                default:
                    std::cerr << "  [!] Неверный выбор.\n";
                    continue;
            }
        } catch (const GoToMenu&) {
            std::cout << "\n  ← Возврат в главное меню.\n";
            continue;
        } catch (const InputAborted&) {
            std::cerr << "\n  [!] Ввод прерван пользователем.\n";
            continue;
        } catch (const std::exception& e) {
            std::cerr << "\n  [✗] Ошибка: " << e.what() << "\n";
            continue;
        }

        std::cout << "\nНажмите Enter для возврата в меню...";
        std::cin.get();
    }
    return 0;
}