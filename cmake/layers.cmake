# cmake -DROOT=<source dir> -P layers.cmake — who may name whom.
#
# eemacs -> mayag / maya -> jaal, strictly: jaal is the frameworks' runtime;
# eemacs names it nowhere, it uses mayag's and maya's names (mayag::Sub,
# maya::task_key, ...). A missing one is added there.
#
# Inside eemacs every header is under one include/, so nothing but this keeps
# the parts apart: core knows no other part, elisp knows core, the widget
# libraries know core, and a frontend never names the other.
file(GLOB_RECURSE sources
     ${ROOT}/src/*.[ch]pp ${ROOT}/include/*.[ch]pp ${ROOT}/tests/*.[ch]pp ${ROOT}/tests/*.inc)
set(bad "")
set(crossed "")
# part | its folders (under the source dir) | the parts it may not include
set(rules
    "core|src/core/,include/eemacs/core/|elisp,gui,tui"
    "elisp|src/elisp/,include/eemacs/elisp/|gui,tui"
    "gui widgets|src/gui/core/,src/gui/face/,src/gui/widgets/,include/eemacs/gui/|elisp,tui"
    "tui widgets|src/tui/core/,src/tui/face/,src/tui/widgets/,src/tui/input/,include/eemacs/tui/|elisp,gui"
    "gui|src/gui/app/|tui"
    "tui|src/tui/app/|gui")
foreach(f IN LISTS sources)
    file(STRINGS ${f} hits REGEX "jaal::|include *[<\"]jaal")
    foreach(h IN LISTS hits)
        string(APPEND bad "  ${f}: ${h}\n")
    endforeach()
    file(RELATIVE_PATH rel ${ROOT} ${f})
    foreach(rule IN LISTS rules)
        string(REGEX REPLACE "^([^|]*)\\|([^|]*)\\|(.*)$" "\\1" name "${rule}")
        string(REGEX REPLACE "^([^|]*)\\|([^|]*)\\|(.*)$" "\\2" folders "${rule}")
        string(REGEX REPLACE "^([^|]*)\\|([^|]*)\\|(.*)$" "\\3" denied "${rule}")
        string(REPLACE "," ";" folders "${folders}")
        string(REPLACE "," "|" denied "${denied}")
        set(mine FALSE)
        foreach(folder IN LISTS folders)
            string(FIND "${rel}" "${folder}" at)
            if(at EQUAL 0)
                set(mine TRUE)
            endif()
        endforeach()
        if(mine)
            file(STRINGS ${f} hits REGEX "include *[<\"]eemacs/(${denied})/")
            foreach(h IN LISTS hits)
                string(APPEND crossed "  ${rel} (${name}): ${h}\n")
            endforeach()
        endif()
    endforeach()
endforeach()
list(LENGTH sources n)
if(n EQUAL 0)
    message(FATAL_ERROR "no sources under ${ROOT}")
elseif(bad)
    message(FATAL_ERROR "jaal used directly (go through mayag or maya):\n${bad}")
elseif(crossed)
    message(FATAL_ERROR "a part of eemacs includes one it must not know:\n${crossed}")
endif()
message(STATUS "${n} files, none reaches past mayag / maya, each part keeps to its own")
