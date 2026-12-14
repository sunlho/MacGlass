#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <functional>

namespace macglass {

class Win32BridgeClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(int openWindowCount READ openWindowCount NOTIFY openWindowCountChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)

public:
    using ResponseCallback = std::function<void(const QByteArray& jsonPayload)>;

    explicit Win32BridgeClient(QString bridgeExePath, QObject* parent = nullptr);
    ~Win32BridgeClient() override;

    bool isRunning() const;
    int openWindowCount() const;
    QString lastStatus() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void refreshWindows();

    void sendRequest(const QStringList& args, ResponseCallback callback);

signals:
    void runningChanged();
    void openWindowCountChanged();
    void lastStatusChanged();

private slots:
    void onReadyReadStdout();
    void onProcessStateChanged(QProcess::ProcessState state);

private:
    struct PendingRequest {
        QStringList args;
        ResponseCallback callback;
    };

    void pumpQueue();
    void setLastStatus(const QString& status);

    QString m_bridgeExePath;
    QProcess m_process;
    QByteArray m_stdoutBuffer;
    QQueue<PendingRequest> m_queue;
    bool m_inFlight = false;
    ResponseCallback m_currentCallback;
    int m_openWindowCount = 0;
    QString m_lastStatus;
};

} // namespace macglass
