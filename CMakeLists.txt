cmake_minimum_required(VERSION 3.28)
project(eemacs
    VERSION     0.1.0
    DESCRIPTION "A modern, type-driven Emacs — TUI first"
    LANGUAGES   CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_program(EEMACS_CCACHE ccache)
if(EEMACS_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${EEMACS_CCACHE})
endif()

# ── maya (view layer) ──────────────────────────────────────────────────────
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/third_party/maya/CMakeLists.txt")
    message(FATAL_ERROR "third_party/maya missing: git submodule update --init --recursive")
endif()
set(MAYA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MAYA_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(MAYA_BUILD_FUZZERS  OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/maya)

# ── eemacs::ui — every widget is its own small TU; src/ui mirrors the widget tree
file(GLOB_RECURSE EEMACS_UI_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/ui/*.cpp)
add_library(eemacs_ui STATIC ${EEMACS_UI_SOURCES})
add_library(eemacs::ui ALIAS eemacs_ui)
target_include_directories(eemacs_ui PUBLIC ${PROJECT_SOURCE_DIR}/include)
# maya/jaal are third-party: their headers must not trip our warning set.
target_include_directories(eemacs_ui SYSTEM PUBLIC
    ${PROJECT_SOURCE_DIR}/third_party/maya/include
    ${PROJECT_SOURCE_DIR}/third_party/maya/third_party/jaal/include)
target_link_libraries(eemacs_ui PUBLIC maya::app)
target_compile_options(eemacs_ui PUBLIC -fdiagnostics-color=never)
target_compile_options(eemacs_ui PRIVATE -Wall -Wextra -Wpedantic -Wconversion
                                         -Wno-sign-conversion -Wshadow
                                         -Wno-missing-field-initializers)
set_target_properties(eemacs_ui PROPERTIES CXX_SCAN_FOR_MODULES OFF)

# ── apps ─────────────────────────────────────────────────────────────────────────
# The demo model (sample buffers + a reducer driving every widget) is shared:
#   eemacs      : the composed frame, interactive (mouse + keys)
#   eemacs-snap : renders the frame to stdout at a given size (no TTY; review/CI)
file(GLOB_RECURSE EEMACS_DEMO_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/app/demo/*.cpp)
if(EEMACS_DEMO_SOURCES)
    add_library(eemacs_demo STATIC ${EEMACS_DEMO_SOURCES})
    target_include_directories(eemacs_demo PUBLIC ${PROJECT_SOURCE_DIR}/app)
    target_link_libraries(eemacs_demo PUBLIC eemacs::ui)
    foreach(app IN ITEMS eemacs eemacs-snap)
        string(REPLACE "eemacs-" "" stem ${app})
        if(app STREQUAL "eemacs")
            set(stem main)
        endif()
        add_executable(${app} app/${stem}.cpp)
        target_link_libraries(${app} PRIVATE eemacs_demo)
    endforeach()
endif()

# ── tests ─────────────────────────────────────────────────────────────────────────
enable_testing()
add_executable(eemacs-tests tests/ui_test.cpp)
target_link_libraries(eemacs-tests PRIVATE eemacs::ui)
add_test(NAME ui COMMAND eemacs-tests)
set_tests_properties(ui PROPERTIES TIMEOUT 30)
