# SPDX-License-Identifier: GPL-3.0-only
#
#  CMakeLists.txt
#
#  Copyright (C) Emily <info@emy.sh>
#

cmake_minimum_required(VERSION 3.30)
project(brother-laser-pappl)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(LINK_STATIC_PAPPL "Link against the static version of PAPPL" OFF)
option(BUILD_TESTS "Build unit tests" OFF)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    option(LINK_EXPLICIT_LIBC++ "Link (forced) LLVM libc++" OFF)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(PAPPL REQUIRED pappl)
find_program(CLANG_TIDY_EXE NAMES clang-tidy)
find_program(CLANG_FORMAT_EXE NAMES clang-format)

if (LINK_EXPLICIT_LIBC++)
    if (LINK_STATIC_PAPPL)
        find_library(LIBC++ NAMES libc++.a libc++ c++ REQUIRED)
        find_library(LIBC++ABI NAMES libc++abi.a libc++abi c++abi REQUIRED)
    else()
        find_library(LIBC++ NAMES libc++.so libc++ REQUIRED)
        find_library(LIBC++ABI NAMES libc++abi.so libc++abi c++abi REQUIRED)
    endif()

    add_compile_options(-stdlib=libc++)
endif()

set(SOURCES
    src/main.cpp
)

set(CORE_MODULE_SOURCES
    src/common.cpp
    src/pjl.cpp
    src/printer_worker.cpp
)

set(MODULE_SOURCES
    src/pappl.cpp
    src/printer.cpp
)

set(TEST_SOURCES
    tests/common_test.cpp
    tests/pjl_test.cpp
    tests/printer_worker_test.cpp
)

add_library(brother-laser-core STATIC)

target_sources(brother-laser-core
    PUBLIC
        FILE_SET CXX_MODULES
        FILES
            ${CORE_MODULE_SOURCES}
)

add_executable(brother-laser-pappl ${SOURCES})

target_sources(brother-laser-pappl
    PRIVATE
        FILE_SET CXX_MODULES
        FILES
            ${MODULE_SOURCES}
)

target_link_libraries(brother-laser-pappl PRIVATE brother-laser-core)

if (BUILD_TESTS)
    enable_testing()

    find_package(GTest CONFIG QUIET)
    if (NOT GTest_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.17.0
        )
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
        set_target_properties(gtest gtest_main gmock gmock_main PROPERTIES CXX_CLANG_TIDY "")
    endif()

    add_executable(brother-laser-pappl-tests ${TEST_SOURCES})
    target_link_libraries(brother-laser-pappl-tests PRIVATE brother-laser-core GTest::gmock GTest::gtest_main)
    set_target_properties(brother-laser-pappl-tests PROPERTIES CXX_CLANG_TIDY "")

    include(GoogleTest)
    gtest_discover_tests(brother-laser-pappl-tests)
endif()

if (CLANG_FORMAT_EXE)
    add_custom_target(clang-format
        COMMAND ${CLANG_FORMAT_EXE} --dry-run --Werror ${SOURCES} ${CORE_MODULE_SOURCES} ${MODULE_SOURCES} ${TEST_SOURCES}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Checking clang-format on source files"
    )

    add_dependencies(brother-laser-pappl clang-format)

    if (TARGET brother-laser-pappl-tests)
        add_dependencies(brother-laser-pappl-tests clang-format)
    endif()
else()
    message(WARNING "clang-format not found, skipping format check")
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    if (NOT DEFINED CMAKE_CXX_CLANG_TIDY)
        if (CLANG_TIDY_EXE)
            set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE})
        else()
            message(WARNING "clang-tidy not found, skipping static analysis")
        endif()
    endif()

    message(STATUS "clang-tidy set to: ${CMAKE_CXX_CLANG_TIDY}")

    if (CMAKE_CXX_CLANG_TIDY)
        set_target_properties(brother-laser-core brother-laser-pappl PROPERTIES CXX_CLANG_TIDY "${CMAKE_CXX_CLANG_TIDY}")
    endif()

    set_source_files_properties(${SOURCES} ${CORE_MODULE_SOURCES} ${MODULE_SOURCES} PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/.clang-tidy")
else()
    message(WARNING "clang-tidy is only supported with Clang compiler, skipping static analysis")
endif()

foreach(target brother-laser-core brother-laser-pappl)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)

    if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(${target} PRIVATE -Wunsafe-buffer-usage -Wthread-safety)

        if (CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 23)
            target_compile_options(${target} PRIVATE -Wlifetime-safety-all)
        endif()
    endif()
endforeach()

if (LINK_STATIC_PAPPL)
    target_link_libraries(brother-laser-pappl PRIVATE ${PAPPL_STATIC_LIBRARIES})
    target_link_directories(brother-laser-pappl PRIVATE ${PAPPL_STATIC_LIBRARY_DIRS})
    target_include_directories(brother-laser-pappl PRIVATE ${PAPPL_STATIC_INCLUDE_DIRS})
else()
    target_link_libraries(brother-laser-pappl PRIVATE ${PAPPL_LIBRARIES})
    target_link_directories(brother-laser-pappl PRIVATE ${PAPPL_LIBRARY_DIRS})
    target_include_directories(brother-laser-pappl PRIVATE ${PAPPL_INCLUDE_DIRS})
endif()

if (LINK_EXPLICIT_LIBC++)
    target_link_libraries(brother-laser-core PUBLIC ${LIBC++} ${LIBC++ABI})
endif()

install(TARGETS brother-laser-pappl DESTINATION bin)