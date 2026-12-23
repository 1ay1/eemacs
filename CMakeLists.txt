cmake_minimum_required(VERSION 3.28)

# eemacs — one editor, two faces. One build:
#
#   third_party/jaal     the runtime (loop, timers, tasks), shared by maya and mayag
#   third_party/maya     the terminal view layer
#   third_party/mayag    the GPU view layer
#   third_party/elispp   the Emacs Lisp engine
#   core/                eemacs::core — what everything is (commands, settings, edits); no UI
#   elisp/               eemacs::elisp — runs init.el in elispp (linked by the apps only)
#   tui/                 eemacs::tui widgets and the terminal frontend    → bin/eemacs-tui
#   gui/                 eemacs::gui widgets and the window frontend      → bin/eemacs-gui
#
#   cmake -S . -B build -G Ninja && ninja -C build && ctest --test-dir build

# One compiler for the whole tree. mayag's shared precompiled header wants
# upstream clang; pick it before project() unless the caller chose.
if(NOT DEFINED CMAKE_CXX_COMPILER)
    find_program(EEMACS_CLANGXX NAMES clang++ PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin NO_DEFAULT_PATH)
    if(NOT EEMACS_CLANGXX)
        find_program(EEMACS_CLANGXX clang++)
    endif()
    if(EEMACS_CLANGXX)
        set(CMAKE_CXX_COMPILER ${EEMACS_CLANGXX})
    endif()
endif()

project(eemacs
    VERSION     0.1.0
    DESCRIPTION "A modern face for Emacs, in type-driven C++26"
    LANGUAGES   CXX)

option(EEMACS_TUI   "Build the terminal frontend" ON)
option(EEMACS_GUI   "Build the window frontend"   ON)
option(EEMACS_ELISP "Run Emacs Lisp with elispp"  ON)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
# Homebrew / MacPorts keep gmp, nettle and friends outside the default paths.
if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH /opt/homebrew /usr/local /opt/local)
endif()

find_program(EEMACS_CCACHE ccache)
if(EEMACS_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${EEMACS_CCACHE})
endif()

include(cmake/eemacs.cmake)
enable_testing()

# ── third party: each added once ───────────────────────────────────────────
foreach(dep IN ITEMS jaal maya mayag elispp)
    if(NOT EXISTS ${PROJECT_SOURCE_DIR}/third_party/${dep}/CMakeLists.txt)
        message(FATAL_ERROR "third_party/${dep} is missing: git submodule update --init third_party/${dep}")
    endif()
endforeach()

set(JAAL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/jaal EXCLUDE_FROM_ALL SYSTEM)
# maya and mayag build on the same jaal, not their own copies
set(MAYA_JAAL_DIR  ${PROJECT_SOURCE_DIR}/third_party/jaal CACHE PATH "" FORCE)
set(MAYAG_JAAL_DIR ${PROJECT_SOURCE_DIR}/third_party/jaal CACHE PATH "" FORCE)

if(EEMACS_TUI)
    set(MAYA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(MAYA_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(MAYA_BUILD_FUZZERS  OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/maya EXCLUDE_FROM_ALL SYSTEM)
endif()
if(EEMACS_GUI)
    set(MAYAG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(MAYAG_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/mayag EXCLUDE_FROM_ALL SYSTEM)
endif()
if(EEMACS_ELISP)
    set(ELISPP_BUILD_CLI OFF CACHE BOOL "" FORCE)
    set(ELISPP_LTO       OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/elispp EXCLUDE_FROM_ALL SYSTEM)
endif()

# ── eemacs ─────────────────────────────────────────────────────────────────
add_subdirectory(core)
if(EEMACS_ELISP)
    add_subdirectory(elisp)
endif()
if(EEMACS_TUI)
    add_subdirectory(tui)
endif()
if(EEMACS_GUI)
    add_subdirectory(gui)
endif()

# ── check: `ninja -C build check` builds everything and runs every test ──────────────────
# (`accept`: only the acceptance harness, elisp/include/eemacs/elisp/acceptance.hpp)
include(ProcessorCount)
ProcessorCount(EEMACS_JOBS)
add_custom_target(check COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure -j ${EEMACS_JOBS} USES_TERMINAL)
add_custom_target(accept COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure -j ${EEMACS_JOBS} -L accept USES_TERMINAL)
foreach(t IN ITEMS eemacs-core-tests eemacs-elisp-tests eemacs-tui-tests eemacs-tui-snap eemacs-gui-tests eemacs-gui-snap
                   eemacs-tui eemacs-gui eemacs-tui-accept eemacs-gui-accept)
    if(TARGET ${t})
        add_dependencies(check ${t})
        if(t MATCHES "accept$")
            add_dependencies(accept ${t})
        endif()
    endif()
endforeach()

# ── install: `cmake --install build --prefix ~/.local` ─────────────────────────────────
# One command, `eemacs`, as Zed has `zed`; eemacs-tui beside it for -nw; the
# app in the desktop's launcher.
include(GNUInstallDirs)
if(TARGET eemacs-tui)
    install(TARGETS eemacs-tui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(TARGET eemacs-gui)
    install(TARGETS eemacs-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/eemacs.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()
