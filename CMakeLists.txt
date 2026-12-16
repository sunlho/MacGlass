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
find_package(spdlog REQUIRED)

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
    "services/notif-helper.ps1"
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

# CPack 打包配置：默认生成 ZIP；本机安装 Inno Setup 6 后可直接执行 `cpack -G INNOSETUP` 生成 64 位现代向导安装程序
set(CPACK_PACKAGE_NAME "MacGlass")
set(CPACK_PACKAGE_VENDOR "MacGlass")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "MacGlass-${PROJECT_VERSION}-win64-qt")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "MacGlass")
set(CPACK_PACKAGE_EXECUTABLES "MacGlass" "MacGlass")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_GENERATOR "ZIP")

# Inno Setup 安装程序配置（1:1 迁移 build/installer.nsh 安装/卸载逻辑）
find_program(INNOSETUP_ISCC_EXECUTABLE
    NAMES ISCC iscc
    PATHS
        "D:/Inno Setup 7"
        "C:/Program Files (x86)/Inno Setup 7"
        "C:/Program Files/Inno Setup 7"
        "C:/Program Files (x86)/Inno Setup 6"
        "C:/Program Files/Inno Setup 6"
)
if(INNOSETUP_ISCC_EXECUTABLE)
    set(CPACK_INNOSETUP_EXECUTABLE "${INNOSETUP_ISCC_EXECUTABLE}")
endif()
set(CPACK_INNOSETUP_ARCHITECTURE "x64")
set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
set(CPACK_INNOSETUP_USE_CMAKE_BOOL_FORMAT ON)
set(CPACK_INNOSETUP_ICON_FILE "${CMAKE_SOURCE_DIR}/build/icon.ico")
set(CPACK_INNOSETUP_PROGRAM_MENU_FOLDER "MacGlass")
set(CPACK_INNOSETUP_CREATE_UNINSTALL_LINK ON)
set(CPACK_INNOSETUP_RUN_EXECUTABLES "MacGlass")
set(CPACK_INNOSETUP_SETUP_UninstallDisplayName "MacGlass")
set(CPACK_INNOSETUP_SETUP_UninstallDisplayIcon "{app}\\\\bin\\\\MacGlass.exe")
set(CPACK_INNOSETUP_SETUP_PrivilegesRequired "lowest")
set(CPACK_INNOSETUP_SETUP_PrivilegesRequiredOverridesAllowed "dialog")
set(CPACK_INNOSETUP_SETUP_CloseApplications ON)
set(CPACK_INNOSETUP_SETUP_LanguageDetectionMethod "uilanguage")
set(CPACK_INNOSETUP_SETUP_ShowLanguageDialog "auto")
set(CPACK_INNOSETUP_SETUP_Compression "lzma2/max")
set(CPACK_INNOSETUP_SETUP_SolidCompression ON)
set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${CMAKE_SOURCE_DIR}/cmake/innosetup-extra.iss")
set(CPACK_INNOSETUP_CODE_FILES "${CMAKE_SOURCE_DIR}/cmake/innosetup-hooks.pas")
include(CPack)
