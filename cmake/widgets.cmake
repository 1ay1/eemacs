# cmake -DROOT=<source dir> -P widgets.cmake — everything drawn is a widget.
#
# A widget is a value type with `Node view(const Ctx&) const` (core/widget.hpp),
# in a folder of its own under widgets/ that holds its child widgets. What is
# on screen is built by widgets and by nothing else:
#
#   1. no function that returns a Node but a widget's `view` (a helper that
#      draws something is a widget that has no name yet);
#   2. the program (src/gui/app/) builds no nodes: it fills widgets in and
#      asks the frame for the view;
#   3. every header under widgets/ declares a widget (popup.hpp is the list of
#      them, props.hpp what the text area's parts share);
#   4. a widget's header and its code are in the same place under include/
#      and src/, named for their folder;
#   5. gui.hpp includes every one.
file(GLOB_RECURSE gui ${ROOT}/src/gui/core/*.[ch]pp ${ROOT}/src/gui/face/*.[ch]pp ${ROOT}/src/gui/widgets/*.[ch]pp
     ${ROOT}/include/eemacs/gui/*.hpp)
file(GLOB_RECURSE app ${ROOT}/src/gui/app/*.[ch]pp)
file(GLOB_RECURSE headers ${ROOT}/include/eemacs/gui/widgets/*.hpp)
file(GLOB_RECURSE codes ${ROOT}/src/gui/widgets/*.cpp)
set(bad "")

foreach(f IN LISTS gui)
    file(STRINGS ${f} hits REGEX "^[ \t]*(\\[\\[nodiscard\\]\\][ \t]*)?(static[ \t]+|inline[ \t]+)*(mayag::)?Node[ \t]+[A-Za-z_0-9:]+\\(")
    foreach(h IN LISTS hits)
        if(NOT h MATCHES "Node[ \t]+([A-Za-z_0-9]+::)*view\\(")
            string(APPEND bad "  a Node built outside a widget: ${f}: ${h}\n")
        endif()
    endforeach()
endforeach()

foreach(f IN LISTS app)
    file(STRINGS ${f} hits REGEX "\\.build\\(\\)|using namespace mayag::dsl|Node::make_")
    foreach(h IN LISTS hits)
        string(APPEND bad "  the program builds a node (make it a widget): ${f}: ${h}\n")
    endforeach()
endforeach()

foreach(f IN LISTS headers)
    get_filename_component(name ${f} NAME)
    if(name STREQUAL "popup.hpp" OR name STREQUAL "props.hpp")
        continue()
    endif()
    file(STRINGS ${f} hits REGEX "Node view\\(const Ctx")
    if(NOT hits)
        string(APPEND bad "  no widget in a widget header: ${f}\n")
    endif()
    get_filename_component(dir ${f} DIRECTORY)
    get_filename_component(folder ${dir} NAME)
    get_filename_component(stem ${f} NAME_WE)
    file(RELATIVE_PATH rel ${ROOT}/include/eemacs/gui ${dir})
    if(NOT EXISTS ${ROOT}/src/gui/${rel}/${stem}.cpp)
        string(APPEND bad "  a widget header without its code beside it in src/gui/${rel}/: ${f}\n")
    endif()
    if(NOT stem STREQUAL folder)
        string(APPEND bad "  a widget is named for its folder (${folder}/${folder}.hpp): ${f}\n")
    endif()
endforeach()

# 5. gui.hpp, the whole tree in one include, names every one of them
file(READ ${ROOT}/include/eemacs/gui/gui.hpp umbrella)
foreach(f IN LISTS headers)
    file(RELATIVE_PATH rel ${ROOT}/include ${f})
    string(FIND "${umbrella}" "<${rel}>" at)
    if(at EQUAL -1)
        string(APPEND bad "  not in include/eemacs/gui/gui.hpp: ${rel}\n")
    endif()
endforeach()

foreach(f IN LISTS codes)
    get_filename_component(dir ${f} DIRECTORY)
    get_filename_component(stem ${f} NAME_WE)
    file(RELATIVE_PATH rel ${ROOT}/src/gui ${dir})
    if(NOT EXISTS ${ROOT}/include/eemacs/gui/${rel}/${stem}.hpp)
        string(APPEND bad "  widget code without its header in include/eemacs/gui/${rel}/: ${f}\n")
    endif()
endforeach()

if(bad)
    message(FATAL_ERROR "Not everything drawn is a widget (docs/gui.md, \"Everything is a widget\"):\n${bad}")
endif()
list(LENGTH headers n)
message(STATUS "widgets: ${n} headers, every node built by a widget")
