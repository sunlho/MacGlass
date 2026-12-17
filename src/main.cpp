#include <QDebug>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#ifdef _WIN32
#include <cstdlib>
#include <ctime>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "core/AppConfig.h"
#include "core/LaunchOptions.h"
#include "core/Logger.h"
#include "core/PerfMonitor.h"
#include "core/SettingsStore.h"
#include "core/SingleInstanceGuard.h"
#include "modules/dock/DockController.h"
#include "modules/island/CalendarService.h"
#include "modules/island/IslandController.h"
#include "modules/island/WeatherService.h"
#include "modules/launchpad/LaunchpadController.h"
#include "modules/launchpad/LaunchpadStore.h"
#include "modules/menubar/ControlCenterController.h"
#include "modules/menubar/MenuBarController.h"
#include "platform/AppIconProvider.h"
#include "platform/DesktopRevealService.h"
#include "platform/DockBlurOverlay.h"
#include "platform/ForegroundMonitor.h"
#include "platform/NotificationListener.h"
#include "platform/TaskbarManager.h"
#include "platform/TrayHost.h"
#include "platform/WallpaperBlurProvider.h"
#include "platform/Win32Window.h"
#include "platform/WindowManager.h"
#include "platform/WindowThumbnailProvider.h"

int main(int argc, char* argv[])
{
#ifdef _WIN32
    // MinGW CRT 的 _tzset() 无法解析 IANA 格式（如 TZ=Asia/Shanghai），会错误回退到 UTC+0（少 8 小时）。
    // 在进程最早期清除 TZ 并刷新 _tzset()，让 Qt (QDateTime/QTime)、CalendarService、WeatherService 与 spdlog 全部使用 Windows 系统真实本地时区。
    if (qEnvironmentVariableIsSet("TZ")) {
        SetEnvironmentVariableW(L"TZ", nullptr);
        _putenv_s("TZ", "");
        _tzset();
    }
#endif

    QGuiApplication app(argc, argv);
    // 仅设置 applicationName（不设置重复的 organizationName），避免 Qt 缓存路径出现 %LOCALAPPDATA%\MacGlass\MacGlass 双层目录
    app.setApplicationName(QStringLiteral("MacGlass"));
    app.setApplicationVersion(QStringLiteral("1.5.0"));

    // 注册内置开源 Inter 字体作为全局默认西文/数字字体，中文自动回退至 Microsoft YaHei UI
    const int interFontId = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/Inter.ttf"));
    if (interFontId >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(interFontId);
        if (!families.isEmpty()) {
            QFont appFont;
            appFont.setFamilies({families.first(), QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Segoe UI")});
            app.setFont(appFont);
        }
    }

    const macglass::LaunchOptions options = macglass::LaunchOptions::parse(app);
    macglass::AppConfig config;
    macglass::Logger::init(config.userDataDir());

    macglass::SingleInstanceGuard singleInstance(QStringLiteral("MacGlass.QtShell.SingleInstance"));
    const int waitMs = options.afterUpdate ? options.lockWaitMs : 0;
    if (!singleInstance.tryAcquire(waitMs)) {
        singleInstance.notifyPrimaryInstance(options.rawArguments);
        macglass::Logger::shutdown();
        return 0;
    }
    singleInstance.startServer();

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    macglass::PerfMonitor perfMonitor(config.userDataDir());
    perfMonitor.startWatchdog();
    macglass::SettingsStore settingsStore(config.userDataDir());
    macglass::Win32Window win32Window;
    macglass::TaskbarManager taskbarManager;
    macglass::TrayHost trayHost;
    trayHost.setInterceptEnabled(settingsStore.hideWindowsTaskbar());
    trayHost.setHiddenTrayKeys(settingsStore.hiddenTrayApps());
    QObject::connect(&settingsStore, &macglass::SettingsStore::hiddenTrayAppsChanged,
                     &trayHost, [&settingsStore, &trayHost]() {
        trayHost.setHiddenTrayKeys(settingsStore.hiddenTrayApps());
    });
    macglass::DockBlurOverlay dockBlur;
    macglass::Logger::setEmergencyCleanup([&taskbarManager, &trayHost, &dockBlur]() {
        macglass::DesktopRevealService::restoreEmergency();
        dockBlur.hide();
        trayHost.stop();
        taskbarManager.restore();
    });
    macglass::WallpaperBlurService wallpaperBlur;
    macglass::WindowManager windowManager;
    macglass::ForegroundMonitor foregroundMonitor;
    foregroundMonitor.start();
    // 先初始化 DockController（完成 TaskbarManager 隐藏任务栏与 SHAppBarMessage 顶部 24 DIP 占位注册），
    // TrayHost 推迟到 QML 全部加载完毕、即将进入 app.exec() 时再启动，避免加载期阻塞导致 WM_COPYDATA 超时丢图标
    macglass::DockController dockController(&settingsStore, &windowManager, &taskbarManager, &trayHost, &foregroundMonitor);
    macglass::IslandController islandController(config.smtcScriptPath(), &windowManager, &trayHost);
    macglass::CalendarService calendarService(config.userDataDir(), &foregroundMonitor);
    QObject::connect(&calendarService, &macglass::CalendarService::reminderTriggered,
                     &islandController, &macglass::IslandController::pushAlert);
    macglass::WeatherService weatherService(config.userDataDir());
    macglass::NotificationListener notificationListener;
    QObject::connect(&notificationListener, &macglass::NotificationListener::notificationArrived,
                     &islandController,
                     [&settingsStore, &islandController](const macglass::SystemNotification& notif) {
                         if (!settingsStore.doNotDisturb()) {
                             islandController.pushSystemNotification(notif);
                         }
                     });
    notificationListener.start();
    macglass::MenuBarController menuBarController(&windowManager, &foregroundMonitor);
    macglass::ControlCenterController controlCenterController(config.bridgeExePath());
    macglass::LaunchpadStore launchpadStore(QDir(config.userDataDir()).filePath(QStringLiteral("workspace/launchpad.db")));
    launchpadStore.open();
    macglass::LaunchpadController launchpadController(&launchpadStore, &settingsStore, &windowManager);
    macglass::DesktopRevealService desktopReveal;
    desktopReveal.setEnabled(settingsStore.clickWallpaperReveal());
    desktopReveal.setGameFullscreen(foregroundMonitor.gameFullscreen());
    QObject::connect(&settingsStore, &macglass::SettingsStore::settingsChanged,
                     &desktopReveal, [&settingsStore, &desktopReveal]() {
        desktopReveal.setEnabled(settingsStore.clickWallpaperReveal());
    });
    QObject::connect(&foregroundMonitor, &macglass::ForegroundMonitor::foregroundChanged,
                     &desktopReveal, [&desktopReveal](quint64 hwnd, const QString&, const QString&) {
        desktopReveal.onForegroundChanged(hwnd);
    });
    QObject::connect(&foregroundMonitor, &macglass::ForegroundMonitor::fullscreenChanged,
                     &desktopReveal, [&desktopReveal](bool, bool gameFs, bool) {
        desktopReveal.setGameFullscreen(gameFs);
    });
    QObject::connect(&launchpadController, &macglass::LaunchpadController::isOpenChanged,
                     &desktopReveal, [&launchpadController, &desktopReveal]() {
        desktopReveal.setSuppressed(launchpadController.isOpen());
    });

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &taskbarManager,
                     [&taskbarManager, &trayHost, &dockBlur, &foregroundMonitor, &perfMonitor, &desktopReveal]() {
        desktopReveal.stop();
        perfMonitor.stopWatchdog();
        foregroundMonitor.stop();
        dockBlur.hide();
        trayHost.stop();
        taskbarManager.restore();
    });

    QQmlApplicationEngine engine;
    engine.addImageProvider(
        QStringLiteral("appicon"),
        new macglass::AppIconProvider(QDir(config.userDataDir()).filePath(QStringLiteral("cache/icons"))));
    engine.addImageProvider(QStringLiteral("winthumb"), new macglass::WindowThumbnailProvider());
    engine.addImageProvider(QStringLiteral("trayicon"), new macglass::TrayIconProvider(&trayHost));
    engine.addImageProvider(QStringLiteral("lpicon"), new macglass::LaunchpadIconProvider(&launchpadStore));
    engine.addImageProvider(QStringLiteral("wallpaper"), new macglass::WallpaperImageProvider(&wallpaperBlur));
    engine.addImageProvider(QStringLiteral("wxicon"), new macglass::WeatherIconProvider());
    engine.addImageProvider(QStringLiteral("ccicon"), new macglass::ControlCenterIconProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("perfMonitor"), &perfMonitor);
    engine.rootContext()->setContextProperty(QStringLiteral("settingsStore"), &settingsStore);
    engine.rootContext()->setContextProperty(QStringLiteral("singleInstance"), &singleInstance);
    engine.rootContext()->setContextProperty(QStringLiteral("launchEnableBlur"), !options.disableBlur);
    engine.rootContext()->setContextProperty(QStringLiteral("launchModule"), options.moduleName);
    engine.rootContext()->setContextProperty(QStringLiteral("win32Window"), &win32Window);
    engine.rootContext()->setContextProperty(QStringLiteral("dockBlur"), &dockBlur);
    engine.rootContext()->setContextProperty(QStringLiteral("wallpaperBlur"), &wallpaperBlur);
    engine.rootContext()->setContextProperty(QStringLiteral("taskbarManager"), &taskbarManager);
    engine.rootContext()->setContextProperty(QStringLiteral("trayHost"), &trayHost);
    engine.rootContext()->setContextProperty(QStringLiteral("foregroundMonitor"), &foregroundMonitor);
    engine.rootContext()->setContextProperty(QStringLiteral("dockController"), &dockController);
    engine.rootContext()->setContextProperty(QStringLiteral("islandController"), &islandController);
    engine.rootContext()->setContextProperty(QStringLiteral("calendarService"), &calendarService);
    engine.rootContext()->setContextProperty(QStringLiteral("weatherService"), &weatherService);
    engine.rootContext()->setContextProperty(QStringLiteral("menuBarController"), &menuBarController);
    engine.rootContext()->setContextProperty(QStringLiteral("controlCenter"), &controlCenterController);
    engine.rootContext()->setContextProperty(QStringLiteral("launchpadController"), &launchpadController);
    engine.rootContext()->setContextProperty(QStringLiteral("desktopReveal"), &desktopReveal);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        [](const QUrl& url) {
            qCritical() << "QQmlApplicationEngine objectCreationFailed:" << url;
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    if (options.moduleName == QLatin1String("menubar")) {
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("MenuBarWindow"));
    } else if (options.moduleName == QLatin1String("dock")) {
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("DockWindow"));
    } else if (options.moduleName == QLatin1String("settings")) {
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("SettingsWindow"));
        settingsStore.openSettings();
    } else if (options.moduleName == QLatin1String("launchpad")) {
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("LaunchpadWindow"));
        launchpadController.open();
    } else {
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("DockWindow"));
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("MenuBarWindow"));
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("LaunchpadWindow"));
        engine.loadFromModule(QStringLiteral("MacGlass"), QStringLiteral("SettingsWindow"));
    }

    // QML 窗口全部加载完毕后再启动 TrayHost，确保进入 app.exec() 事件循环后零延迟接收所有应用的托盘上报
    trayHost.start();
    if (options.moduleName == QLatin1String("all")) {
        desktopReveal.start();
    }

    const int exitCode = app.exec();
    macglass::Logger::shutdown();
    return exitCode;
}
