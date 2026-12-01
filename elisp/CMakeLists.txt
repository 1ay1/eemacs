# eemacs::elisp — Emacs Lisp for the apps, on elispp: runs init.el at startup.
#
# An OBJECT library, like elispp's own: elispp's modules self-register from
# static initialisers, so their objects must reach the executable directly
# (out of a static archive the linker would drop them). Link an app with
# eemacs_link_elisp(target); tests and snapshots don't, and keep the scan.
add_library(eemacs_elisp OBJECT src/init_runner.cpp)
target_include_directories(eemacs_elisp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(eemacs_elisp PUBLIC eemacs::core PRIVATE elispp::lisp)
eemacs_warnings(eemacs_elisp)
# the driver is #embed-ded; rebuild when it changes even without a depfile entry
set_source_files_properties(src/init_runner.cpp PROPERTIES
    OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lisp/eemacs-init.el)

eemacs_test(eemacs-elisp-tests tests/elisp_test.cpp LIBS eemacs_elisp elispp::lisp TIMEOUT 60)
