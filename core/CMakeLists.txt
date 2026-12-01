# eemacs::core — what everything in eemacs IS, for both frontends: commands
# and their two names, keys, settings, edits, undo, problems, layouts.
# Standard library only: no UI, no engine.
file(GLOB EEMACS_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(eemacs_core STATIC ${EEMACS_CORE_SOURCES})
add_library(eemacs::core ALIAS eemacs_core)
target_include_directories(eemacs_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
eemacs_warnings(eemacs_core)

eemacs_test(eemacs-core-tests tests/core_test.cpp LIBS eemacs::core TIMEOUT 30)
