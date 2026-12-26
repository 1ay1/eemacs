# eemacs::core — what everything in eemacs IS, for both frontends: commands
# and their two names, keys, settings, edits, undo, problems, layouts.
# Standard library only: no UI, no engine.
file(GLOB EEMACS_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(eemacs_core STATIC ${EEMACS_CORE_SOURCES})
add_library(eemacs::core ALIAS eemacs_core)
target_include_directories(eemacs_core PUBLIC ${PROJECT_SOURCE_DIR}/include)
# the incremental lexer (mayag/editor/syntax.hpp) is standard-library-only C++:
# core uses that one header, not the rest of mayag
target_include_directories(eemacs_core SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/mayag/include)
# and the terminal colour schemes (maya/style/schemes.hpp, constant data in a
# header): scheme_themes.cpp makes a theme of each, for both frontends
target_include_directories(eemacs_core SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/maya/include
                                                      ${PROJECT_SOURCE_DIR}/third_party/jaal/include)
eemacs_warnings(eemacs_core)

eemacs_test(eemacs-core-tests ${PROJECT_SOURCE_DIR}/tests/core/core_test.cpp LIBS eemacs::core TIMEOUT 30)

# not a test: run by hand (the document on a 100k-line file)
add_executable(eemacs-core-bench ${PROJECT_SOURCE_DIR}/tests/core/bench.cpp)
target_link_libraries(eemacs-core-bench PRIVATE eemacs::core)
