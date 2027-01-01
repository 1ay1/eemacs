# eemacs terminal frontend, on maya.
#
#   eemacs::tui        widget library     include/eemacs/tui/  (core/ face/ input/ widgets/ here; widgets/ is the widget tree)
#   eemacs-tui         the editor         app/main.cpp + app/demo/
#   eemacs-tui-snap    headless renderer  app/snap.cpp
#   eemacs-tui-tests   unit tests         tests/tui/

file(GLOB_RECURSE EEMACS_TUI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp
     ${CMAKE_CURRENT_SOURCE_DIR}/face/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/widgets/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/input/*.cpp)
add_library(eemacs_tui STATIC ${EEMACS_TUI_SOURCES})
add_library(eemacs::tui ALIAS eemacs_tui)
target_include_directories(eemacs_tui PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(eemacs_tui PUBLIC maya::app eemacs::core eemacs::media PRIVATE eemacs::pictures)
target_compile_options(eemacs_tui PUBLIC -fdiagnostics-color=never)
eemacs_warnings(eemacs_tui)

file(GLOB_RECURSE EEMACS_TUI_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/app/demo/*.cpp
     ${CMAKE_CURRENT_SOURCE_DIR}/app/live/*.cpp)
add_library(eemacs_tui_app STATIC ${EEMACS_TUI_APP_SOURCES})
target_include_directories(eemacs_tui_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(eemacs_tui_app PUBLIC eemacs::tui eemacs::core)
eemacs_warnings(eemacs_tui_app)

add_executable(eemacs-tui app/main.cpp)
target_link_libraries(eemacs-tui PRIVATE eemacs_tui_app eemacs::office)
eemacs_link_elisp(eemacs-tui)
add_executable(eemacs-tui-snap app/snap.cpp)
target_link_libraries(eemacs-tui-snap PRIVATE eemacs_tui_app)
eemacs_link_elisp(eemacs-tui-snap)
# the real editor in the terminal frame, end to end (skips without Emacs Lisp)
if(TARGET eemacs_elisp)
    add_test(NAME eemacs-tui-startup COMMAND eemacs-tui-snap ${CMAKE_CURRENT_BINARY_DIR}/startup-snap 140 40 startup
             --config ${PROJECT_SOURCE_DIR}/tests/gui/data/user-config --keys "C-<end>" --type "// typed"
             --expect main.cpp ${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp)
    add_test(NAME eemacs-tui-gnu-init COMMAND eemacs-tui-snap ${CMAKE_CURRENT_BINARY_DIR}/gnu-init-snap 140 40 startup
             --config ${PROJECT_SOURCE_DIR}/tests/gui/data/emacs-user/eemacs
             --emacs-init ${PROJECT_SOURCE_DIR}/tests/gui/data/emacs-user/emacs.d/init.el
             --expect-eval "(and (equal eemacs-test-gnu-init '(t t)) user-init-file t)")
    set_tests_properties(eemacs-tui-startup eemacs-tui-gnu-init PROPERTIES TIMEOUT 90)
    # the shared real-package scenes (elisp/scenes.hpp), as eemacs-gui-packages / -magit
    add_test(NAME eemacs-tui-packages COMMAND eemacs-tui-snap ${CMAKE_CURRENT_BINARY_DIR}/packages-snap 140 40 live-packages)
    set_tests_properties(eemacs-tui-packages PROPERTIES TIMEOUT 60)
    add_test(NAME eemacs-tui-magit COMMAND eemacs-tui-snap ${CMAKE_CURRENT_BINARY_DIR}/magit-snap 140 40 live-magit)
    set_tests_properties(eemacs-tui-magit PROPERTIES TIMEOUT 90)
    # what only a terminal shows (tests/tui/terminal.py): silent when idle, the caret its own cursor, its title
    if(UNIX)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME eemacs-tui-terminal
                     COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/tui/terminal.py $<TARGET_FILE:eemacs-tui>)
            set_tests_properties(eemacs-tui-terminal PROPERTIES TIMEOUT 60)
        endif()
    endif()
endif()

eemacs_test(eemacs-tui-tests ${PROJECT_SOURCE_DIR}/tests/tui/tui_test.cpp LIBS eemacs_tui_app TIMEOUT 30)

eemacs_accept(tui)

# not a test: run by hand to see what typing and drawing cost on a big file
add_executable(eemacs-tui-bench ${PROJECT_SOURCE_DIR}/tests/tui/bench.cpp)
target_link_libraries(eemacs-tui-bench PRIVATE eemacs_tui_app)
