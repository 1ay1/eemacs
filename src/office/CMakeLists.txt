# eemacs::office — the files of other programs (letters, books, workbooks,
# archives) as Markdown and tables, for both frontends. Standard library, and
# the inflate eemacs::pictures has; the system's libraries for archives and
# databases are opened when one is first needed, never linked.
file(GLOB EEMACS_OFFICE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(eemacs_office STATIC ${EEMACS_OFFICE_SOURCES})
add_library(eemacs::office ALIAS eemacs_office)
target_include_directories(eemacs_office PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(eemacs_office PRIVATE eemacs::pictures ${CMAKE_DL_LIBS})
eemacs_warnings(eemacs_office)

eemacs_test(eemacs-office-archive-tests ${PROJECT_SOURCE_DIR}/tests/core/office_archive_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-bytes-tests ${PROJECT_SOURCE_DIR}/tests/core/office_bytes_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-mail-tests ${PROJECT_SOURCE_DIR}/tests/core/office_mail_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-database-tests ${PROJECT_SOURCE_DIR}/tests/core/office_database_test.cpp LIBS eemacs::office ${CMAKE_DL_LIBS} TIMEOUT 60)
eemacs_test(eemacs-office-documents-tests ${PROJECT_SOURCE_DIR}/tests/core/office_documents_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-markup-tests ${PROJECT_SOURCE_DIR}/tests/core/office_markup_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-old-tests ${PROJECT_SOURCE_DIR}/tests/core/office_old_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-sheets-tests ${PROJECT_SOURCE_DIR}/tests/core/office_sheets_test.cpp LIBS eemacs::office TIMEOUT 60)
eemacs_test(eemacs-office-slides-books-tests ${PROJECT_SOURCE_DIR}/tests/core/office_slides_books_test.cpp LIBS eemacs::office TIMEOUT 60)
