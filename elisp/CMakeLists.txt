# eemacs::elisp — elispp as the backend of everything (VISION.md): the engine
# (a Lisp thread owning all editor state; keys in, snapshots out) and the
# init.el runner on top of it.
#
# An OBJECT library, like elispp's own: elispp's modules self-register from
# static initialisers, so their objects must reach the executable directly
# (out of a static archive the linker would drop them). Link an app with
# eemacs_link_elisp(target); core and the widget tests never link it.
add_library(eemacs_elisp OBJECT src/engine.cpp src/mirror.cpp src/init_runner.cpp)
target_include_directories(eemacs_elisp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(eemacs_elisp PUBLIC eemacs::core PRIVATE elispp::lisp)
eemacs_warnings(eemacs_elisp)
# the drivers are #embed-ded: rebuild when they change
set_source_files_properties(src/engine.cpp PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-init.el;${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-frontend.el;${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-complete.el;${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-code.el;${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-keys.el")

eemacs_test(eemacs-elisp-tests tests/elisp_test.cpp LIBS eemacs_elisp elispp::lisp TIMEOUT 60)
# its latency budgets are measured on a quiet machine: never alongside the GUI scenes
set_tests_properties(eemacs-elisp-tests PROPERTIES RUN_SERIAL TRUE)
target_include_directories(eemacs-elisp-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
