# eemacs window frontend, on mayag.
#
#   eemacs::gui        widget library     include/eemacs/gui/  (src/ mirrors the widget tree)
#   eemacs-gui         the editor         app/main.cpp + app/editor/  (namespace eemacs::app)
#   eemacs-gui-snap    headless frames    app/snap.cpp  (PNG + layout audit + a11y tree)
#   eemacs-gui-tests   unit tests         tests/

# mayag's shared PCH (upstream clang): its header parsed once, its inline
# code compiled once into an object linked once (into eemacs_gui).
set(EEMACS_MAYAG_PCH_DIR ${PROJECT_BINARY_DIR}/third_party/mayag/mayag_pch)
function(eemacs_gui_pch target)
    if(TARGET mayag_pch_gui)
        add_dependencies(${target} mayag_pch_gui_code)
        target_compile_options(${target} PRIVATE "SHELL:-include-pch $<TARGET_OBJECTS:mayag_pch_gui>")
    endif()
endfunction()

file(GLOB_RECURSE EEMACS_GUI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(eemacs_gui STATIC ${EEMACS_GUI_SOURCES})
add_library(eemacs::gui ALIAS eemacs_gui)
target_include_directories(eemacs_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(eemacs_gui PUBLIC mayag eemacs::core)
eemacs_warnings(eemacs_gui)
eemacs_gui_pch(eemacs_gui)
if(TARGET mayag_pch_gui)
    set(EEMACS_PCH_CODE ${EEMACS_MAYAG_PCH_DIR}/gui_code.o)
    set_source_files_properties(${EEMACS_PCH_CODE} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(eemacs_gui PRIVATE ${EEMACS_PCH_CODE})
endif()

file(GLOB_RECURSE EEMACS_GUI_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/app/editor/*.cpp)
add_library(eemacs_gui_app STATIC ${EEMACS_GUI_APP_SOURCES})
target_include_directories(eemacs_gui_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(eemacs_gui_app PUBLIC eemacs::gui eemacs::core)
eemacs_warnings(eemacs_gui_app)
eemacs_gui_pch(eemacs_gui_app)

add_executable(eemacs-gui app/main.cpp app/launch.cpp)
# the command people type, as `zed`: `eemacs`, which runs eemacs-tui with -nw
set_target_properties(eemacs-gui PROPERTIES OUTPUT_NAME eemacs)
add_executable(eemacs-gui-snap app/snap.cpp)
foreach(app IN ITEMS eemacs-gui eemacs-gui-snap)
    target_link_libraries(${app} PRIVATE eemacs_gui_app)
    eemacs_gui_pch(${app})
endforeach()
eemacs_link_elisp(eemacs-gui)
eemacs_link_elisp(eemacs-gui-snap)
# the real editor, end to end: the engine behind the window, Emacs Mode on and
# off by every path, splits, workspaces, chrome settings (skips without Emacs Lisp)
if(TARGET eemacs_elisp)
    add_test(NAME eemacs-gui-engine COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/engine-snap 1440 900 live-toggle --beginner)
    set_tests_properties(eemacs-gui-engine PROPERTIES TIMEOUT 90)
    # git in the window: change bars against HEAD (unsaved edits), the panel's status
    add_test(NAME eemacs-gui-git COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/git-snap 1440 900 live-git)
    set_tests_properties(eemacs-gui-git PROPERTIES TIMEOUT 90)
    # faces are Lisp's: load-theme (Emacs's and eemacs's deftheme files) and
    # set-face-attribute restyle the window, checked at the pixels
    add_test(NAME eemacs-gui-theme COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/theme-snap 1440 900 live-theme)
    set_tests_properties(eemacs-gui-theme PROPERTIES TIMEOUT 90)
    # packages' own faces (dired, propertize) reach the window
    add_test(NAME eemacs-gui-faces COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/faces-snap 1440 900 live-faces)
    set_tests_properties(eemacs-gui-faces PROPERTIES TIMEOUT 90)
    # Lisp's child frames (as posframe / corfu make them) float over the windows
    add_test(NAME eemacs-gui-childframe COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/childframe-snap 1440 900 live-childframe)
    set_tests_properties(eemacs-gui-childframe PROPERTIES TIMEOUT 90)
    # mouse-face / help-echo: hovering a dired file lights it and queues its help
    add_test(NAME eemacs-gui-hover COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/hover-snap 1440 900 live-hover)
    set_tests_properties(eemacs-gui-hover PROPERTIES TIMEOUT 90)
    # context-menu-mode: Emacs's right-click menu, drawn natively, items run in Lisp
    add_test(NAME eemacs-gui-menu COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/menu-snap 1440 900 live-menu)
    set_tests_properties(eemacs-gui-menu PROPERTIES TIMEOUT 90)
    # Settings › Packages: Customize groups, set through the page, saved to custom.el
    add_test(NAME eemacs-gui-custom COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/custom-snap 1440 900 live-custom)
    set_tests_properties(eemacs-gui-custom PROPERTIES TIMEOUT 90)
    # the user's completion UI wins: fido draws the minibuffer, the native list steps aside
    add_test(NAME eemacs-gui-yield COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/yield-snap 1440 900 live-yield)
    set_tests_properties(eemacs-gui-yield PROPERTIES TIMEOUT 90)
    # Lisp's margins and fringes: flymake's indicator, a diff-hl bar, a right-margin mark
    add_test(NAME eemacs-gui-margins COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/margins-snap 1440 900 live-margins)
    set_tests_properties(eemacs-gui-margins PROPERTIES TIMEOUT 90)
    # Lisp's images, drawn by mayag (no librsvg/cairo): svg.el, splash.svg, a
    # PNG by put-image; image-size answers; tall lines grow; exact red pixels
    add_test(NAME eemacs-gui-images COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/images-snap 1440 900 live-images)
    set_tests_properties(eemacs-gui-images PROPERTIES TIMEOUT 90)
    # the real magit (skips if not installed): status buffer faces, collapsed
    # sections hide whole lines and the headings after them keep their faces
    add_test(NAME eemacs-gui-magit COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/magit-snap 1440 900 live-magit)
    set_tests_properties(eemacs-gui-magit PROPERTIES TIMEOUT 90)
    # real vertico + marginalia and corfu (skips if not in $EEMACS_PACKAGES or
    # /tmp/eemacs-pkgs): full-width minibuffer rows, corfu's popup under point
    add_test(NAME eemacs-gui-packages COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/packages-snap 1440 900 live-packages)
    set_tests_properties(eemacs-gui-packages PROPERTIES TIMEOUT 60)
    # init.el's use-package :ensure installs after startup in a child process,
    # then its :config runs (needs GNU ELPA; skips offline)
    add_test(NAME eemacs-gui-install COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/install-snap 1440 900 live-install)
    set_tests_properties(eemacs-gui-install PROPERTIES TIMEOUT 90)
    # `eemacs-gui FILE` exactly as launched, on a real user's custom.el (theme,
    # relative numbers, tab-line, which-key...): the frame shows the file, every
    # part of the frame state computes, C++ fontifies without a regexp blow-up
    add_test(NAME eemacs-gui-startup COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/startup-snap 1440 900 startup
             --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/user-config ${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp
             --keys "C-<end>" --type "// typed" --expect main.cpp)
    # it holds a latency budget too: measured alone, as the engine's are
    set_tests_properties(eemacs-gui-startup PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    # quitting ends the engine AND the window (it used to stay up on a dead engine)
    add_test(NAME eemacs-gui-quit COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/quit-snap 1440 900 startup
             --beginner ${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp --quit "C-q")
    add_test(NAME eemacs-gui-quit-emacs COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/quit-emacs-snap 1440 900 startup
             --emacs ${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp --quit "C-x C-c")
    set_tests_properties(eemacs-gui-quit eemacs-gui-quit-emacs PROPERTIES TIMEOUT 60)
    # an Emacs user's GNU config (~/.emacs.d/init.el, early-init.el, elpa/)
    # loads when eemacs has no init.el of its own and the profile is Emacs
    add_test(NAME eemacs-gui-gnu-init COMMAND eemacs-gui-snap ${CMAKE_CURRENT_BINARY_DIR}/gnu-init-snap 1440 900 startup
             --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/emacs-user/eemacs
             --emacs-init ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/emacs-user/emacs.d/init.el
             --expect-eval "(and (equal eemacs-test-gnu-init '(t t)) user-init-file t)")
    set_tests_properties(eemacs-gui-gnu-init PROPERTIES TIMEOUT 60)
endif()

eemacs_test(eemacs-gui-tests tests/gui_test.cpp LIBS eemacs_gui_app TIMEOUT 60)
eemacs_gui_pch(eemacs-gui-tests)

eemacs_accept(gui)
if(TARGET eemacs-gui-accept)
    eemacs_gui_pch(eemacs-gui-accept)
endif()

# not a test: run by hand to see what typing and drawing cost on a big file
add_executable(eemacs-gui-bench tests/bench.cpp)
target_link_libraries(eemacs-gui-bench PRIVATE eemacs_gui_app)
eemacs_gui_pch(eemacs-gui-bench)
