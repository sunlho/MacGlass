qt_add_executable(MacGlass WIN32
    main.cpp
    core/AppConfig.h
    core/AppConfig.cpp
    core/LaunchOptions.h
    core/LaunchOptions.cpp
    core/Logger.h
    core/Logger.cpp
    core/PerfMonitor.h
    core/PerfMonitor.cpp
    core/SettingsStore.h
    core/SettingsStore.cpp
    core/SingleInstanceGuard.h
    core/SingleInstanceGuard.cpp
    platform/AppCatalog.h
    platform/AppCatalog.cpp
    platform/AppIconProvider.h
    platform/AppIconProvider.cpp
    platform/PinyinSearch.h
    platform/PinyinSearch.cpp
    platform/DesktopRevealService.h
    platform/DesktopRevealService.cpp
    platform/DockBlurOverlay.h
    platform/DockBlurOverlay.cpp
    platform/ForegroundMonitor.h
    platform/ForegroundMonitor.cpp
    platform/NotificationListener.h
    platform/NotificationListener.cpp
    platform/TaskbarManager.h
    platform/TaskbarManager.cpp
    platform/TrayHost.h
    platform/TrayHost.cpp
    platform/WallpaperBlurProvider.h
    platform/WallpaperBlurProvider.cpp
    platform/Win32Window.h
    platform/Win32Window.cpp
    platform/WindowManager.h
    platform/WindowManager.cpp
    platform/WindowThumbnailProvider.h
    platform/WindowThumbnailProvider.cpp
    bridge/Win32BridgeClient.h
    bridge/Win32BridgeClient.cpp
    modules/dock/DockController.h
    modules/dock/DockController.cpp
    modules/island/CalendarService.h
    modules/island/CalendarService.cpp
    modules/island/IslandController.h
    modules/island/IslandController.cpp
    modules/island/LunarCalendar.h
    modules/island/LunarCalendar.cpp
    modules/island/WeatherService.h
    modules/island/WeatherService.cpp
    modules/launchpad/LaunchpadController.h
    modules/launchpad/LaunchpadController.cpp
    modules/launchpad/LaunchpadStore.h
    modules/launchpad/LaunchpadStore.cpp
    modules/menubar/ControlCenterController.h
    modules/menubar/ControlCenterController.cpp
    modules/menubar/MenuBarController.h
    modules/menubar/MenuBarController.cpp
)

if(WIN32)
    target_sources(MacGlass PRIVATE MacGlass.rc)
endif()

qt_add_qml_module(MacGlass
    URI MacGlass
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/DockWindow.qml
        qml/DynamicIsland.qml
        qml/LaunchpadWindow.qml
        qml/MenuBarWindow.qml
        qml/SettingsWindow.qml
        qml/components/GlassSurface.qml
        qml/components/GlassCard.qml
        qml/components/GlassButton.qml
        qml/components/GlassMenu.qml
        qml/components/GlassMenuItem.qml
        qml/components/GlassMenuSeparator.qml
        qml/components/CalendarPanel.qml
        qml/components/ControlCenterPanel.qml
        qml/components/WeatherPanel.qml
)

qt_add_resources(MacGlass "app_fonts"
    PREFIX "/fonts"
    BASE "assets/fonts"
    FILES
        assets/fonts/Inter.ttf
)

target_include_directories(MacGlass PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(MacGlass PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Sql
    Qt6::Svg
    nlohmann_json::nlohmann_json
    spdlog::spdlog_header_only
    dwmapi
    shell32
    ole32
    oleaut32
    user32
    version
    comdlg32
    winmm
)

set_target_properties(MacGlass PROPERTIES
    WIN32_EXECUTABLE TRUE
)
