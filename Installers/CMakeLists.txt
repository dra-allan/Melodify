# macOS installer (Packages project)
if (APPLE)
    add_custom_target(Melodify_Installer_Mac
        COMMAND ${CMAKE_COMMAND} -E echo "macOS installer: open Installers/Mac/Melodify.pkgproj in Packages.app to build .pkg"
        COMMENT "macOS installer project at Installers/Mac/Melodify.pkgproj"
    )
endif()
