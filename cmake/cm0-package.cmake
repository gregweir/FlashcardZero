# Adapted from the CardputerZero Template (MIT).
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
# SPDX-FileCopyrightText: 2026 Greg Weir
# SPDX-License-Identifier: MIT

include(GNUInstallDirs)
set(APP_DISPLAY_NAME "FlashcardZero")
set(APP_PACKAGE_DESCRIPTION "Offline spaced-repetition flashcards for Cardputer Zero")
set(APP_MAINTAINER "Greg Weir VA1GW <gweir@tartanleaf.com>")
configure_file(cmake/templates/app.desktop.in generated/package/flashcardzero.desktop @ONLY)

install(TARGETS flashcardzero RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/generated/package/flashcardzero.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/applications")
install(FILES packaging/flashcardzero.png DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/share/images")
install(FILES README.md LICENSE assets/fonts/DejaVu-LICENSE.txt
    assets/fonts/DroidSans-LICENSE.txt assets/fonts/DroidSans-NOTICE.txt
    "${lvgl_SOURCE_DIR}/LICENCE.txt" "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_PACKAGE_NAME flashcardzero)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${APP_PACKAGE_DESCRIPTION}")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${APP_MAINTAINER}")
set(CPACK_DEBIAN_PACKAGE_RELEASE 1)
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
set(CPACK_DEBIAN_PACKAGE_SECTION education)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.38), libstdc++6 (>= 13.2), libgcc-s1")
include(CPack)
