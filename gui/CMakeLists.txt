cmake_minimum_required(VERSION 3.28)

# mayag's shared precompiled header needs upstream clang (it parses mayag.hpp
# once instead of ~60 s per TU under GCC). Pick clang before project().
if(NOT DEFINED CMAKE_CXX_COMPILER)
    find_program(EEMACS_CLANGXX clang++)
    if(EEMACS_CLANGXX)
        set(CMAKE_CXX_COMPILER ${EEMACS_CLANGXX})
    endif()
endif()

project(eemacs-gui
    VERSION     0.1.0
    DESCRIPTION "eemacs GPU UI, on mayag"
    LANGUAGES   CXX)

#   eemacs::gui        widget library     include/eemacs/gui/  (src/ mirrors the widget tree)
#   eemacs-gui         interactive demo   app/main.cpp + app/demo/
#   eemacs-gui-snap    headless frames    app/snap.cpp  (PNG + layout audit + a11y tree)
#   eemacs-gui-tests   unit tests         tests/

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ── mayag (view layer; also sets up ccache with PCH-safe sloppiness) ───────
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/third_party/mayag/CMakeLists.txt")
    message(FATAL_ERROR "gui/third_party/mayag missing: git submodule update --init --recursive")
endif()
set(MAYAG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MAYAG_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/mayag)

set(EEMACS_GUI_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion
                        -Wno-sign-conversion -Wno-missing-field-initializers)

# Use mayag's shared PCH when its toolchain allows (upstream clang): the
# header is parsed once, and its inline code is compiled once into an object
# that is linked once (into eemacs_gui).
set(EEMACS_MAYAG_PCH_DIR ${PROJECT_BINARY_DIR}/third_party/mayag/mayag_pch)
function(eemacs_gui_pch target)
    if(TARGET mayag_pch_gui)
        add_dependencies(${target} mayag_pch_gui_code)
        target_compile_options(${target} PRIVATE
            "SHELL:-include-pch $<TARGET_OBJECTS:mayag_pch_gui>")
    endif()
endfunction()

# ── library: one small TU per widget ───────────────────────────────────────
file(GLOB_RECURSE EEMACS_GUI_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.cpp)
add_library(eemacs_gui STATIC ${EEMACS_GUI_SOURCES})
add_library(eemacs::gui ALIAS eemacs_gui)
target_include_directories(eemacs_gui PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(eemacs_gui PUBLIC mayag)
target_compile_options(eemacs_gui PRIVATE ${EEMACS_GUI_WARNINGS})
eemacs_gui_pch(eemacs_gui)
if(TARGET mayag_pch_gui)
    set(EEMACS_PCH_CODE ${EEMACS_MAYAG_PCH_DIR}/gui_code.o)
    set_source_files_properties(${EEMACS_PCH_CODE} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(eemacs_gui PRIVATE ${EEMACS_PCH_CODE})
endif()

# ── demo model + apps ──────────────────────────────────────────────────────
file(GLOB_RECURSE EEMACS_GUI_DEMO_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/app/demo/*.cpp)
add_library(eemacs_gui_demo STATIC ${EEMACS_GUI_DEMO_SOURCES})
target_include_directories(eemacs_gui_demo PUBLIC ${PROJECT_SOURCE_DIR}/app)
add_subdirectory(${PROJECT_SOURCE_DIR}/../core ${CMAKE_BINARY_DIR}/core)
target_link_libraries(eemacs_gui_demo PUBLIC eemacs::gui eemacs::core)
target_compile_options(eemacs_gui_demo PRIVATE ${EEMACS_GUI_WARNINGS})
eemacs_gui_pch(eemacs_gui_demo)

foreach(app IN ITEMS eemacs-gui eemacs-gui-snap)
    if(app STREQUAL "eemacs-gui")
        add_executable(${app} app/main.cpp)
    else()
        add_executable(${app} app/snap.cpp)
    endif()
    target_link_libraries(${app} PRIVATE eemacs_gui_demo)
    eemacs_gui_pch(${app})
endforeach()

# ── tests ──────────────────────────────────────────────────────────────────
enable_testing()
add_executable(eemacs-gui-tests tests/gui_test.cpp)
target_link_libraries(eemacs-gui-tests PRIVATE eemacs_gui_demo)
eemacs_gui_pch(eemacs-gui-tests)
add_test(NAME gui COMMAND eemacs-gui-tests)
set_tests_properties(gui PROPERTIES TIMEOUT 60)
