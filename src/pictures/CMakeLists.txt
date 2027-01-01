# eemacs::pictures — picture files as pixels, for both frontends. Standard
# library only, and two of mayag's headers that need nothing else of it (SVG,
# and what that includes); the system's picture libraries are opened when one
# is first needed, never linked.
file(GLOB EEMACS_PICTURES_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(eemacs_pictures STATIC ${EEMACS_PICTURES_SOURCES})
add_library(eemacs::pictures ALIAS eemacs_pictures)
target_include_directories(eemacs_pictures PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_include_directories(eemacs_pictures SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/mayag/include
                                                          ${PROJECT_SOURCE_DIR}/third_party/jaal/include)
target_link_libraries(eemacs_pictures PRIVATE ${CMAKE_DL_LIBS})
eemacs_warnings(eemacs_pictures)

eemacs_test(eemacs-pictures-tests ${PROJECT_SOURCE_DIR}/tests/core/pictures_test.cpp LIBS eemacs::pictures TIMEOUT 120)
target_compile_definitions(eemacs-pictures-tests PRIVATE EEMACS_TEST_DATA="${PROJECT_SOURCE_DIR}/tests/core/data")

# not a test: run by hand (what a photograph costs)
add_executable(eemacs-pictures-bench ${PROJECT_SOURCE_DIR}/tests/core/pictures_bench.cpp)
target_link_libraries(eemacs-pictures-bench PRIVATE eemacs::pictures)
