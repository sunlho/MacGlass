#include "core/SingleInstanceGuard.h"

#include <QElapsedTimer>
#include <QLocalSocket>
#include <QThread>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

SingleInstanceGuard::SingleInstanceGuard(QString appKey, QObject* parent)
    : QObject(parent)
    , m_appKey(std::move(appKey))
    , m_serverName(QStringLiteral("%1.ipc").arg(m_appKey))
{
    connect(&m_server, &QLocalServer::newConnection,
            this, &SingleInstanceGuard::onNewConnection);
}

SingleInstanceGuard::~SingleInstanceGuard()
{
    release();
}

bool SingleInstanceGuard::tryLockOnce()
{
#ifdef _WIN32
    if (m_mutexHandle) {
        return true;
    }
    const std::wstring mutexName = (QStringLiteral("Local\\") + m_appKey).toStdWString();
    HANDLE handle = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    if (!handle) {
        return false;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(handle);
        return false;
    }
    m_mutexHandle = handle;
    return true;
#else
    return true;
#endif
}

bool SingleInstanceGuard::tryAcquire(int waitTimeoutMs)
{
    if (tryLockOnce()) {
        return true;
    }
    if (waitTimeoutMs <= 0) {
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < waitTimeoutMs) {
        QThread::msleep(300);
        if (tryLockOnce()) {
            return true;
        }
    }
    return false;
}

bool SingleInstanceGuard::startServer()
{
    if (m_server.isListening()) {
        return true;
    }
    // 清理上次异常退出可能遗留的命名管道
    QLocalServer::removeServer(m_serverName);
    return m_server.listen(m_serverName);
}

bool SingleInstanceGuard::notifyPrimaryInstance(const QStringList& args, int timeoutMs) const
{
    QLocalSocket socket;
    socket.connectToServer(m_serverName, QIODevice::WriteOnly);
    if (!socket.waitForConnected(timeoutMs)) {
        return false;
    }

    nlohmann::json payload = nlohmann::json::object();
    nlohmann::json arr = nlohmann::json::array();
    for (const QString& arg : args) {
        arr.push_back(arg.toStdString());
    }
    payload["type"] = "second-instance";
    payload["args"] = std::move(arr);

    const std::string data = payload.dump() + "\n";
    socket.write(data.data(), static_cast<qint64>(data.size()));
    socket.flush();
    socket.waitForBytesWritten(timeoutMs);
    socket.disconnectFromServer();
    return true;
}

void SingleInstanceGuard::release()
{
    if (m_server.isListening()) {
        m_server.close();
    }
#ifdef _WIN32
    if (m_mutexHandle) {
        CloseHandle(static_cast<HANDLE>(m_mutexHandle));
        m_mutexHandle = nullptr;
    }
#endif
}

void SingleInstanceGuard::onNewConnection()
{
    while (QLocalSocket* client = m_server.nextPendingConnection()) {
        connect(client, &QLocalSocket::readyRead, this, [this, client]() {
            if (!client->canReadLine()) {
                return;
            }
            const QByteArray line = client->readLine().trimmed();
            QStringList args;
            try {
                const auto doc = nlohmann::json::parse(line.constData(), line.constData() + line.size());
                if (doc.is_object() && doc.contains("args") && doc["args"].is_array()) {
                    for (const auto& item : doc["args"]) {
                        if (item.is_string()) {
                            args.append(QString::fromStdString(item.get<std::string>()));
                        }
                    }
                }
            } catch (...) {
                // 忽略格式异常的消息，仍按普通二次激活处理
            }
            emit secondInstanceActivated(args);
            client->disconnectFromServer();
        });
        connect(client, &QLocalSocket::disconnected, client, &QLocalSocket::deleteLater);
    }
}

} // namespace macglass
