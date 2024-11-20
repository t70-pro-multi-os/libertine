set(CMAKE_INSTALL_SYSCONFDIR "/etc")

configure_file(${DESKTOP_FILE}.in.in ${DESKTOP_FILE}.in)
add_custom_target(${DESKTOP_FILE} ALL
    COMMENT "Merging translations into ${DESKTOP_FILE}..."
    COMMAND ${GETTEXT_MSGFMT_EXECUTABLE}
            --desktop --template=${CMAKE_CURRENT_BINARY_DIR}/${DESKTOP_FILE}.in
            -o ${DESKTOP_FILE}
            -d ${CMAKE_SOURCE_DIR}/po
)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libertine-manager-app.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(FILES libertine.png libertine-lxc.conf
  DESTINATION ${CMAKE_INSTALL_DATADIR}/${CMAKE_PROJECT_NAME})
install(FILES libertine-lxc-sudo libertine-lxd-sudo
        DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/sudoers.d)

# libertined
install(FILES com.lomiri.libertine.Service.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
pkg_check_modules(SYSTEMD REQUIRED systemd)
pkg_get_variable(SYSTEMD_USER_DIR systemd systemduserunitdir)
install(FILES libertine.service
        DESTINATION ${SYSTEMD_USER_DIR}/)
