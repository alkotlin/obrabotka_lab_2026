cmake_minimum_required(VERSION 3.15)
project(MyProject LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # Для работы IntelliSense в VS Code
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

# 1. ПОДКЛЮЧАЕМ EIGEN (из external/eigen)
set(EIGEN_BUILD_TESTING OFF CACHE BOOL "Disable Eigen tests" FORCE)
set(EIGEN_BUILD_DOC OFF CACHE BOOL "Disable Eigen docs" FORCE)
add_subdirectory(external/eigen)

# 2. ПОДКЛЮЧАЕМ OPENXLSX (из external/OpenXLSX)
set(OPENXLSX_CREATE_DOCS   OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

add_subdirectory(external/OpenXLSX)

target_compile_options(OpenXLSX PRIVATE -include cstdint)

# 3. ПОДКЛЮЧАЕМ LEAST-SQUARES-CPP (из external/least-squares-cpp)
add_subdirectory(external/least-squares-cpp)
# 3.5. ПОДКЛЮЧАЕМ MATPLOT++ (использует gnuplot для отрисовки графиков)
include(FetchContent)

set(MATPLOTPLUSPLUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MATPLOTPLUSPLUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MATPLOTPLUSPLUS_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    matplotplusplus
    GIT_REPOSITORY https://github.com/alandefreitas/matplotplusplus.git
    GIT_TAG        v1.2.1
)
FetchContent_MakeAvailable(matplotplusplus)

# 4. ТВОЙ ИСПОЛНЯЕМЫЙ ФАЙЛ
add_executable(MyProject main.cpp Excel.cpp)

# Флаг для твоего проекта (тоже пригодится, чтобы Excel.cpp видел uint32_t)
target_compile_options(MyProject PRIVATE -Wno-deprecated-declarations)

# Явно указываем заголовочные файлы
target_include_directories(MyProject PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    external/OpenXLSX/include
)
# Линкуем все три библиотеки
target_link_libraries(MyProject PRIVATE
    OpenXLSX::OpenXLSX
    lsqcpp::lsqcpp
    Eigen3::Eigen
    Matplot++::matplot
)