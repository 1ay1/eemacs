# eemacs::elisp — elispp as the backend of everything (VISION.md): the engine
# (a Lisp thread owning all editor state; keys in, snapshots out) and the
# init.el runner on top of it.
#
# An OBJECT library, like elispp's own: elispp's modules self-register from
# static initialisers, so their objects must reach the executable directly
# (out of a static archive the linker would drop them). Link an app with
# eemacs_link_elisp(target); core and the widget tests never link it.
add_library(eemacs_elisp OBJECT engine.cpp remote_lisp.cpp js_parse.cpp css_scan.cpp css_match.cpp html_scan.cpp web_text.cpp web_lines.cpp js_compile.cpp js_runtime.cpp js_lib.cpp seq_fast.cpp drivers.cpp mirror.cpp init_runner.cpp gnu_batch.cpp)
target_include_directories(eemacs_elisp PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(eemacs_elisp PUBLIC eemacs::core PRIVATE elispp::lisp)
eemacs_warnings(eemacs_elisp)
# The Lisp is #embed-ded, a module an array, in the order lisp/modules.cmake
# gives: the table is written here, and drivers.cpp rebuilds when a module changes.
include(${PROJECT_SOURCE_DIR}/lisp/modules.cmake)
set(_arrays "")
set(_table "const Driver k_drivers[] = {\n")
set(_files "")
set(_n 0)
foreach(m IN LISTS EEMACS_LISP_MODULES)
    if(NOT EXISTS ${PROJECT_SOURCE_DIR}/lisp/${m})
        message(FATAL_ERROR "lisp/modules.cmake names ${m}, which is not in lisp/")
    endif()
    string(APPEND _arrays "static const char k_module_${_n}[] = {\n#embed \"${PROJECT_SOURCE_DIR}/lisp/${m}\"\n    , 0};\n")
    string(APPEND _table "    {\"${m}\", k_module_${_n}},\n")
    list(APPEND _files ${PROJECT_SOURCE_DIR}/lisp/${m})
    math(EXPR _n "${_n} + 1")
endforeach()
string(APPEND _table "};\n")
# The browser's engine (lisp/web) is embedded beside them and loaded only when a
# page is opened, in a process of its own: an editor that opens none never reads it.
set(_web_table "const Driver k_web_modules[] = {\n")
foreach(m IN LISTS EEMACS_WEB_MODULES)
    string(APPEND _arrays "static const char k_module_${_n}[] = {\n#embed \"${PROJECT_SOURCE_DIR}/lisp/${m}\"\n    , 0};\n")
    string(APPEND _web_table "    {\"${m}\", k_module_${_n}},\n")
    list(APPEND _files ${PROJECT_SOURCE_DIR}/lisp/${m})
    math(EXPR _n "${_n} + 1")
endforeach()
string(APPEND _table "${_web_table}};\n")
file(GLOB_RECURSE _on_disk RELATIVE ${PROJECT_SOURCE_DIR}/lisp CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/lisp/*.el)
foreach(f IN LISTS _on_disk)
    if(NOT f IN_LIST EEMACS_LISP_MODULES AND NOT f IN_LIST EEMACS_WEB_MODULES)
        message(FATAL_ERROR "lisp/${f} is not listed in lisp/modules.cmake: it would never be loaded")
    endif()
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/eemacs_drivers.inc CONTENT "${_arrays}${_table}" @ONLY)
target_include_directories(eemacs_elisp PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
set_source_files_properties(drivers.cpp PROPERTIES OBJECT_DEPENDS "${_files};${CMAKE_CURRENT_BINARY_DIR}/eemacs_drivers.inc")

eemacs_test(eemacs-elisp-tests ${PROJECT_SOURCE_DIR}/tests/elisp/elisp_test.cpp LIBS eemacs_elisp elispp::lisp TIMEOUT 60)
# its latency budgets are measured on a quiet machine: never alongside the GUI scenes
set_tests_properties(eemacs-elisp-tests PROPERTIES RUN_SERIAL TRUE)
target_include_directories(eemacs-elisp-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(eemacs-elisp-tests PRIVATE EEMACS_REMOTE_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/remote.el"
                           EEMACS_MARKDOWN_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/markdown.el"
                           EEMACS_PREVIEW_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/preview.el"
                           EEMACS_CONFLICTS_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/conflicts.el"
                           EEMACS_NEWCOMER_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/newcomer.el"
                           EEMACS_MOVE_SERVER="${PROJECT_SOURCE_DIR}/tests/elisp/move_lsp.py"
                           EEMACS_TAGS_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/tags_and_diffs.el"
                           EEMACS_LANGUAGES_TEST="${PROJECT_SOURCE_DIR}/tests/elisp/languages.el"
                           EEMACS_FAKE_SSH="${PROJECT_SOURCE_DIR}/tests/elisp/fake_ssh.sh")
target_compile_definitions(eemacs-elisp-tests PRIVATE EEMACS_SLOW_LSP="${PROJECT_SOURCE_DIR}/tests/elisp/slow_lsp.py"
                                                      EEMACS_COMPLETE_LSP="${PROJECT_SOURCE_DIR}/tests/elisp/complete_lsp.py"
                                                      EEMACS_CALM_LSP="${PROJECT_SOURCE_DIR}/tests/elisp/calm_lsp.py")
