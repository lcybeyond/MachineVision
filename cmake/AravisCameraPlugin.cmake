# Aravis is optional at build time. Homebrew and most Linux distributions ship
# a working aravis-0.8 pkg-config file, so no manual SDK path is required.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(ARAVIS QUIET IMPORTED_TARGET aravis-0.8)
endif()

if(ARAVIS_FOUND)
    add_library(aravisCameraPlugin MODULE
        plugins/aravis_camera/AravisCameraDevice.cpp
        plugins/aravis_camera/AravisCameraDevice.h
        plugins/aravis_camera/AravisCameraPlugin.cpp
        plugins/aravis_camera/AravisCameraPlugin.h
    )

    set_target_properties(aravisCameraPlugin PROPERTIES
        AUTOMOC ON
        PREFIX ""
        OUTPUT_NAME "aravisCameraPlugin"
    )

    target_include_directories(aravisCameraPlugin PRIVATE
        ${PROJECT_SOURCE_DIR}/src
        ${PROJECT_SOURCE_DIR}/plugins/aravis_camera
    )

    target_link_libraries(aravisCameraPlugin
        PRIVATE Qt6::Core Qt6::Gui machineVisionPluginApi PkgConfig::ARAVIS
    )

    message(STATUS "Aravis SDK enabled: ${ARAVIS_VERSION}")
else()
    message(STATUS "Aravis SDK not found via pkg-config; aravisCameraPlugin will be skipped")
endif()
