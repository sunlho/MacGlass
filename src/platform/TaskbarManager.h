#pragma once

#include <QObject>
#include <QTimer>

namespace macglass {

class TaskbarManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hidden READ isHidden NOTIFY hiddenChanged)

public:
    explicit TaskbarManager(QObject* parent = nullptr);
    ~TaskbarManager() override;

    bool isHidden() const { return m_hidden; }

    Q_INVOKABLE void setHidden(bool hide);
    Q_INVOKABLE void restore();

signals:
    void hiddenChanged();

private:
    void startGuard();
    void stopGuard();
    void rehookExplorer();
    void registerTopAppBar(int topReservePx);
    void unregisterTopAppBar();

    bool m_hidden = false;
    bool m_hadAutoHide = false;
    bool m_hasSavedWorkArea = false;
    int m_savedLeft = 0;
    int m_savedTop = 0;
    int m_savedRight = 0;
    int m_savedBottom = 0;

    void* m_topAppBarHwnd = nullptr;
    bool m_topAppBarRegistered = false;
    void* m_winEventHook = nullptr;
    unsigned long m_hookedPid = 0;
    QTimer m_guardTimer;
};

} // namespace macglass
