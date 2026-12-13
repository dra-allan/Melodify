# macOS installer
if (APPLE)
    add_custom_target(Melodify_Installer_Mac
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/build_macos_installer.sh"
                -b "${CMAKE_BINARY_DIR}"
                -v "${PROJECT_VERSION}"
        COMMENT "Building Melodify-${PROJECT_VERSION}.pkg (Standalone + AU + VST3)"
        VERBATIM
    )
endif()
