# eemacs core — the frontend-independent layer (commands, naming, search).
# Both tui/ and gui/ include it with add_subdirectory(../core); it depends
# on nothing but the standard library.
if(NOT TARGET eemacs_core)
    add_library(eemacs_core STATIC ${CMAKE_CURRENT_LIST_DIR}/src/commands.cpp ${CMAKE_CURRENT_LIST_DIR}/src/fuzzy.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/project.cpp ${CMAKE_CURRENT_LIST_DIR}/src/settings.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/setup.cpp ${CMAKE_CURRENT_LIST_DIR}/src/config.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/settings_store.cpp ${CMAKE_CURRENT_LIST_DIR}/src/tree_menu.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/hover.cpp ${CMAKE_CURRENT_LIST_DIR}/src/problems.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/palette.cpp ${CMAKE_CURRENT_LIST_DIR}/src/clipboard.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/tabs.cpp ${CMAKE_CURRENT_LIST_DIR}/src/changes.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/layout.cpp ${CMAKE_CURRENT_LIST_DIR}/src/undo.cpp ${CMAKE_CURRENT_LIST_DIR}/src/edit.cpp
                                   ${CMAKE_CURRENT_LIST_DIR}/src/quit.cpp)
    add_library(eemacs::core ALIAS eemacs_core)
    target_include_directories(eemacs_core PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
    target_compile_features(eemacs_core PUBLIC cxx_std_23)
    if(NOT MSVC)
        target_compile_options(eemacs_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wno-sign-conversion -Wshadow)
    endif()
    add_executable(eemacs-core-tests ${CMAKE_CURRENT_LIST_DIR}/tests/core_test.cpp)
    target_link_libraries(eemacs-core-tests PRIVATE eemacs::core)
endif()
