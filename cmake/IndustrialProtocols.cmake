# 可选工业协议依赖：OPC UA（open62541）与 EtherNet/IP（libplctag）。
# 首次配置需要网络下载（版本固定）；离线构建可设置
# MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS=OFF。
option(MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS
       "Build OPC UA / EtherNet-IP connection support" ON)

if(MACHINEVISION_WITH_INDUSTRIAL_PROTOCOLS)
    include(FetchContent)

    # 只关闭示例/测试，其余保持 open62541 默认配置（避免自定义节点集损坏 Namespace0）
    set(UA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(UA_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
    set(UA_BUILD_FUZZING OFF CACHE BOOL "" FORCE)
    set(UA_ENABLE_AMALGAMATION OFF CACHE BOOL "" FORCE)
    set(UA_ENABLE_DEBUG_SANITIZER OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(open62541
        URL https://codeload.github.com/open62541/open62541/tar.gz/refs/tags/v1.4.12
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(open62541)

    set(USE_SANITIZERS OFF CACHE BOOL "" FORCE)
    set(LIBPLCTAG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LIBPLCTAG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(libplctag
        URL https://codeload.github.com/libplctag/libplctag/tar.gz/refs/tags/v2.6.6
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(libplctag)
    FetchContent_GetProperties(libplctag)
    if(libplctag_POPULATED)
        set(MACHINEVISION_PLCTAG_INCLUDE_DIR
            "${libplctag_SOURCE_DIR}/src/libplctag/lib" CACHE INTERNAL "")
    endif()
endif()
