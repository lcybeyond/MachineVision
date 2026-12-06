# The Hikrobot plugin always builds. When the MVS SDK is absent it loads in a
# diagnostic-only mode instead of failing the application build.
set(HIK_MVS_ROOT "$ENV{HIK_MVS_ROOT}" CACHE PATH
    "Root directory of the Hikrobot MVS SDK")

find_path(HIK_MVS_INCLUDE_DIR
    NAMES MvCameraControl.h
    HINTS
        ${HIK_MVS_ROOT}
        /Library/Frameworks/MvCameraControl.framework/Headers
        /usr/local/include
        /opt/homebrew/include
    PATH_SUFFIXES
        include Includes Headers
        Development/Includes Development/Includes/C
        MvCameraControl.framework/Headers
)

find_library(HIK_MVS_LIBRARY
    NAMES MvCameraControl MvCameraControlWrapper
    HINTS
        ${HIK_MVS_ROOT}
        /Library/Frameworks
        /usr/local/lib
        /opt/homebrew/lib
    PATH_SUFFIXES
        lib lib64 Libraries
        Development/Libraries/64
        Development/Libraries/arm64
        Development/Libraries/aarch64
        Development/Libraries/macOS
        Development/Libraries/macOS/arm64
        Development/Libraries/macOS/x86_64
        Development/Libraries/win64
        Development/Libraries/win64/x64
)

add_library(hikCameraPlugin MODULE
    plugins/hik_camera/HikCameraDevice.cpp
    plugins/hik_camera/HikCameraDevice.h
    plugins/hik_camera/HikCameraPlugin.cpp
    plugins/hik_camera/HikCameraPlugin.h
)

set_target_properties(hikCameraPlugin PROPERTIES
    AUTOMOC ON
    PREFIX ""
    OUTPUT_NAME "hikCameraPlugin"
)

target_include_directories(hikCameraPlugin PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/plugins/hik_camera
)

target_link_libraries(hikCameraPlugin
    PRIVATE Qt6::Core Qt6::Gui machineVisionPluginApi
)

if(HIK_MVS_INCLUDE_DIR AND HIK_MVS_LIBRARY)
    message(STATUS "Hikrobot MVS SDK enabled: ${HIK_MVS_LIBRARY}")
    target_compile_definitions(hikCameraPlugin PRIVATE MACHINEVISION_HAS_HIK_MVS_SDK=1)
    target_include_directories(hikCameraPlugin PRIVATE ${HIK_MVS_INCLUDE_DIR})
    target_link_libraries(hikCameraPlugin PRIVATE ${HIK_MVS_LIBRARY})
else()
    message(STATUS "Hikrobot MVS SDK not found; hikCameraPlugin will build in diagnostic mode")
endif()
