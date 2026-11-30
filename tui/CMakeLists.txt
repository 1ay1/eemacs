cmake_minimum_required(VERSION 3.28)
project(eemacs-tui
    VERSION     0.1.0
    DESCRIPTION "eemacs terminal UI, on maya"
    LANGUAGES   CXX)

#   eemacs::tui        widget library     include/eemacs/tui/  (src/ mirrors the widget tree)
#   eemacs-tui         interactive demo   app/main.cpp + app/demo/
#   eemacs-tui-snap    headless renderer  app/snap.cpp
#   eemacs-tui-tests   unit tests         tests/

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_program(EEMACS_CCACHE ccache)
if(EEMACS_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${EEMACS_CCACHE})
endif()

# ── maya (view layer) ──────────────────────────────────────────────────────
set(EEMACS_MAYA_DIR ${PROJECT_SOURCE_DIR}/third_party/maya)
if(NOT EXISTS "${EEMACS_MAYA_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "tui/third_party/maya missing: git submodule update --init --recursive")
endif()
set(MAYA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MAYA_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(MAYA_BUILD_FUZZERS  OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/maya)

# ── library: one small TU per widget ───────────────────────────────────────
file(GLOB_RECURSE EEMACS_TUI_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.cpp)
add_library(eemacs_tui STATIC ${EEMACS_TUI_SOURCES})
add_library(eemacs::tui ALIAS eemacs_tui)
target_include_directories(eemacs_tui PUBLIC ${PROJECT_SOURCE_DIR}/include)
# maya/jaal are third-party: their headers must not trip our warning set.
target_include_directories(eemacs_tui SYSTEM PUBLIC
    ${EEMACS_MAYA_DIR}/include
    ${EEMACS_MAYA_DIR}/third_party/jaal/include)
target_link_libraries(eemacs_tui PUBLIC maya::app)
target_compile_options(eemacs_tui PUBLIC -fdiagnostics-color=never)
target_compile_options(eemacs_tui PRIVATE -Wall -Wextra -Wpedantic -Wconversion
                                          -Wno-sign-conversion -Wshadow
                                          -Wno-missing-field-initializers)

# ── demo model + apps ──────────────────────────────────────────────────────
file(GLOB_RECURSE EEMACS_TUI_DEMO_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/app/demo/*.cpp)
add_library(eemacs_tui_demo STATIC ${EEMACS_TUI_DEMO_SOURCES})
target_include_directories(eemacs_tui_demo PUBLIC ${PROJECT_SOURCE_DIR}/app)
add_subdirectory(${PROJECT_SOURCE_DIR}/../core ${CMAKE_BINARY_DIR}/core)
target_link_libraries(eemacs_tui_demo PUBLIC eemacs::tui eemacs::core)

add_executable(eemacs-tui app/main.cpp)
target_link_libraries(eemacs-tui PRIVATE eemacs_tui_demo)

add_executable(eemacs-tui-snap app/snap.cpp)
target_link_libraries(eemacs-tui-snap PRIVATE eemacs_tui_demo)

# ── tests ──────────────────────────────────────────────────────────────────
enable_testing()
add_executable(eemacs-tui-tests tests/tui_test.cpp)
target_link_libraries(eemacs-tui-tests PRIVATE eemacs::tui eemacs_tui_demo)
add_test(NAME tui COMMAND eemacs-tui-tests)
set_tests_properties(tui PROPERTIES TIMEOUT 30)
