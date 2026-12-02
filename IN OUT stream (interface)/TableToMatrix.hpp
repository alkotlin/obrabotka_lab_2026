#pragma once
// TableToMatrix.hpp: превращает RawTable (текст и числа) в типизированную Matrix с единицами Au.
// Заменяет длинный switch на 50 случаев из Excel.cpp: размер N и единица выбираются шаблонной рекурсией.
// Чтобы добавить единицу, допишите одну строку в withUnit.

#include <initializer_list>
#include <string>
#include <type_traits>

#include "Matrix.h"
#include "TableIO.hpp"

#ifndef TABLE_MAX_N
#define TABLE_MAX_N 50          // максимальное число точек в величине (как раньше в Excel.cpp)
#endif

namespace t2m {

template <typename U> struct Tag { using type = U; };                           // переносит тип единицы в лямбду
template <std::size_t N> using Size = std::integral_constant<std::size_t, N>;   // переносит число N в лямбду

template <std::size_t N, typename F>
bool withSize(std::size_t n, F&& f)         // перебирает N от TABLE_MAX_N до 1 и вызывает f(Size<N>) при совпадении
{
    if (n == N) { f(Size<N>{}); return true; }
    if constexpr (N > 1) return withSize<N - 1>(n, f);
    else return false;
}

template <typename U, typename F>
bool tryUnit(const std::string& u, std::initializer_list<const char*> names, F& f)  // совпало имя -> вызвать f(Tag<U>)
{
    for (const char* n : names) if (u == n) { f(Tag<U>{}); return true; }
    return false;
}

template <typename F>
bool withUnit(const std::string& u, F&& f)  // таблица единиц: английские и русские обозначения
{
    return tryUnit<au::Meters>   (u, {"m", "meters", "м"}, f)
        || tryUnit<au::Seconds>  (u, {"s", "seconds", "с"}, f)
        || tryUnit<au::Kelvins>  (u, {"K", "kelvins", "К"}, f)
        || tryUnit<au::Kilo<au::Grams>>(u, {"kg", "kilograms", "кг"}, f)
        || tryUnit<au::Amperes>  (u, {"A", "amperes", "А"}, f)
        || tryUnit<au::Newtons>  (u, {"N", "newtons", "Н"}, f)
        || tryUnit<au::Joules>   (u, {"J", "joules", "Дж"}, f)
        || tryUnit<au::Watts>    (u, {"W", "watts", "Вт"}, f)
        || tryUnit<au::Volts>    (u, {"V", "volts", "В"}, f)
        || tryUnit<au::Hertz>    (u, {"Hz", "hertz", "Гц"}, f)
        || tryUnit<au::Ohms>     (u, {"Ohm", "ohms", "Ом"}, f);
}

} // namespace t2m

inline bool isKnownUnit(const std::string& u)   // для проверки ввода: передавать как UnitCheck
{
    return t2m::withUnit(u, [](auto) {});
}

// Каждая величина таблицы -> одна Row<Unit, N> в Matrix (как делал ExcelEnter)
inline Matrix toMatrix(const RawTable& t)
{
    validateTable(t);                                                       // размеры и имена согласованы
    Matrix m;
    for (const auto& c : t.cols) {
        const bool unitOk = t2m::withUnit(c.unit, [&](auto tag) {           // подставляем тип единицы
            using U = typename decltype(tag)::type;
            const bool sizeOk = t2m::withSize<TABLE_MAX_N>(c.values.size(), [&](auto sz) {  // подставляем N
                constexpr std::size_t N = decltype(sz)::value;
                Row<U, N> row(c.name);
                for (std::size_t i = 0; i < N; ++i) {
                    row[i].value = au::QuantityMaker<U>{}(c.values[i]);     // число -> величина с единицей
                    row[i].error = au::QuantityMaker<U>{}(c.errors[i]);
                }
                m.add(std::move(row));
            });
            if (!sizeOk) throw InputError("у величины '" + c.name + "' " + std::to_string(c.values.size()) +
                                          " значений, поддерживается до " + std::to_string(TABLE_MAX_N));
        });
        if (!unitOk) throw InputError("неизвестная единица '" + c.unit + "' у величины '" + c.name + "'");
    }
    return m;
}
