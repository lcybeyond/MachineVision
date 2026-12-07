add_library(machineVisionPluginApi INTERFACE)
target_include_directories(machineVisionPluginApi INTERFACE
    ${PROJECT_SOURCE_DIR}/src
)

qt_add_qml_module(AuthManager
    URI com.lcy.authManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/authManager
    SOURCES
        src/auth/AuthManager.cpp
        src/auth/AuthManager.h
)

target_include_directories(AuthManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/auth
)

target_link_libraries(AuthManager
    PRIVATE Qt6::Core Qt6::Qml Qt6::Network
)

qt_add_qml_module(systemMonitor
    URI com.lcy.systemMonitor
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/systemMonitor
    SOURCES
        src/system/SystemMonitor.cpp
        src/system/SystemMonitor.h
)

target_include_directories(systemMonitor PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/system
)

set(CONNECTION_MANAGER_SOURCES
    src/connections/AbstractConnection.cpp
    src/connections/AbstractConnection.h
    src/connections/ModbusClientBase.cpp
    src/connections/ModbusClientBase.h
    src/connections/ModbusTcpClient.cpp
    src/connections/ModbusTcpClient.h
    src/connections/ModbusRtuClient.cpp
    src/connections/ModbusRtuClient.h
    src/connections/SerialConnection.cpp
    src/connections/SerialConnection.h
    src/connections/ConnectionManager.cpp
    src/connections/ConnectionManager.h
    src/connections/TcpConnection.cpp
    src/connections/TcpConnection.h
    src/connections/UdpConnection.cpp
    src/connections/UdpConnection.h
    src/connections/WebSocketConnection.cpp
    src/connections/WebSocketConnection.h
    src/connections/HttpConnection.cpp
    src/connections/HttpConnection.h
    src/connections/MqttConnection.cpp
    src/connections/MqttConnection.h
)
if(MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS)
    list(APPEND CONNECTION_MANAGER_SOURCES
        src/connections/OpcUaConnection.cpp
        src/connections/OpcUaConnection.h
        src/connections/EtherNetIpConnection.cpp
        src/connections/EtherNetIpConnection.h
    )
endif()

qt_add_qml_module(ConnectionManager
    URI com.lcy.connectionManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/connectionManager
    SOURCES ${CONNECTION_MANAGER_SOURCES}
)

target_include_directories(ConnectionManager PRIVATE
    ${MACHINEVISION_PLCTAG_INCLUDE_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/connections
)

target_link_libraries(ConnectionManager
    PRIVATE Qt6::SerialBus Qt6::SerialPort Qt6::Gui Qt6::Network Qt6::WebSockets AuthManager
)
if(MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS)
    target_link_libraries(ConnectionManager PRIVATE open62541 plctag_static)
    target_compile_definitions(ConnectionManager PRIVATE MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS=1)
endif()

qt_add_qml_module(CameraManager
    URI com.lcy.cameraManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/cameraManager
    SOURCES
        src/cameras/SimulatedCamera.cpp
        src/cameras/SimulatedCamera.h
        src/cameras/CameraWorker.cpp
        src/cameras/CameraWorker.h
        src/cameras/CameraManager.cpp
        src/cameras/CameraManager.h
        src/cameras/CameraRecipeManager.cpp
        src/cameras/CameraRecipeManager.h
        src/cameras/PluginManager.cpp
        src/cameras/PluginManager.h
)

target_include_directories(CameraManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/cameras
)

target_link_libraries(CameraManager
    PRIVATE Qt6::Gui machineVisionPluginApi ConnectionManager AuthManager
)

qt_add_qml_module(ExecutionManager
    URI com.lcy.executionManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/executionManager
    SOURCES
        src/execution/ExecutionController.cpp
        src/execution/ExecutionController.h
        src/execution/IoSignalRouter.cpp
        src/execution/IoSignalRouter.h
        src/execution/InspectionResultStore.cpp
        src/execution/InspectionResultStore.h
        src/execution/StateMachineActionWorker.cpp
        src/execution/StateMachineActionWorker.h
        src/execution/StateMachineRunner.cpp
        src/execution/StateMachineRunner.h
)

target_include_directories(ExecutionManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/execution
)

target_link_libraries(ExecutionManager
    PRIVATE Qt6::Core Qt6::Qml AuthManager
)

qt_add_qml_module(ApplicationRecipeManager
    URI com.lcy.recipeManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/recipeManager
    SOURCES
        src/recipes/ApplicationRecipeManager.cpp
        src/recipes/ApplicationRecipeManager.h
)

target_include_directories(ApplicationRecipeManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/recipes
)

target_link_libraries(ApplicationRecipeManager
    PRIVATE Qt6::Core Qt6::Qml AuthManager
)

qt_add_qml_module(ProductionStore
    URI com.lcy.productionStore
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/productionStore
    SOURCES
        src/persistence/PostgresStore.cpp
        src/persistence/PostgresStore.h
        src/persistence/PostgresWorker.cpp
        src/persistence/PostgresWorker.h
)

target_include_directories(ProductionStore PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/persistence
)

target_link_libraries(ProductionStore
    PRIVATE Qt6::Core Qt6::Qml Qt6::Sql AuthManager
)

qt_add_qml_module(MotionManager
    URI com.lcy.motionManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/motionManager
    SOURCES
        src/motion/MotionManager.cpp
        src/motion/MotionManager.h
)

target_include_directories(MotionManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/motion
)

target_link_libraries(MotionManager
    PRIVATE Qt6::Core Qt6::Qml Qt6::SerialBus
)

qt_add_qml_module(AlgorithmManager
    URI com.lcy.algorithmManager
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/com/lcy/algorithmManager
    SOURCES
        src/algorithms/AbstractAlgorithm.cpp
        src/algorithms/AbstractAlgorithm.h
        src/algorithms/DefaultAlgorithm.cpp
        src/algorithms/DefaultAlgorithm.h
        src/algorithms/AlgorithmManager.cpp
        src/algorithms/AlgorithmManager.h
        src/algorithms/script/AlgorithmScriptEngine.cpp
        src/algorithms/script/AlgorithmScriptEngine.h
        src/algorithms/script/ScriptApi.h
        src/algorithms/script/ScriptApi.cpp
        src/algorithms/script/ScriptEngineView.cpp
        src/algorithms/script/ScriptManager.h
        src/algorithms/script/ScriptManager.cpp
        src/algorithms/script/ScriptReference.h
        src/algorithms/script/ScriptReference.cpp
        src/algorithms/script/ScriptHighlighter.h
        src/algorithms/script/ScriptHighlighter.cpp
        src/configuration/FileConfig.h
        src/configuration/FileConfig.cpp
        src/variables/GlobalVariableManager.h
        src/variables/GlobalVariableManager.cpp
        src/logging/Logger.h
        src/logging/Logger.cpp
)

target_include_directories(AlgorithmManager PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/algorithms
    ${PROJECT_SOURCE_DIR}/src/algorithms/script
    ${PROJECT_SOURCE_DIR}/src/execution
    ${PROJECT_SOURCE_DIR}/src/configuration
    ${PROJECT_SOURCE_DIR}/src/variables
    ${PROJECT_SOURCE_DIR}/src/logging
)

target_link_libraries(AlgorithmManager
    PRIVATE Qt6::Gui Qt6::Quick ExecutionManager MotionManager
)
