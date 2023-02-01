configure_file(libertine-container-manager.in ${CMAKE_CURRENT_SOURCE_DIR}/libertine-container-manager @ONLY)
configure_file(libertine-shell.in ${CMAKE_CURRENT_SOURCE_DIR}/libertine-shell @ONLY)
configure_file(libertine-launch.in ${CMAKE_CURRENT_SOURCE_DIR}/libertine-launch @ONLY)
configure_file(libertined.in ${CMAKE_CURRENT_SOURCE_DIR}/libertined @ONLY)

install(PROGRAMS libertine-container-manager libertine-launch libertine-shell
                 libertine-lxc-setup libertine-lxd-setup libertined
        DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES libertine-launch.1 libertine-container-manager.1
              libertine-shell.1
        DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
        COMPONENT doc)
install(FILES completions/libertine-container-manager completions/libertine-shell
        DESTINATION ${DESTDIR}/usr/share/bash-completion/completions/)
