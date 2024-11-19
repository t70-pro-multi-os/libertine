configure_file(libertine/utils.py.in ${CMAKE_CURRENT_SOURCE_DIR}/libertine/utils.py @ONLY)

find_package(Python3 REQUIRED)

install(DIRECTORY libertine
        DESTINATION ${Python3_SITELIB}
        FILES_MATCHING PATTERN "*.py")
