# eemacs::media — films and songs, played by mpv's library in a process of its
# own, for both frontends. Standard library only; mpv's is opened when a file
# is first played, never linked.
file(GLOB EEMACS_MEDIA_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(eemacs_media STATIC ${EEMACS_MEDIA_SOURCES})
add_library(eemacs::media ALIAS eemacs_media)
target_include_directories(eemacs_media PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(eemacs_media PRIVATE ${CMAKE_DL_LIBS})
eemacs_warnings(eemacs_media)

eemacs_test(eemacs-media-tests ${PROJECT_SOURCE_DIR}/tests/core/media_test.cpp LIBS eemacs::media TIMEOUT 120)
eemacs_test(eemacs-media-desktop-tests ${PROJECT_SOURCE_DIR}/tests/core/media_desktop_test.cpp LIBS eemacs::media ${CMAKE_DL_LIBS} TIMEOUT 120)
target_include_directories(eemacs-media-desktop-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
