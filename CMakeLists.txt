cmake_minimum_required(VERSION 3.21)
project(AutoService LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(BUILD_APP "Build the Qt Widgets application" ON)
option(ENABLE_COVERAGE "Instrument application code for coverage" OFF)
include(CTest)

if(ENABLE_COVERAGE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        if(MSVC)
            add_compile_options(/clang:-fprofile-instr-generate /clang:-fcoverage-mapping)
            execute_process(
                COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
                OUTPUT_VARIABLE CLANG_RESOURCE_DIR
                OUTPUT_STRIP_TRAILING_WHITESPACE
                COMMAND_ERROR_IS_FATAL ANY)
            if(CMAKE_SIZEOF_VOID_P EQUAL 4)
                set(CLANG_PROFILE_ARCH i386)
            elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64)$" OR CMAKE_GENERATOR_PLATFORM STREQUAL "ARM64")
                set(CLANG_PROFILE_ARCH aarch64)
            else()
                set(CLANG_PROFILE_ARCH x86_64)
            endif()
            file(TO_CMAKE_PATH "${CLANG_RESOURCE_DIR}" CLANG_RESOURCE_DIR)
            link_libraries("${CLANG_RESOURCE_DIR}/lib/windows/clang_rt.profile-${CLANG_PROFILE_ARCH}.lib")
        else()
            add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
            add_link_options(-fprofile-instr-generate)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        add_compile_options(--coverage -O0 -g)
        add_link_options(--coverage)
    else()
        message(FATAL_ERROR "ENABLE_COVERAGE requires Clang or GCC")
    endif()
endif()

add_library(service_core core/model.cpp)
target_include_directories(service_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")

if(BUILD_APP)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql)
    add_library(service_gui app/window.cpp app/forms.cpp app/sqlite_store.cpp)
    target_link_libraries(service_gui PUBLIC service_core Qt6::Widgets Qt6::Sql)
    target_include_directories(service_gui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/app")
    qt_add_executable(auto_service WIN32 app/main.cpp)
    target_link_libraries(auto_service PRIVATE service_gui)
endif()

if(BUILD_TESTING)
    find_package(GTest 1.15 CONFIG QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        if(MSVC)
            set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        endif()
        set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock")
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.15.2
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(googletest)
    endif()
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE service_core GTest::gtest_main)
    include(GoogleTest)
    gtest_add_tests(TARGET core_tests SOURCES tests/core_tests.cpp)

    if(BUILD_APP)
        add_executable(gui_tests tests/gui_tests.cpp)
        target_link_libraries(gui_tests PRIVATE service_gui GTest::gtest)
        set(gui_test_args -platform offscreen)
        if(TARGET Qt6::QOffscreenIntegrationPlugin)
            list(APPEND gui_test_args -platformpluginpath
                "$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>")
        endif()
        gtest_add_tests(TARGET gui_tests SOURCES tests/gui_tests.cpp
            EXTRA_ARGS ${gui_test_args} TEST_LIST gui_cases)
        set_tests_properties(${gui_cases} PROPERTIES TIMEOUT 20)
        if(TARGET Qt6::QSQLiteDriverPlugin)
            set_tests_properties(${gui_cases} PROPERTIES
                ENVIRONMENT "QT_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QSQLiteDriverPlugin>/..")
        endif()
    endif()
endif()

find_package(Doxygen QUIET)
if(Doxygen_FOUND)
    add_custom_target(documentation
        COMMAND "${DOXYGEN_EXECUTABLE}" Doxyfile
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Generating API documentation")
endif()
