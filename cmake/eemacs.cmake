# cmake/eemacs.cmake — the build rules every eemacs target shares, written once.

# The warning set eemacs code is held to (third-party headers come in as
# SYSTEM includes, so theirs never count).
function(eemacs_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wno-sign-conversion -Wshadow
            -Wno-missing-field-initializers)
    endif()
endfunction()

# An app runs init.el in elispp when EEMACS_ELISP is on: it links the bridge
# and the engine's objects, and gets EEMACS_HAVE_ELISP=1 to call install().
function(eemacs_link_elisp target)
    if(TARGET eemacs_elisp)
        target_link_libraries(${target} PRIVATE eemacs_elisp elispp::lisp)
        target_compile_definitions(${target} PRIVATE EEMACS_HAVE_ELISP=1)
    endif()
endfunction()

# A unit-test executable from one source, registered with CTest.
function(eemacs_test name source)
    cmake_parse_arguments(T "" "TIMEOUT" "LIBS" ${ARGN})
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ${T_LIBS})
    eemacs_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    if(T_TIMEOUT)
        set_tests_properties(${name} PROPERTIES TIMEOUT ${T_TIMEOUT})
    endif()
endfunction()
