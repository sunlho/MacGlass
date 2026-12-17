#pragma once

#include <QObject>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

// 1:1 复刻原版「点按墙纸以显示桌面」（win32-bridge-reveal.cs + win32-bridge-desktopmouse.cs + main.js）：
// - 独立低级鼠标钩子线程监听桌面 SysListView32 空白处单击（不阻塞钩子、不拦截事件）
// - 独立工作线程按窗口各自 DPI 坐标上下文 + DwmFlush 逐帧将窗口推向对应屏幕边缘（多屏防串屏、居中轮流分流）
// - 顽固窗口（拖不走的）自动降级最小化并记录，再点桌面或切回前台窗口时平滑滑回原位
// - 状态持久化至 %TEMP%\macglass-reveal.txt（兼容原版格式），异常退出/崩溃重启后自动恢复
class DesktopRevealService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool revealed READ isRevealed NOTIFY revealedChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)

public:
    explicit DesktopRevealService(QObject* parent = nullptr);
    ~DesktopRevealService() override;

    void start();
    void stop();

    bool isRevealed() const { return m_revealed.load(std::memory_order_acquire); }
    bool isEnabled() const { return m_enabled.load(std::memory_order_acquire); }

    void setEnabled(bool enabled);
    void setSuppressed(bool suppressed);
    void setGameFullscreen(bool active);

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void revealOn();
    Q_INVOKABLE void revealOff();

    void onForegroundChanged(quint64 hwnd);

    // 崩溃紧急清理钩子调用：无动画同步把已推开的窗口放回原位
    static void restoreEmergency();

signals:
    void revealedChanged(bool revealed);
    void enabledChanged(bool enabled);

private:
#ifdef _WIN32
    enum class PendingAction {
        None,
        CheckClick,
        Toggle,
        RevealOn,
        RevealOff,
    };

    struct ClickCandidate {
        HWND listView = nullptr;
        POINT pt{0, 0};
        bool ownPopupAtDown = false;
    };

    void startHookThread();
    void stopHookThread();
    void hookThreadMain();
    void workerThreadMain();

    void enqueueAction(PendingAction action, const ClickCandidate* click = nullptr);
    bool interruptibleSleep(int ms, uint64_t expectedGen);
    bool isEmptyDesktopSpot(HWND lv, POINT screenPt);
    void cleanupRemoteBuffer();
    void setRevealedState(bool revealed);

    static LRESULT CALLBACK mouseHookProc(int code, WPARAM wParam, LPARAM lParam);
    static DesktopRevealService* s_instance;

    std::thread m_hookThread;
    std::atomic<DWORD> m_hookThreadId{0};
    HHOOK m_hook = nullptr;
    bool m_lArmed = false;
    bool m_lDownOwnPopup = false;
    HWND m_lDownLv = nullptr;
    POINT m_lDownPt{0, 0};
    DWORD m_lDownTime = 0;
    DWORD m_lastClickTime = 0;
    bool m_hasLastClick = false;

    std::thread m_workerThread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    PendingAction m_pending = PendingAction::None;
    ClickCandidate m_pendingClick{};
    bool m_stopWorker = false;

    DWORD m_remotePid = 0;
    HANDLE m_remoteProc = nullptr;
    void* m_remoteBuf = nullptr;
#endif

    std::atomic<bool> m_started{false};
    std::atomic<bool> m_enabled{true};
    std::atomic<bool> m_suppressed{false};
    std::atomic<bool> m_gameFullscreen{false};
    std::atomic<bool> m_revealed{false};
    std::atomic<uint64_t> m_generation{0};
};

} // namespace macglass
