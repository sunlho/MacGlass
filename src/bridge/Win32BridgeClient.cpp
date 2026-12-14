#include "bridge/Win32BridgeClient.h"

#include <QFileInfo>
#include <nlohmann/json.hpp>

namespace macglass {

namespace {
constexpr char kFrameDelimiter[] = "\x01" "END";
}

Win32BridgeClient::Win32BridgeClient(QString bridgeExePath, QObject* parent)
    : QObject(parent)
    , m_bridgeExePath(std::move(bridgeExePath))
{
    connect(&m_process, &QProcess::readyReadStandardOutput,
            this, &Win32BridgeClient::onReadyReadStdout);
    connect(&m_process, &QProcess::stateChanged,
            this, &Win32BridgeClient::onProcessStateChanged);
}

Win32BridgeClient::~Win32BridgeClient()
{
    stop();
}

bool Win32BridgeClient::isRunning() const
{
    return m_process.state() == QProcess::Running;
}

int Win32BridgeClient::openWindowCount() const
{
    return m_openWindowCount;
}

QString Win32BridgeClient::lastStatus() const
{
    return m_lastStatus;
}

void Win32BridgeClient::start()
{
    if (m_process.state() != QProcess::NotRunning) {
        return;
    }
    if (m_bridgeExePath.isEmpty() || !QFileInfo::exists(m_bridgeExePath)) {
        setLastStatus(QStringLiteral("未找到 services/win32-bridge.exe"));
        return;
    }

    m_stdoutBuffer.clear();
    m_process.setProgram(m_bridgeExePath);
    m_process.setArguments({QStringLiteral("serve")});
    m_process.start(QIODevice::ReadWrite);
    setLastStatus(QStringLiteral("正在启动 win32-bridge serve..."));
}

void Win32BridgeClient::stop()
{
    if (m_process.state() == QProcess::NotRunning) {
        return;
    }
    m_process.closeWriteChannel();
    if (!m_process.waitForFinished(1000)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void Win32BridgeClient::refreshWindows()
{
    sendRequest({QStringLiteral("windows")}, [this](const QByteArray& payload) {
        try {
            const auto doc = nlohmann::json::parse(payload.constData(), payload.constData() + payload.size());
            int count = 0;
            if (doc.is_array()) {
                count = static_cast<int>(doc.size());
            } else if (doc.is_object() && doc.contains("windows") && doc["windows"].is_array()) {
                count = static_cast<int>(doc["windows"].size());
            }
            if (m_openWindowCount != count) {
                m_openWindowCount = count;
                emit openWindowCountChanged();
            }
            setLastStatus(QStringLiteral("桥接正常 · 检测到 %1 个窗口").arg(count));
        } catch (const std::exception& e) {
            setLastStatus(QStringLiteral("JSON 解析失败: %1").arg(QString::fromUtf8(e.what())));
        }
    });
}

void Win32BridgeClient::sendRequest(const QStringList& args, ResponseCallback callback)
{
    m_queue.enqueue(PendingRequest{args, std::move(callback)});
    if (!isRunning()) {
        start();
    }
    pumpQueue();
}

void Win32BridgeClient::pumpQueue()
{
    if (m_inFlight || m_queue.isEmpty() || !isRunning()) {
        return;
    }

    const PendingRequest req = m_queue.dequeue();
    nlohmann::json arr = nlohmann::json::array();
    for (const QString& arg : req.args) {
        arr.push_back(arg.toStdString());
    }

    const std::string line = arr.dump() + "\n";
    m_inFlight = true;
    m_currentCallback = req.callback;
    m_process.write(line.data(), static_cast<qint64>(line.size()));
}

void Win32BridgeClient::onReadyReadStdout()
{
    m_stdoutBuffer.append(m_process.readAllStandardOutput());

    while (true) {
        const qsizetype idx = m_stdoutBuffer.indexOf(kFrameDelimiter);
        if (idx < 0) {
            break;
        }
        const QByteArray payload = m_stdoutBuffer.left(idx).trimmed();
        qsizetype nextPos = idx + static_cast<qsizetype>(sizeof(kFrameDelimiter) - 1);
        if (nextPos < m_stdoutBuffer.size() && m_stdoutBuffer.at(nextPos) == '\r') {
            ++nextPos;
        }
        if (nextPos < m_stdoutBuffer.size() && m_stdoutBuffer.at(nextPos) == '\n') {
            ++nextPos;
        }
        m_stdoutBuffer.remove(0, nextPos);

        m_inFlight = false;
        auto cb = std::move(m_currentCallback);
        m_currentCallback = nullptr;
        if (cb) {
            cb(payload);
        }
        pumpQueue();
    }
}

void Win32BridgeClient::onProcessStateChanged(QProcess::ProcessState state)
{
    emit runningChanged();
    if (state == QProcess::Running) {
        setLastStatus(QStringLiteral("win32-bridge 已连接"));
        pumpQueue();
    } else if (state == QProcess::NotRunning) {
        m_inFlight = false;
        m_currentCallback = nullptr;
    }
}

void Win32BridgeClient::setLastStatus(const QString& status)
{
    if (m_lastStatus == status) {
        return;
    }
    m_lastStatus = status;
    emit lastStatusChanged();
}

} // namespace macglass
