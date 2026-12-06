cmake_minimum_required(VERSION 3.16)

project(MachineVision VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 QuickDialogs2 SerialBus SerialPort Sql Network WebSockets)

qt_standard_project_setup(REQUIRES 6.8)

include(cmake/IndustrialProtocols.cmake)
include(cmake/Modules.cmake)
include(cmake/HikCameraPlugin.cmake)
include(cmake/AravisCameraPlugin.cmake)
include(cmake/Application.cmake)
include(cmake/Deployment.cmake)
# 测试与设备模拟器源码不提交；对应目录/配置缺失时自动跳过，保证干净 clone 可构建
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeviceSimulator.cmake"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/device-simulator")
    include(cmake/DeviceSimulator.cmake)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Tests.cmake"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    include(cmake/Tests.cmake)
endif()
