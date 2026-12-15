#include "modules/menubar/MenuBarController.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSettings>
#include <QSysInfo>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace macglass {

namespace {

QString friendlyAppName(const QString& procLower)
{
    static const QHash<QString, QString> kMap = {
        {QStringLiteral("explorer"), QStringLiteral("访达")},
        {QStringLiteral("weixin"), QStringLiteral("微信")},
        {QStringLiteral("wechat"), QStringLiteral("微信")},
        {QStringLiteral("qq"), QStringLiteral("QQ")},
        {QStringLiteral("feishu"), QStringLiteral("飞书")},
        {QStringLiteral("dingtalk"), QStringLiteral("钉钉")},
        {QStringLiteral("cloudmusic"), QStringLiteral("网易云音乐")},
        {QStringLiteral("qqmusic"), QStringLiteral("QQ音乐")},
        {QStringLiteral("clash-verge"), QStringLiteral("Clash Verge")},
        {QStringLiteral("chrome"), QStringLiteral("Chrome")},
        {QStringLiteral("msedge"), QStringLiteral("Edge")},
        {QStringLiteral("code"), QStringLiteral("VS Code")},
        {QStringLiteral("windowsterminal"), QStringLiteral("终端")},
        {QStringLiteral("notepad"), QStringLiteral("备忘录")},
        {QStringLiteral("calculatorapp"), QStringLiteral("计算器")},
        {QStringLiteral("systemsettings"), QStringLiteral("系统设置")},
        {QStringLiteral("taskmgr"), QStringLiteral("任务管理器")},
        {QStringLiteral("regedit"), QStringLiteral("注册表编辑器")},
        {QStringLiteral("mspaint"), QStringLiteral("画图")},
    };
    return kMap.value(procLower);
}

#ifdef _WIN32
QString queryExePathForPid(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = static_cast<DWORD>(std::size(buf));
    QString out;
    if (QueryFullProcessImageNameW(h, 0, buf, &len) && len > 0) {
        out = QString::fromWCharArray(buf, static_cast<int>(len));
    }
    CloseHandle(h);
    return out;
}

void sendCtrlKey(BYTE vk)
{
    keybd_event(VK_CONTROL, 0, 0, 0);
    keybd_event(vk, 0, 0, 0);
    keybd_event(vk, 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
}
#endif

} // namespace

MenuBarController::MenuBarController(WindowManager* windowManager,
                                     ForegroundMonitor* foregroundMonitor,
                                     QObject* parent)
    : QObject(parent)
    , m_windowManager(windowManager)
    , m_foregroundMonitor(foregroundMonitor)
{
    loadHardwareInfo();
    if (m_foregroundMonitor) {
        connect(m_foregroundMonitor, &ForegroundMonitor::stateChanged,
                this, &MenuBarController::syncForegroundState);
        syncForegroundState();
    }
    refreshSystemState();
    refreshClock();

    m_pollTimer.setInterval(1500);
    connect(&m_pollTimer, &QTimer::timeout, this, &MenuBarController::refreshSystemState);
    m_pollTimer.start();

    m_clockTimer.setInterval(1000);
    connect(&m_clockTimer, &QTimer::timeout, this, &MenuBarController::refreshClock);
    m_clockTimer.start();
}

void MenuBarController::syncForegroundState()
{
    if (!m_foregroundMonitor) {
        return;
    }
    bool changed = false;
    const QString nextName = m_foregroundMonitor->foregroundAppName();
    const quint64 nextHwnd = m_foregroundMonitor->foregroundHwnd();
    const bool nextTrueFs = m_foregroundMonitor->trueFullscreen();
    const bool nextGameFs = m_foregroundMonitor->gameFullscreen();
    const bool nextMax = m_foregroundMonitor->foregroundMaximized();

    if (nextName != m_foregroundAppName || nextHwnd != m_foregroundHwnd) {
        m_foregroundAppName = nextName;
        m_foregroundHwnd = nextHwnd;
        changed = true;
    }
    if (nextTrueFs != m_trueFullscreen || nextGameFs != m_gameFullscreen || nextMax != m_foregroundMaximized) {
        m_trueFullscreen = nextTrueFs;
        m_gameFullscreen = nextGameFs;
        m_foregroundMaximized = nextMax;
        changed = true;
    }
    if (changed) {
        emit stateChanged();
    }
}

void MenuBarController::loadHardwareInfo()
{
    m_osVersionText = QSysInfo::prettyProductName();

#ifdef _WIN32
    QSettings reg(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),
                  QSettings::NativeFormat);
    m_cpuNameText = reg.value(QStringLiteral("ProcessorNameString")).toString().trimmed();
    if (m_cpuNameText.isEmpty()) {
        m_cpuNameText = QSysInfo::currentCpuArchitecture();
    }

    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        const double totalGb = static_cast<double>(ms.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
        m_totalMemoryText = QStringLiteral("%1 GB").arg(totalGb, 0, 'f', 1);
    }
#endif
}

void MenuBarController::refreshClock()
{
    QString formatted;
#ifdef _WIN32
    // 直接使用 Win32 GetLocalTime，避免用户环境变量 TZ=Asia/Shanghai 导致 MinGW CRT _tzset 回退到 UTC+0（少 8 小时）
    SYSTEMTIME st{};
    GetLocalTime(&st);
    static const QStringList kWinWeekdays = {
        QStringLiteral("周日"), QStringLiteral("周一"), QStringLiteral("周二"),
        QStringLiteral("周三"), QStringLiteral("周四"), QStringLiteral("周五"), QStringLiteral("周六")
    };
    const QString dowStr = (st.wDayOfWeek <= 6) ? kWinWeekdays[st.wDayOfWeek] : QString();
    formatted = QStringLiteral("%1月%2日 %3 %4:%5")
                    .arg(st.wMonth)
                    .arg(st.wDay)
                    .arg(dowStr)
                    .arg(st.wHour, 2, 10, QLatin1Char('0'))
                    .arg(st.wMinute, 2, 10, QLatin1Char('0'));
#else
    static const QStringList kWeekdays = {
        QString(),
        QStringLiteral("周一"), QStringLiteral("周二"), QStringLiteral("周三"),
        QStringLiteral("周四"), QStringLiteral("周五"), QStringLiteral("周六"), QStringLiteral("周日")
    };
    const QDateTime now = QDateTime::currentDateTime();
    const int dow = now.date().dayOfWeek();
    const QString dowStr = (dow >= 1 && dow <= 7) ? kWeekdays[dow] : QString();
    formatted = QStringLiteral("%1月%2日 %3 %4")
                    .arg(now.date().month())
                    .arg(now.date().day())
                    .arg(dowStr)
                    .arg(now.time().toString(QStringLiteral("HH:mm")));
#endif
    if (formatted != m_clockText) {
        m_clockText = formatted;
        emit clockChanged();
    }
}

void MenuBarController::refreshSystemState()
{
    bool changed = false;
#ifdef _WIN32
    // 若未注入 ForegroundMonitor 则退回到轮询检测
    if (!m_foregroundMonitor) {
        HWND fg = GetForegroundWindow();
        bool updatedFg = false;
        if (fg && IsWindow(fg)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(fg, &pid);
            if (pid != 0 && pid != GetCurrentProcessId()) {
                updatedFg = true;
                wchar_t cls[96] = {};
                GetClassNameW(fg, cls, static_cast<int>(std::size(cls)));
                const QString clsStr = QString::fromWCharArray(cls);
                QString nextName = QStringLiteral("桌面");
                quint64 nextHwnd = 0;

                if (clsStr != QLatin1String("Progman") && clsStr != QLatin1String("WorkerW")
                    && clsStr != QLatin1String("Shell_TrayWnd") && clsStr != QLatin1String("Shell_SecondaryTrayWnd")) {
                    const QString exe = queryExePathForPid(pid);
                    const QString base = QFileInfo(exe).completeBaseName();
                    const QString friendly = friendlyAppName(base.toLower());
                    nextName = friendly.isEmpty() ? (base.isEmpty() ? QStringLiteral("桌面") : base) : friendly;
                    nextHwnd = reinterpret_cast<quint64>(fg);
                }

                if (nextName != m_foregroundAppName || nextHwnd != m_foregroundHwnd) {
                    m_foregroundAppName = nextName;
                    m_foregroundHwnd = nextHwnd;
                    changed = true;
                }
            }
        }
        if (!updatedFg && m_foregroundHwnd != 0) {
            HWND prevHwnd = reinterpret_cast<HWND>(static_cast<quintptr>(m_foregroundHwnd));
            if (!IsWindow(prevHwnd) || !IsWindowVisible(prevHwnd) || IsIconic(prevHwnd)) {
                m_foregroundAppName = QStringLiteral("桌面");
                m_foregroundHwnd = 0;
                changed = true;
            }
        }
        const bool tfs = m_windowManager ? m_windowManager->isForegroundTrueFullscreen() : false;
        if (tfs != m_trueFullscreen) {
            m_trueFullscreen = tfs;
            changed = true;
        }
    }

    // 2. 内存占用
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        const int pct = static_cast<int>(ms.dwMemoryLoad);
        const double usedGb = static_cast<double>(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
        const double totalGb = static_cast<double>(ms.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
        const QString summary = QStringLiteral("%1 / %2 GB (%3%)")
                                    .arg(usedGb, 0, 'f', 1)
                                    .arg(totalGb, 0, 'f', 1)
                                    .arg(pct);
        if (pct != m_memoryPercent || summary != m_memorySummary) {
            m_memoryPercent = pct;
            m_memorySummary = summary;
            changed = true;
        }
    }

    // 3. 电池状态
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps)) {
        const bool hasBat = (sps.BatteryFlag != 128 && sps.BatteryFlag != 255 && sps.BatteryLifePercent <= 100);
        const int batPct = hasBat ? static_cast<int>(sps.BatteryLifePercent) : 100;
        const bool charging = hasBat && (sps.ACLineStatus == 1);
        if (hasBat != m_hasBattery || batPct != m_batteryPercent || charging != m_batteryCharging) {
            m_hasBattery = hasBat;
            m_batteryPercent = batPct;
            m_batteryCharging = charging;
            changed = true;
        }
    }
#endif
    if (changed) {
        emit stateChanged();
    }
}

void MenuBarController::lockScreen() const
{
#ifdef _WIN32
    LockWorkStation();
#endif
}

void MenuBarController::sleepSystem() const
{
    QProcess::startDetached(QStringLiteral("rundll32.exe"),
                            {QStringLiteral("powrprof.dll,SetSuspendState"), QStringLiteral("0,1,0")});
}

void MenuBarController::restartSystem() const
{
    QProcess::startDetached(QStringLiteral("shutdown.exe"), {QStringLiteral("/r"), QStringLiteral("/t"), QStringLiteral("0")});
}

void MenuBarController::shutdownSystem() const
{
    QProcess::startDetached(QStringLiteral("shutdown.exe"), {QStringLiteral("/s"), QStringLiteral("/t"), QStringLiteral("0")});
}

void MenuBarController::openSystemSettings() const
{
    if (m_windowManager) {
        m_windowManager->launchTarget(QStringLiteral("ms-settings:"));
    }
}

void MenuBarController::openTaskManager() const
{
    if (m_windowManager) {
        m_windowManager->launchTarget(QStringLiteral("taskmgr.exe"));
    }
}

void MenuBarController::minimizeForeground() const
{
    if (m_windowManager && m_foregroundHwnd != 0) {
        m_windowManager->minimizeWindow(m_foregroundHwnd);
    }
}

void MenuBarController::toggleMaximizeForeground() const
{
#ifdef _WIN32
    if (m_foregroundHwnd == 0) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(m_foregroundHwnd));
    if (!IsWindow(hwnd)) {
        return;
    }
    ShowWindowAsync(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
#endif
}

void MenuBarController::closeForeground() const
{
    if (m_windowManager && m_foregroundHwnd != 0) {
        m_windowManager->closeWindow(m_foregroundHwnd);
    }
}

void MenuBarController::minimizeAllWindows() const
{
#ifdef _WIN32
    keybd_event(VK_LWIN, 0, 0, 0);
    keybd_event('D', 0, 0, 0);
    keybd_event('D', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_LWIN, 0, KEYEVENTF_KEYUP, 0);
#endif
}

void MenuBarController::sendEditShortcut(const QString& action) const
{
#ifdef _WIN32
    if (m_foregroundHwnd != 0 && m_windowManager) {
        m_windowManager->focusWindow(m_foregroundHwnd);
    }
    if (action == QLatin1String("undo")) sendCtrlKey('Z');
    else if (action == QLatin1String("cut")) sendCtrlKey('X');
    else if (action == QLatin1String("copy")) sendCtrlKey('C');
    else if (action == QLatin1String("paste")) sendCtrlKey('V');
    else if (action == QLatin1String("selectAll")) sendCtrlKey('A');
    else if (action == QLatin1String("newWindow")) sendCtrlKey('N');
    else if (action == QLatin1String("closeTab")) sendCtrlKey('W');
#else
    Q_UNUSED(action);
#endif
}

} // namespace macglass
