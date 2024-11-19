# Because Python doesn't like partially-splitted module, we have to copy the
# entire module to CMAKE_CURRENT_BINARY_DIR.
file(COPY libertine
     DESTINATION ${CMAKE_CURRENT_BINARY_DIR}
     FILES_MATCHING PATTERN "*.py")
configure_file(libertine/utils.py.in ${CMAKE_CURRENT_BINARY_DIR}/libertine/utils.py @ONLY)

find_package(Python3 REQUIRED)

install(DIRECTORY libertine
        DESTINATION ${Python3_SITELIB}
        FILES_MATCHING PATTERN "*.py")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libertine/utils.py
        DESTINATION ${Python3_SITELIB}/libertine/)
