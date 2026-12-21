cmake_minimum_required(VERSION 3.24)
project(NetPlugin VERSION 1.0.11 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Qml Quick)
if(NOT Qt6_VERSION VERSION_LESS "6.13.0")
    message(FATAL_ERROR "The host Qt contract is pinned to Qt 6.12.x")
endif()

qt_standard_project_setup()
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
if(MSVC)
    add_compile_options(/utf-8 /EHsc /W3)
endif()

add_library(net_core STATIC
    src/mihomo/MihomoModels.h
    src/mihomo/MihomoModels.cpp
    src/mihomo/LanDetector.h
    src/mihomo/LanDetector.cpp
    src/mihomo/SystemProxy.h
    src/mihomo/SystemProxy.cpp
    src/mihomo/YamlMerger.h
    src/mihomo/YamlMerger.cpp
    src/mihomo/MihomoProcess.h
    src/mihomo/MihomoProcess.cpp
    src/mihomo/MihomoApiClient.h
    src/mihomo/MihomoApiClient.cpp
    src/mihomo/ProxyModels.h
    src/mihomo/ProxyModels.cpp
    src/easytier/EasyTierModels.h
    src/easytier/EasyTierModels.cpp
    src/easytier/EasyTierFfiBridge.h
    src/easytier/EasyTierFfiBridge.cpp
    src/easytier/NetworkListModel.h
    src/easytier/NetworkListModel.cpp
    src/easytier/PeerListModel.h
    src/easytier/PeerListModel.cpp
    src/easytier/EventListModel.h
    src/easytier/EventListModel.cpp
    src/net/UnifiedTheme.h
    src/net/UnifiedTheme.cpp
    src/net/EasyTierWorkerClient.h
    src/net/EasyTierWorkerClient.cpp
    src/net/SceneEngine.h
    src/net/SceneEngine.cpp
    src/net/MigrationHelper.h
    src/net/MigrationHelper.cpp
)
target_include_directories(net_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(net_core PUBLIC
    Qt6::Core
    Qt6::Gui
    ws2_32
    iphlpapi
    winhttp
    wininet
    dnsapi
    user32
    advapi32
)
if(MSVC)
    set_target_properties(net_core PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()

add_executable(EasyTierWorker
    src/worker/EasyTierWorkerMain.cpp
    src/easytier/EasyTierFfiBridge.h
    src/easytier/EasyTierFfiBridge.cpp
    src/easytier/EasyTierModels.h
    src/easytier/EasyTierModels.cpp
)
target_include_directories(EasyTierWorker PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(EasyTierWorker PRIVATE
    Qt6::Core
    ws2_32
)
if(MSVC)
    set_target_properties(EasyTierWorker PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()

qt_add_executable(NetPlugin WIN32
    src/main.cpp
    src/net/Protocol.h
    src/net/Protocol.cpp
    src/net/NetController.h
    src/net/NetController.cpp
    src/net/NetControllerProxy.cpp
    src/net/NetControllerMesh.cpp
    assets/app.rc
)
target_include_directories(NetPlugin PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(NetPlugin PRIVATE
    net_core
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    user32
    shell32
    comdlg32
    ole32
    advapi32
)
if(MSVC)
    target_link_options(NetPlugin PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    set_target_properties(NetPlugin PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()

qt_add_resources(NetPlugin "net_icons"
    PREFIX "/net"
    BASE "assets"
    FILES
        assets/icon.png
        assets/app_icon.png
        assets/fonts/AlibabaPuHuiTi-3-55-Regular.ttf
        assets/fonts/AlibabaPuHuiTi-3-85-Bold.ttf
)

qt_add_resources(NetPlugin "net_qml"
    PREFIX "/net"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        qml/NetIcon.qml
        qml/UiControls.qml
        qml/MainWindow.qml
        qml/DashboardView.qml
        qml/ProxiesView.qml
        qml/MeshView.qml
        qml/ProfilesView.qml
        qml/ConnectionsView.qml
        qml/ToolsView.qml
        qml/VpnPortalDialog.qml
)

option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    qt_add_executable(net_tests
        tests/CoreTests.cpp
    )
    target_include_directories(net_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(net_tests PRIVATE
        net_core
        Qt6::Core
        Qt6::Gui
    )
    if(MSVC)
        set_target_properties(net_tests PROPERTIES
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
        )
    endif()
endif()
