#include "platform/WindowManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uiautomation.h>

namespace {

bool isWindowCloaked(HWND hwnd)
{
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))) {
        return cloaked != 0;
    }
    return false;
}

QString queryProcessPath(DWORD pid)
{
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = static_cast<DWORD>(std::size(buf));
    QString result;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &len) && len > 0) {
        result = QString::fromWCharArray(buf, static_cast<int>(len));
    }
    CloseHandle(hProc);
    return result;
}

bool isAltTabCandidate(HWND hwnd, DWORD selfPid)
{
    if (!IsWindowVisible(hwnd)) {
        return false;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == selfPid) {
        return false;
    }

    // 过滤被挂起/隐藏在别的虚拟桌面的 UWP 窗口
    if (isWindowCloaked(hwnd)) {
        return false;
    }

    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) {
        return false;
    }
    if (exStyle & WS_EX_NOACTIVATE) {
        return false;
    }

    // 有 owner 且没显式声明 APPWINDOW 的通常是附属弹窗/悬浮条
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) {
        return false;
    }

    // 标题为空的窗口跳过
    if (GetWindowTextLengthW(hwnd) <= 0) {
        return false;
    }

    // 过滤系统桌面外壳窗口
    wchar_t className[128] = {};
    GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")
        || cls == QLatin1String("Windows.UI.Core.CoreWindow")) {
        return false;
    }

    // 非最小化窗口检查矩形大小（过滤 0x0 幽灵窗）
    if (!IsIconic(hwnd)) {
        RECT rc{};
        if (!GetWindowRect(hwnd, &rc) || (rc.right - rc.left) < 40 || (rc.bottom - rc.top) < 30) {
            return false;
        }
    }

    return true;
}

struct EnumContext {
    QVector<macglass::NativeWindowInfo>* list = nullptr;
    DWORD selfPid = 0;
    HWND foreground = nullptr;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<EnumContext*>(lParam);
    if (!isAltTabCandidate(hwnd, ctx->selfPid)) {
        return TRUE;
    }

    const int titleLen = GetWindowTextLengthW(hwnd);
    QString title;
    if (titleLen > 0) {
        std::wstring buf(static_cast<size_t>(titleLen + 1), L'\0');
        const int copied = GetWindowTextW(hwnd, buf.data(), titleLen + 1);
        title = QString::fromWCharArray(buf.data(), copied).trimmed();
    }
    if (title.isEmpty()) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    QString exePath = queryProcessPath(pid);
    QString procName = QFileInfo(exePath).completeBaseName().toLower();

    // UWP 应用宿主是 ApplicationFrameHost.exe，尝试取内部 CoreWindow 对应的真实子进程名
    if (procName == QLatin1String("applicationframehost")) {
        struct ChildSearch {
            DWORD hostPid;
            DWORD childPid;
        } search{pid, 0};

        EnumChildWindows(
            hwnd,
            [](HWND child, LPARAM lp) -> BOOL {
                auto* s = reinterpret_cast<ChildSearch*>(lp);
                DWORD cpid = 0;
                GetWindowThreadProcessId(child, &cpid);
                if (cpid != 0 && cpid != s->hostPid) {
                    s->childPid = cpid;
                    return FALSE;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));

        if (search.childPid != 0) {
            const QString childExe = queryProcessPath(search.childPid);
            if (!childExe.isEmpty()) {
                exePath = childExe;
                procName = QFileInfo(childExe).completeBaseName().toLower();
                pid = search.childPid;
            }
        }
    }

    if (procName.isEmpty()) {
        return TRUE;
    }

    macglass::NativeWindowInfo info;
    info.hwnd = reinterpret_cast<quint64>(hwnd);
    info.pid = static_cast<quint32>(pid);
    info.title = std::move(title);
    info.processName = std::move(procName);
    info.exePath = std::move(exePath);
    info.isMinimized = IsIconic(hwnd) != FALSE;
    info.isForeground = (hwnd == ctx->foreground);
    ctx->list->push_back(std::move(info));
    return TRUE;
}

bool isHiddenShowUnsafeApp(const QString& procLower)
{
    // 1:1 原版 win32-bridge.cs IsHiddenShowUnsafeApp：
    // 这些托盘软件缩进托盘（vis=False）后，外部强行 ShowWindow(SW_SHOW) 打不开或只拉出残缺窗，必须走热键或 UIA 点托盘图标
    static const QSet<QString> kUnsafe = {
        QStringLiteral("wegame"), QStringLiteral("tgp_daemon"), QStringLiteral("gameviewer"),
        QStringLiteral("steam"), QStringLiteral("qq"), QStringLiteral("tim"),
        QStringLiteral("weixin"), QStringLiteral("wechat"), QStringLiteral("wxwork"),
        QStringLiteral("cloudmusic"), QStringLiteral("qqmusic"), QStringLiteral("douyin"),
        QStringLiteral("feishu"), QStringLiteral("dingtalk"), QStringLiteral("huya"),
        QStringLiteral("leigod"), QStringLiteral("todesk"), QStringLiteral("clash-verge"),
    };
    return kUnsafe.contains(procLower);
}

void sendThreeKeyCombo(WORD k1, WORD k2, WORD k3)
{
    INPUT in[6]{};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = k1;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = k2;
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = k3;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = k3; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    in[4].type = INPUT_KEYBOARD; in[4].ki.wVk = k2; in[4].ki.dwFlags = KEYEVENTF_KEYUP;
    in[5].type = INPUT_KEYBOARD; in[5].ki.wVk = k1; in[5].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(6, in, sizeof(INPUT));
}

// 1:1 原版 win32-bridge.cs TryInvokeTrayIconByUia：通过 Windows UI Automation 点击系统托盘区里的应用图标
bool tryInvokeTrayIconByUia(const QString& appName, const QString& procName)
{
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = SUCCEEDED(hrCo);

    bool invoked = false;
    IUIAutomation* uia = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IUIAutomation, reinterpret_cast<void**>(&uia)))
        && uia) {
        const HWND roots[] = {
            FindWindowW(L"Shell_TrayWnd", nullptr),
            FindWindowW(L"NotifyIconOverflowWindow", nullptr),
            FindWindowW(L"TopLevelWindowForOverflowXamlIsland", nullptr),
        };

        VARIANT varBtn;
        VariantInit(&varBtn);
        varBtn.vt = VT_I4;
        varBtn.lVal = UIA_ButtonControlTypeId;
        IUIAutomationCondition* btnCond = nullptr;
        uia->CreatePropertyCondition(UIA_ControlTypePropertyId, varBtn, &btnCond);

        if (btnCond) {
            for (HWND rootHwnd : roots) {
                if (!rootHwnd || invoked) {
                    continue;
                }
                IUIAutomationElement* rootEl = nullptr;
                if (FAILED(uia->ElementFromHandle(rootHwnd, &rootEl)) || !rootEl) {
                    continue;
                }
                IUIAutomationElementArray* arr = nullptr;
                if (SUCCEEDED(rootEl->FindAll(TreeScope_Descendants, btnCond, &arr)) && arr) {
                    int count = 0;
                    arr->get_Length(&count);
                    for (int i = 0; i < count && !invoked; ++i) {
                        IUIAutomationElement* btn = nullptr;
                        if (FAILED(arr->GetElement(i, &btn)) || !btn) {
                            continue;
                        }
                        BSTR bName = nullptr;
                        if (SUCCEEDED(btn->get_CurrentName(&bName)) && bName) {
                            const QString bn = QString::fromWCharArray(bName);
                            SysFreeString(bName);
                            const bool match = (!appName.isEmpty() && bn.contains(appName, Qt::CaseInsensitive))
                                || (!procName.isEmpty() && bn.contains(procName, Qt::CaseInsensitive))
                                || ((procName == QLatin1String("weixin") || procName == QLatin1String("wechat"))
                                    && (bn.contains(QStringLiteral("微信")) || bn.contains(QLatin1String("WeChat"), Qt::CaseInsensitive)
                                        || bn.contains(QLatin1String("Weixin"), Qt::CaseInsensitive)));
                            if (match) {
                                IUIAutomationInvokePattern* inv = nullptr;
                                if (SUCCEEDED(btn->GetCurrentPatternAs(UIA_InvokePatternId,
                                                                       IID_IUIAutomationInvokePattern,
                                                                       reinterpret_cast<void**>(&inv)))
                                    && inv) {
                                    invoked = SUCCEEDED(inv->Invoke());
                                    inv->Release();
                                }
                            }
                        }
                        btn->Release();
                    }
                    arr->Release();
                }
                rootEl->Release();
            }
            btnCond->Release();
        }
        uia->Release();
    }

    if (needUninit) {
        CoUninitialize();
    }
    return invoked;
}

} // namespace
#endif

namespace macglass {

WindowManager::WindowManager(QObject* parent)
    : QObject(parent)
{
}

QVector<NativeWindowInfo> WindowManager::enumerateWindows() const
{
    QVector<NativeWindowInfo> result;
#ifdef _WIN32
    EnumContext ctx;
    ctx.list = &result;
    ctx.selfPid = GetCurrentProcessId();
    ctx.foreground = GetForegroundWindow();
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&ctx));
#endif
    return result;
}

bool WindowManager::focusWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }

    if (IsIconic(hwnd)) {
        // 对微信/Electron 等自绘标题栏窗口，先发 SC_RESTORE 再 ShowWindowAsync(SW_RESTORE) 并短暂等待异步还原生效
        DWORD_PTR res = 0;
        SendMessageTimeoutW(hwnd, WM_SYSCOMMAND, SC_RESTORE, 0, SMTO_ABORTIFHUNG, 250, &res);
        ShowWindowAsync(hwnd, SW_RESTORE);
        for (int wi = 0; wi < 15 && IsIconic(hwnd); ++wi) {
            Sleep(10);
        }
    } else if (!IsWindowVisible(hwnd)) {
        ShowWindowAsync(hwnd, SW_SHOW);
        for (int wi = 0; wi < 10 && !IsWindowVisible(hwnd); ++wi) {
            Sleep(10);
        }
    }

    // 解除 Windows 前台锁限制：AttachThreadInput + 轻触 Alt 键
    AllowSetForegroundWindow(ASFW_ANY);
    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != curThread) {
        attached = AttachThreadInput(curThread, fgThread, TRUE) != FALSE;
    }

    BringWindowToTop(hwnd);
    bool ok = SetForegroundWindow(hwnd) != FALSE;
    if (!ok) {
        keybd_event(VK_MENU, 0, KEYEVENTF_EXTENDEDKEY, 0);
        keybd_event(VK_MENU, 0, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
        ok = SetForegroundWindow(hwnd) != FALSE;
    }
    if (attached) {
        AttachThreadInput(curThread, fgThread, FALSE);
    }

    // 微信 (Weixin / WeChat) 兜底：若仍处于最小化或隐藏状态，发 Ctrl+Alt+W 唤醒
    if (IsIconic(hwnd) || !IsWindowVisible(hwnd)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        const QString proc = QFileInfo(queryProcessPath(pid)).completeBaseName().toLower();
        if (proc == QLatin1String("weixin") || proc == QLatin1String("wechat")) {
            keybd_event(VK_CONTROL, 0, 0, 0);
            keybd_event(VK_MENU, 0, 0, 0);
            keybd_event('W', 0, 0, 0);
            keybd_event('W', 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
            ok = true;
        }
    }
    return ok;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

bool WindowManager::wakeAppByProcess(const QString& processName, const QString& appName) const
{
#ifdef _WIN32
    const QString target = processName.trimmed().toLower();
    if (target.isEmpty()) {
        return false;
    }
    const bool isWeChat = (target == QLatin1String("weixin") || target == QLatin1String("wechat"));

    struct SearchCtx {
        QString target;
        bool isWeChat = false;
        HWND bestVisible = nullptr;
        HWND bestHidden = nullptr;
        int bestHiddenArea = 0;
    } ctx{target, isWeChat, nullptr, nullptr, 0};

    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<SearchCtx*>(lp);
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == 0 || pid == GetCurrentProcessId()) {
                return TRUE;
            }
            const QString exe = queryProcessPath(pid);
            const QString proc = QFileInfo(exe).completeBaseName().toLower();
            const bool match = (proc == c->target)
                || (c->isWeChat && (proc == QLatin1String("weixin") || proc == QLatin1String("wechat")));
            if (!match) {
                return TRUE;
            }

            wchar_t titleBuf[256] = {};
            const int tLen = GetWindowTextW(hwnd, titleBuf, static_cast<int>(std::size(titleBuf)));
            if (tLen <= 0) {
                return TRUE;
            }
            const QString title = QString::fromWCharArray(titleBuf, tLen).trimmed();
            if (title.isEmpty()
                || title.contains(QLatin1String("MessageWindow"), Qt::CaseInsensitive)
                || title.compare(QLatin1String("Default IME"), Qt::CaseInsensitive) == 0
                || title.compare(QLatin1String("MSCTFIME UI"), Qt::CaseInsensitive) == 0) {
                return TRUE;
            }

            wchar_t clsBuf[128] = {};
            GetClassNameW(hwnd, clsBuf, static_cast<int>(std::size(clsBuf)));
            const QString cls = QString::fromWCharArray(clsBuf);
            if (cls.contains(QLatin1String("TrayIcon"), Qt::CaseInsensitive)
                || cls.contains(QLatin1String("MessageWindow"), Qt::CaseInsensitive)) {
                return TRUE;
            }

            const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
                return TRUE;
            }

            if (IsWindowVisible(hwnd)) {
                if (!c->bestVisible) {
                    c->bestVisible = hwnd;
                }
                return TRUE;
            }

            RECT rc{};
            if (GetWindowRect(hwnd, &rc)) {
                const int w = rc.right - rc.left;
                const int h = rc.bottom - rc.top;
                if (w >= 240 && h >= 180) {
                    const int area = w * h;
                    if (area > c->bestHiddenArea) {
                        c->bestHidden = hwnd;
                        c->bestHiddenArea = area;
                    }
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));

    // Tier 1: 已有可见或最小化主窗口 → 直接还原置前
    if (ctx.bestVisible) {
        return focusWindow(reinterpret_cast<quint64>(ctx.bestVisible));
    }

    // 非托盘隐藏受限应用，有隐藏主窗口时可直接 SW_SHOW
    if (ctx.bestHidden && !isHiddenShowUnsafeApp(target)) {
        if (focusWindow(reinterpret_cast<quint64>(ctx.bestHidden))) {
            return true;
        }
    }

    // Tier 2 (1:1 原版 WakeApp): 微信已登录但藏进托盘 → 发 SendInput(Ctrl+Alt+W) 并检查主窗是否出现
    if (isWeChat) {
        sendThreeKeyCombo(VK_CONTROL, VK_MENU, 'W');
        if (ctx.bestHidden) {
            for (int i = 0; i < 18; ++i) {
                if (IsWindowVisible(ctx.bestHidden) && !IsIconic(ctx.bestHidden)) {
                    focusWindow(reinterpret_cast<quint64>(ctx.bestHidden));
                    return true;
                }
                Sleep(15);
            }
        }
    }

    // Tier 3 (1:1 原版 WakeApp TryInvokeTrayIconByUia): 直接通过 UI Automation 点击系统托盘区里的图标
    if (tryInvokeTrayIconByUia(appName, target)) {
        if (ctx.bestHidden) {
            for (int i = 0; i < 20; ++i) {
                if (IsWindowVisible(ctx.bestHidden) && !IsIconic(ctx.bestHidden)) {
                    focusWindow(reinterpret_cast<quint64>(ctx.bestHidden));
                    break;
                }
                Sleep(20);
            }
        }
        return true;
    }

    return false;
#else
    Q_UNUSED(processName);
    Q_UNUSED(appName);
    return false;
#endif
}

bool WindowManager::minimizeWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }
    return ShowWindowAsync(hwnd, SW_MINIMIZE) != FALSE;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

bool WindowManager::closeWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }
    return PostMessageW(hwnd, WM_CLOSE, 0, 0) != FALSE;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

#ifdef _WIN32
static bool shellExecuteTarget(const QString& target, const QString& arguments = QString())
{
    const std::wstring wTarget = target.toStdWString();
    const std::wstring wArgs = arguments.toStdWString();
    const wchar_t* params = wArgs.empty() ? nullptr : wArgs.c_str();
    // 优先传 nullptr 走系统默认动词，兼容 UWP 关联文件（如 .jpg/.jpeg 照片应用）与常规 .exe / 文件夹 / URI
    HINSTANCE res = ShellExecuteW(nullptr, nullptr, wTarget.c_str(), params, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<intptr_t>(res) <= 32) {
        res = ShellExecuteW(nullptr, L"open", wTarget.c_str(), params, nullptr, SW_SHOWNORMAL);
    }
    return reinterpret_cast<intptr_t>(res) > 32;
}

static QString resolveShortcutTarget(const QString& lnkPath)
{
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(comHr);
    QString resolved;
    IShellLinkW* shellLink = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IShellLinkW, reinterpret_cast<void**>(&shellLink)))
        && shellLink) {
        IPersistFile* persistFile = nullptr;
        if (SUCCEEDED(shellLink->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persistFile)))
            && persistFile) {
            const std::wstring wLnk = QDir::toNativeSeparators(lnkPath).toStdWString();
            if (SUCCEEDED(persistFile->Load(wLnk.c_str(), STGM_READ))) {
                wchar_t buf[MAX_PATH * 2] = {};
                if (SUCCEEDED(shellLink->GetPath(buf, static_cast<int>(std::size(buf)), nullptr, 0))
                    && buf[0] != L'\0') {
                    const QString candidate = QString::fromWCharArray(buf);
                    if (QFileInfo::exists(candidate)) {
                        resolved = QDir::toNativeSeparators(candidate);
                    }
                }
            }
            persistFile->Release();
        }
        shellLink->Release();
    }
    if (needUninit) {
        CoUninitialize();
    }
    return resolved;
}

static QString findWindowsTerminalExe()
{
    // 1. Store / MSIX 应用执行别名
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        const QString wtAlias = QDir(localAppData).filePath(QStringLiteral("Microsoft/WindowsApps/wt.exe"));
        if (QFileInfo::exists(wtAlias)) {
            return QDir::toNativeSeparators(wtAlias);
        }
    }

    // 2. 注册表 App Paths (HKCU / HKLM)
    const QStringList regKeys = {
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\wt.exe"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\wt.exe"),
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\WindowsTerminal.exe"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\WindowsTerminal.exe"),
    };
    for (const QString& key : regKeys) {
        QSettings reg(key, QSettings::NativeFormat);
        const QString val = reg.value(QStringLiteral("Default")).toString().trimmed();
        if (!val.isEmpty() && QFileInfo::exists(val)) {
            return QDir::toNativeSeparators(val);
        }
    }

    // 3. 桌面与开始菜单快捷方式（兼容绿色版 / 自定义目录安装的 Windows Terminal）
    QStringList searchDirs;
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (!desktop.isEmpty()) {
        searchDirs.push_back(desktop);
    }
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        searchDirs.push_back(QDir(appData).filePath(QStringLiteral("Microsoft/Windows/Start Menu/Programs")));
    }
    const QString programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty()) {
        searchDirs.push_back(QDir(programData).filePath(QStringLiteral("Microsoft/Windows/Start Menu/Programs")));
    }

    QString fallbackWtExe;
    for (const QString& root : searchDirs) {
        if (!QFileInfo::exists(root)) {
            continue;
        }
        QDirIterator it(root, QStringList{QStringLiteral("*.lnk")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString lnk = it.next();
            const QString baseName = QFileInfo(lnk).completeBaseName().toLower();
            if (!baseName.contains(QLatin1String("terminal"))
                && baseName != QLatin1String("wt")
                && !baseName.contains(QStringLiteral("终端"))) {
                continue;
            }
            const QString target = resolveShortcutTarget(lnk);
            if (target.isEmpty()) {
                continue;
            }
            const QString exeName = QFileInfo(target).fileName().toLower();
            if (exeName == QLatin1String("wt.exe")) {
                return target;
            }
            if (exeName == QLatin1String("windowsterminal.exe") && fallbackWtExe.isEmpty()) {
                const QString siblingWt = QDir(QFileInfo(target).absolutePath()).filePath(QStringLiteral("wt.exe"));
                fallbackWtExe = QFileInfo::exists(siblingWt)
                    ? QDir::toNativeSeparators(siblingWt)
                    : target;
            }
        }
    }
    return fallbackWtExe;
}
static bool isWindowsTerminalTarget(const QString& trimmed)
{
    return trimmed.compare(QLatin1String("wt"), Qt::CaseInsensitive) == 0
        || trimmed.compare(QLatin1String("wt.exe"), Qt::CaseInsensitive) == 0;
}

static QString& cachedWindowsTerminalSlot()
{
    static bool s_initialized = false;
    static QString s_cached;
    if (!s_initialized) {
        s_initialized = true;
        QSettings settings(QStringLiteral("MacGlass"), QStringLiteral("MacGlass"));
        s_cached = settings.value(QStringLiteral("cachedWindowsTerminalPath")).toString().trimmed();
    }
    return s_cached;
}

static void saveCachedWindowsTerminalExe(const QString& path)
{
    QSettings settings(QStringLiteral("MacGlass"), QStringLiteral("MacGlass"));
    if (path.isEmpty()) {
        settings.remove(QStringLiteral("cachedWindowsTerminalPath"));
    } else {
        settings.setValue(QStringLiteral("cachedWindowsTerminalPath"), path);
    }
}

static bool launchWindowsTerminal(const QString& target, const QString& arguments, bool allowShellFallback)
{
    // 1. 优先复用上次启动成功记录的路径（跳过扫描）；若路径失效则清空缓存重新检测
    QString& cached = cachedWindowsTerminalSlot();
    if (!cached.isEmpty()) {
        if (QFileInfo::exists(cached) && shellExecuteTarget(cached, arguments)) {
            return true;
        }
        cached.clear();
        saveCachedWindowsTerminalExe(QString());
    }

    // 2. 尝试系统默认 PATH / App Paths 直接启动 wt
    if (shellExecuteTarget(target, arguments)) {
        return true;
    }

    // 3. 扫描 WindowsApps / 注册表 App Paths / 桌面与开始菜单快捷方式，成功后写入缓存
    const QString wtExe = findWindowsTerminalExe();
    if (!wtExe.isEmpty() && shellExecuteTarget(wtExe, arguments)) {
        cached = wtExe;
        saveCachedWindowsTerminalExe(wtExe);
        return true;
    }

    // 4. 确实未安装 Windows Terminal 时回退到系统内置终端
    if (allowShellFallback) {
        const QStringList fallbacks = {
            QStringLiteral("pwsh.exe"),
            QStringLiteral("powershell.exe"),
            QStringLiteral("cmd.exe"),
        };
        for (const QString& fb : fallbacks) {
            if (shellExecuteTarget(fb, arguments)) {
                return true;
            }
        }
    }
    return false;
}
#endif

bool WindowManager::launchTarget(const QString& target) const
{
#ifdef _WIN32
    const QString trimmed = target.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("__"))) {
        return false;
    }
    if (isWindowsTerminalTarget(trimmed)) {
        return launchWindowsTerminal(trimmed, QString(), true);
    }
    return shellExecuteTarget(trimmed);
#else
    Q_UNUSED(target);
    return false;
#endif
}

bool WindowManager::launchWithArgs(const QString& target, const QString& arguments) const
{
#ifdef _WIN32
    const QString trimmed = target.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("__"))) {
        return false;
    }
    if (isWindowsTerminalTarget(trimmed)) {
        return launchWindowsTerminal(trimmed, arguments, false);
    }
    const std::wstring wTarget = trimmed.toStdWString();
    const std::wstring wArgs = arguments.toStdWString();
    const wchar_t* params = wArgs.empty() ? nullptr : wArgs.c_str();
    HINSTANCE res = ShellExecuteW(nullptr, L"open", wTarget.c_str(), params, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<intptr_t>(res) <= 32) {
        res = ShellExecuteW(nullptr, nullptr, wTarget.c_str(), params, nullptr, SW_SHOWNORMAL);
    }
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    Q_UNUSED(target);
    Q_UNUSED(arguments);
    return false;
#endif
}

bool WindowManager::openDownloadsFolder() const
{
    const QString dl = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return launchTarget(dl);
}

bool WindowManager::openPath(const QString& path) const
{
    return launchTarget(path);
}

bool WindowManager::revealInExplorer(const QString& path) const
{
#ifdef _WIN32
    if (path.isEmpty()) {
        return false;
    }
    const QString nativePath = QDir::toNativeSeparators(path);
    const std::wstring params = (QStringLiteral("/select,\"%1\"").arg(nativePath)).toStdWString();
    HINSTANCE res = ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    Q_UNUSED(path);
    return false;
#endif
}

bool WindowManager::openRecycleBin() const
{
    return launchTarget(QStringLiteral("shell:RecycleBinFolder"));
}

bool WindowManager::emptyRecycleBin() const
{
#ifdef _WIN32
    const HRESULT hr = SHEmptyRecycleBinW(nullptr, nullptr, 0);
    return SUCCEEDED(hr);
#else
    return false;
#endif
}

qint64 WindowManager::recycleBinItemCount() const
{
#ifdef _WIN32
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &info))) {
        return static_cast<qint64>(info.i64NumItems);
    }
#endif
    return 0;
}

bool WindowManager::isForegroundFullscreen() const
{
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) {
        return false;
    }
    wchar_t className[128] = {};
    GetClassNameW(fg, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")) {
        return false;
    }

    // 1. 普通窗口最大化（IsZoomed）
    if (IsZoomed(fg)) {
        return true;
    }

    // 2. 无边框真全屏（游戏、F11 视频等）
    return isForegroundTrueFullscreen();
#else
    return false;
#endif
}

bool WindowManager::isForegroundTrueFullscreen() const
{
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) {
        return false;
    }
    wchar_t className[128] = {};
    GetClassNameW(fg, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")) {
        return false;
    }

    RECT rc{};
    if (!GetWindowRect(fg, &rc)) {
        return false;
    }
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }
    return rc.left <= mi.rcMonitor.left + 2
        && rc.top <= mi.rcMonitor.top + 2
        && rc.right >= mi.rcMonitor.right - 2
        && rc.bottom >= mi.rcMonitor.bottom - 2;
#else
    return false;
#endif
}

} // namespace macglass
