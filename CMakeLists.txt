cmake_minimum_required(VERSION 3.15)
project(MyProject LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Eigen
set(EIGEN_BUILD_TESTING OFF CACHE BOOL "Disable Eigen tests" FORCE)
set(EIGEN_BUILD_DOC OFF CACHE BOOL "Disable Eigen docs" FORCE)
add_subdirectory(external/eigen)

# OpenXLSX
set(OPENXLSX_CREATE_DOCS   OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
set(OPENXLSX_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/OpenXLSX)
target_compile_options(OpenXLSX PRIVATE -include cstdint)

# Executable
add_executable(MyProject main.cpp Excel.cpp)
target_include_directories(MyProject PRIVATE external/OpenXLSX/include)

# Link only OpenXLSX and Eigen
target_link_libraries(MyProject PRIVATE OpenXLSX::OpenXLSX Eigen3::Eigen)
target_link_options(MyProject PRIVATE -static -static-libgcc -static-libstdc++)