# eemacs terminal frontend, on maya.
#
#   eemacs::tui        widget library     include/eemacs/tui/  (src/ mirrors the widget tree)
#   eemacs-tui         the editor         app/main.cpp + app/demo/
#   eemacs-tui-snap    headless renderer  app/snap.cpp
#   eemacs-tui-tests   unit tests         tests/

file(GLOB_RECURSE EEMACS_TUI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(eemacs_tui STATIC ${EEMACS_TUI_SOURCES})
add_library(eemacs::tui ALIAS eemacs_tui)
target_include_directories(eemacs_tui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(eemacs_tui PUBLIC maya::app eemacs::core)
target_compile_options(eemacs_tui PUBLIC -fdiagnostics-color=never)
eemacs_warnings(eemacs_tui)

file(GLOB_RECURSE EEMACS_TUI_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/app/demo/*.cpp)
add_library(eemacs_tui_app STATIC ${EEMACS_TUI_APP_SOURCES})
target_include_directories(eemacs_tui_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(eemacs_tui_app PUBLIC eemacs::tui eemacs::core)
eemacs_warnings(eemacs_tui_app)

add_executable(eemacs-tui app/main.cpp)
target_link_libraries(eemacs-tui PRIVATE eemacs_tui_app)
eemacs_link_elisp(eemacs-tui)
add_executable(eemacs-tui-snap app/snap.cpp)
target_link_libraries(eemacs-tui-snap PRIVATE eemacs_tui_app)

eemacs_test(eemacs-tui-tests tests/tui_test.cpp LIBS eemacs_tui_app TIMEOUT 30)

# not a test: run by hand to see what typing and drawing cost on a big file
add_executable(eemacs-tui-bench tests/bench.cpp)
target_link_libraries(eemacs-tui-bench PRIVATE eemacs_tui_app)
