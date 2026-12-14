#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>
#include <QStringList>

namespace macglass {

class SingleInstanceGuard : public QObject {
    Q_OBJECT

public:
    explicit SingleInstanceGuard(QString appKey, QObject* parent = nullptr);
    ~SingleInstanceGuard() override;

    // 尝试获取单实例锁；waitTimeoutMs > 0 时循环等待旧实例释放（如 --mg-after-update）
    bool tryAcquire(int waitTimeoutMs = 0);

    // 启动本地 IPC 服务，接收后续重复启动实例发来的激活通知
    bool startServer();

    // 当抢锁失败时，将当前启动参数通知给已运行的主实例
    bool notifyPrimaryInstance(const QStringList& args, int timeoutMs = 1500) const;

    void release();

signals:
    void secondInstanceActivated(const QStringList& args);

private slots:
    void onNewConnection();

private:
    bool tryLockOnce();

    QString m_appKey;
    QString m_serverName;
    QLocalServer m_server;
    void* m_mutexHandle = nullptr;
};

} // namespace macglass
