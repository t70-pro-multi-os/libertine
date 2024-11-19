configure_file(libertine-container-manager.in ${CMAKE_CURRENT_BINARY_DIR}/libertine-container-manager @ONLY)
configure_file(libertine-shell.in ${CMAKE_CURRENT_BINARY_DIR}/libertine-shell @ONLY)
configure_file(libertine-launch.in ${CMAKE_CURRENT_BINARY_DIR}/libertine-launch @ONLY)
configure_file(libertined.in ${CMAKE_CURRENT_BINARY_DIR}/libertined @ONLY)

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/libertine-container-manager
                 ${CMAKE_CURRENT_BINARY_DIR}/libertine-launch
                 ${CMAKE_CURRENT_BINARY_DIR}/libertine-shell
                 ${CMAKE_CURRENT_SOURCE_DIR}/libertine-lxc-setup
                 ${CMAKE_CURRENT_SOURCE_DIR}/libertine-lxd-setup
                 ${CMAKE_CURRENT_BINARY_DIR}/libertined
        DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES libertine-launch.1 libertine-container-manager.1
              libertine-shell.1
        DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
        COMPONENT doc)
install(FILES completions/libertine-container-manager completions/libertine-shell
        DESTINATION ${DESTDIR}/usr/share/bash-completion/completions/)
