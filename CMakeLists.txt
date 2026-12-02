cmake_minimum_required(VERSION 3.16)
project(bms_core_cpp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# --------------------------------------------------------------------
# GoogleTest: instalação local se existir, senão baixa via FetchContent.
# Para usar uma cópia local: cmake -S . -B build -DGTEST_PREFIX=/caminho
# --------------------------------------------------------------------
set(GTEST_PREFIX "" CACHE PATH "Prefixo de instalação local do GoogleTest")
if(GTEST_PREFIX)
    list(APPEND CMAKE_PREFIX_PATH "${GTEST_PREFIX}")
endif()

find_package(GTest QUIET)
if(NOT GTest_FOUND)
    message(STATUS "GoogleTest não encontrado no sistema; usando FetchContent")
    include(FetchContent)
    FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    if(NOT TARGET GTest::gtest_main)
        add_library(GTest::gtest_main ALIAS gtest_main)
    endif()
endif()

# --------------------------------------------------------------------
# bms_core: lógica independente de plataforma (sem <fstream>/<iostream>)
# --------------------------------------------------------------------
set(CORE_SOURCES
        src/CoreController.cpp
        src/States.cpp
        src/SafetyMonitor.cpp
        src/AnomalyInjector.cpp
        src/ProfileEstimateModel.cpp
)

add_library(bms_core STATIC ${CORE_SOURCES})
target_include_directories(bms_core PUBLIC include)

# Flags de tempo real só no core e PRIVATE, para o GoogleTest não herdá-las
if(NOT MSVC)
    target_compile_options(bms_core PRIVATE -fno-exceptions -fno-rtti)
endif()

# --------------------------------------------------------------------
# bms_platform_desktop: CSV, CLI, arquivos, relógio
# --------------------------------------------------------------------
set(PLATFORM_SOURCES
        platform_desktop/src/CsvDataSource.cpp
        platform_desktop/src/FileEventWriter.cpp
)

add_library(bms_platform_desktop STATIC ${PLATFORM_SOURCES})
target_include_directories(bms_platform_desktop PUBLIC platform_desktop/include)
target_link_libraries(bms_platform_desktop PUBLIC bms_core)

# --------------------------------------------------------------------
# Executável e testes
# --------------------------------------------------------------------
add_executable(bms_app platform_desktop/src/main.cpp)
target_link_libraries(bms_app PRIVATE bms_core bms_platform_desktop)

# Req. 8: contador de new e medição de tempo do tick() (compile em Release)
add_executable(bms_bench platform_desktop/src/bench_tick.cpp)
target_link_libraries(bms_bench PRIVATE bms_core)
add_test(NAME rt_zero_alloc COMMAND bms_bench 100000)

add_subdirectory(test_bms)