include(GNUInstallDirs)

if(APPLE)
    set(MACHINEVISION_PLUGIN_OUTPUT_DIR
        "$<TARGET_BUNDLE_DIR:appMachineVision>/Contents/PlugIns/MachineVision")
else()
    set(MACHINEVISION_PLUGIN_OUTPUT_DIR
        "$<TARGET_FILE_DIR:appMachineVision>/plugins")
endif()

install(TARGETS appMachineVision
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(APPLE)
    set(MACHINEVISION_PLUGIN_INSTALL_DIR
        "appMachineVision.app/Contents/PlugIns/MachineVision")
else()
    set(MACHINEVISION_PLUGIN_INSTALL_DIR
        "${CMAKE_INSTALL_BINDIR}/plugins")
endif()

function(machinevision_deploy_camera_plugin plugin_target manifest_file)
    if(NOT TARGET ${plugin_target})
        return()
    endif()

    get_filename_component(manifest_name "${manifest_file}" NAME)

    add_custom_command(TARGET appMachineVision POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${MACHINEVISION_PLUGIN_OUTPUT_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${plugin_target}>"
            "${MACHINEVISION_PLUGIN_OUTPUT_DIR}/$<TARGET_FILE_NAME:${plugin_target}>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${manifest_file}"
            "${MACHINEVISION_PLUGIN_OUTPUT_DIR}/${manifest_name}"
        COMMENT "Deploying ${plugin_target}"
    )

    if(NOT APPLE)
        install(TARGETS ${plugin_target}
            LIBRARY DESTINATION ${MACHINEVISION_PLUGIN_INSTALL_DIR}
            RUNTIME DESTINATION ${MACHINEVISION_PLUGIN_INSTALL_DIR}
        )
        install(FILES ${manifest_file}
            DESTINATION ${MACHINEVISION_PLUGIN_INSTALL_DIR}
        )
    endif()
endfunction()

machinevision_deploy_camera_plugin(
    hikCameraPlugin
    "${PROJECT_SOURCE_DIR}/plugins/hik_camera/hik_camera.plugin.json"
)
machinevision_deploy_camera_plugin(
    aravisCameraPlugin
    "${PROJECT_SOURCE_DIR}/plugins/aravis_camera/aravis_camera.plugin.json"
)
