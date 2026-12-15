cmake_minimum_required(VERSION 3.24)

project(MacGlass
    VERSION 1.5.0
    DESCRIPTION "Windows macOS Liquid Glass Desktop Shell (Qt Native)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Network
    Quick
    QuickControls2
    Sql
    Svg
)
find_package(nlohmann_json REQUIRED)

qt_standard_project_setup(REQUIRES 6.5)

add_subdirectory(src)

# ---- 安装与 CPack 打包 ----
include(GNUInstallDirs)

install(TARGETS MacGlass
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# 复用现有原生桥接与守护进程（逐步迁移阶段直接随包分发）
foreach(_native_file
    "services/win32-bridge.exe"
    "services/smtc-reader.ps1"
    "services/mgguard64.dll"
    "services/mgguard64.exe"
    "services/mgguard32.dll"
    "services/mgguard32.exe"
)
    if(EXISTS "${CMAKE_SOURCE_DIR}/${_native_file}")
        install(FILES "${CMAKE_SOURCE_DIR}/${_native_file}"
            DESTINATION "${CMAKE_INSTALL_BINDIR}/services"
        )
    endif()
endforeach()

# 自动收集 Qt6 运行时 DLL、QML 模块和插件（相当于 windeployqt6）
qt_generate_deploy_qml_app_script(
    TARGET MacGlass
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
    DEPLOY_USER_QML_MODULES_ON_UNSUPPORTED_PLATFORM
)
install(SCRIPT ${deploy_script})

# CPack 打包配置：默认生成 ZIP；若本机安装了 NSIS 可通过 cpack -G NSIS 生成安装程序
set(CPACK_PACKAGE_NAME "MacGlass")
set(CPACK_PACKAGE_VENDOR "MacGlass")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "MacGlass-${PROJECT_VERSION}-win64-qt")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "MacGlass")
set(CPACK_GENERATOR "ZIP")
set(CPACK_NSIS_DISPLAY_NAME "MacGlass Shell")
set(CPACK_NSIS_PACKAGE_NAME "MacGlass")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
include(CPack)
