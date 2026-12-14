#include "modules/island/IslandController.h"

#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#endif

namespace macglass {

IslandController::IslandController(QString smtcScriptPath, WindowManager* windowManager, QObject* parent)
    : QObject(parent)
    , m_smtcScriptPath(std::move(smtcScriptPath))
    , m_windowManager(windowManager)
{
    // 1. SMTC 常驻轮询（每 2 秒读一次，单进程常驻几乎 0 CPU）
    connect(&m_smtcProc, &QProcess::readyReadStandardOutput, this, &IslandController::onSmtcStdout);
    m_smtcTimer.setInterval(2000);
    connect(&m_smtcTimer, &QTimer::timeout, this, &IslandController::pollSmtc);
    startSmtcLoop();
    m_smtcTimer.start();

    // 2. 番茄钟每秒步进
    m_pomoTimer.setInterval(1000);
    connect(&m_pomoTimer, &QTimer::timeout, this, &IslandController::onPomoTick);

    // 3. 系统音量 HUD 监测（250ms 轻量轮询 COM Core Audio）
    m_volTimer.setInterval(250);
    connect(&m_volTimer, &QTimer::timeout, this, &IslandController::pollSystemVolume);
    m_volTimer.start();

    m_hudHideTimer.setSingleShot(true);
    m_hudHideTimer.setInterval(2000);
    connect(&m_hudHideTimer, &QTimer::timeout, this, [this]() {
        if (m_hudVisible) {
            m_hudVisible = false;
            emit hudChanged();
        }
    });

    // 4. 临时提示自动收起定时器
    m_alertTimer.setSingleShot(true);
    m_alertTimer.setInterval(4500);
    connect(&m_alertTimer, &QTimer::timeout, this, &IslandController::dismissAlert);

    // 5. 本地 AI 通知 HTTP 接口：POST http://127.0.0.1:43821/notify/<source>
    startNotifyServer();
}

IslandController::~IslandController()
{
    if (m_smtcProc.state() != QProcess::NotRunning) {
        m_smtcProc.closeWriteChannel();
        if (!m_smtcProc.waitForFinished(600)) {
            m_smtcProc.kill();
            m_smtcProc.waitForFinished(400);
        }
    }
    m_notifyServer.close();
}

void IslandController::startSmtcLoop()
{
    if (m_smtcScriptPath.isEmpty() || !QFileInfo::exists(m_smtcScriptPath)) {
        return;
    }
    if (m_smtcProc.state() != QProcess::NotRunning) {
        return;
    }
    m_smtcBuf.clear();
    m_smtcProc.setProgram(QStringLiteral("powershell.exe"));
    m_smtcProc.setArguments({
        QStringLiteral("-NoProfile"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
        QStringLiteral("-File"), m_smtcScriptPath,
        QStringLiteral("-Loop")
    });
    m_smtcProc.start(QIODevice::ReadWrite);
}

void IslandController::pollSmtc()
{
    if (m_smtcScriptPath.isEmpty()) {
        return;
    }
    if (m_smtcProc.state() == QProcess::NotRunning) {
        startSmtcLoop();
        return;
    }
    if (m_smtcProc.state() == QProcess::Running) {
        m_smtcProc.write("\n");
    }
}

void IslandController::onSmtcStdout()
{
    m_smtcBuf.append(m_smtcProc.readAllStandardOutput());
    while (true) {
        const qsizetype nl = m_smtcBuf.indexOf('\n');
        if (nl < 0) {
            break;
        }
        const QByteArray line = m_smtcBuf.left(nl).trimmed();
        m_smtcBuf.remove(0, nl + 1);
        if (line.isEmpty() || !line.startsWith('{')) {
            continue;
        }
        try {
            const auto doc = nlohmann::json::parse(line.constData(), line.constData() + line.size());
            const bool nextHas = doc.value("hasSession", false);
            const bool nextPlaying = nextHas && doc.value("isPlaying", false);
            const QString nextTitle = nextHas ? QString::fromStdString(doc.value("title", "")) : QString();
            const QString nextArtist = nextHas ? QString::fromStdString(doc.value("artist", "")) : QString();
            const QString thumbPath = nextHas ? QString::fromStdString(doc.value("thumbnailPath", "")) : QString();
            const QString nextArtUrl = (!thumbPath.isEmpty() && QFileInfo::exists(thumbPath))
                ? QUrl::fromLocalFile(thumbPath).toString()
                : QString();
            const double nextPos = nextHas ? doc.value("position", 0.0) : 0.0;
            const double nextDur = nextHas ? doc.value("duration", 0.0) : 0.0;

            const bool changed = (nextHas != m_hasMedia) || (nextPlaying != m_mediaPlaying)
                || (nextTitle != m_mediaTitle) || (nextArtist != m_mediaArtist)
                || (nextArtUrl != m_mediaArtUrl)
                || (std::abs(nextPos - m_mediaPosition) >= 1.0)
                || (std::abs(nextDur - m_mediaDuration) >= 1.0);

            if (changed) {
                m_hasMedia = nextHas && !nextTitle.isEmpty();
                m_mediaPlaying = nextPlaying;
                m_mediaTitle = nextTitle;
                m_mediaArtist = nextArtist;
                m_mediaArtUrl = nextArtUrl;
                m_mediaPosition = nextPos;
                m_mediaDuration = nextDur;
                emit mediaChanged();
            }
        } catch (...) {
        }
    }
}

void IslandController::mediaPrev() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_PREV_TRACK, 0, 0, 0);
    keybd_event(VK_MEDIA_PREV_TRACK, 0, KEYEVENTF_KEYUP, 0);
#endif
}

void IslandController::mediaPlayPause() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, 0, 0);
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, KEYEVENTF_KEYUP, 0);
#endif
}

void IslandController::mediaNext() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_NEXT_TRACK, 0, 0, 0);
    keybd_event(VK_MEDIA_NEXT_TRACK, 0, KEYEVENTF_KEYUP, 0);
#endif
}

QString IslandController::pomoText() const
{
    const int sec = std::max(0, m_pomoSeconds);
    const int m = sec / 60;
    const int s = sec % 60;
    return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
}

double IslandController::pomoProgress() const
{
    if (m_pomoTotalSeconds <= 0) {
        return 0.0;
    }
    return std::clamp(1.0 - static_cast<double>(m_pomoSeconds) / static_cast<double>(m_pomoTotalSeconds), 0.0, 1.0);
}

void IslandController::togglePomo()
{
    if (m_pomoRunning) {
        m_pomoRunning = false;
        m_pomoTimer.stop();
    } else {
        if (m_pomoSeconds <= 0) {
            m_pomoSeconds = m_pomoTotalSeconds;
        }
        m_pomoRunning = true;
        m_pomoTimer.start();
    }
    emit pomoChanged();
}

void IslandController::resetPomo()
{
    m_pomoRunning = false;
    m_pomoTimer.stop();
    m_pomoSeconds = m_pomoTotalSeconds;
    emit pomoChanged();
}

void IslandController::setPomoPreset(int minutes, const QString& mode)
{
    m_pomoRunning = false;
    m_pomoTimer.stop();
    m_pomoMode = mode;
    m_pomoTotalSeconds = std::max(1, minutes) * 60;
    m_pomoSeconds = m_pomoTotalSeconds;
    emit pomoChanged();
}

void IslandController::onPomoTick()
{
    if (m_pomoSeconds > 0) {
        --m_pomoSeconds;
        emit pomoChanged();
    }
    if (m_pomoSeconds <= 0) {
        m_pomoRunning = false;
        m_pomoTimer.stop();
        emit pomoChanged();
        pushAlert(
            m_pomoMode == QLatin1String("focus") ? QStringLiteral("专注完成") : QStringLiteral("休息结束"),
            m_pomoMode == QLatin1String("focus") ? QStringLiteral("起来活动一下、喝口水吧") : QStringLiteral("准备开始下一轮专注"),
            QStringLiteral("#30D158"));
    }
}

bool IslandController::readMasterVolume(int& outPercent, bool& outMuted) const
{
#ifdef _WIN32
    static constexpr CLSID kClsidMMDeviceEnumerator = {
        0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}
    };
    static constexpr IID kIidMMDeviceEnumerator = {
        0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}
    };
    static constexpr IID kIidAudioEndpointVolume = {
        0x5CDF2C82, 0x841E, 0x4546, {0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A}
    };

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(comHr);
    bool ok = false;

    IMMDeviceEnumerator* enumerator = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                   kIidMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator)))
        && enumerator) {
        IMMDevice* device = nullptr;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) && device) {
            IAudioEndpointVolume* epVol = nullptr;
            if (SUCCEEDED(device->Activate(kIidAudioEndpointVolume, CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&epVol)))
                && epVol) {
                float scalar = 0.0f;
                BOOL muted = FALSE;
                if (SUCCEEDED(epVol->GetMasterVolumeLevelScalar(&scalar))
                    && SUCCEEDED(epVol->GetMute(&muted))) {
                    outPercent = std::clamp(static_cast<int>(std::lround(scalar * 100.0f)), 0, 100);
                    outMuted = (muted != FALSE);
                    ok = true;
                }
                epVol->Release();
            }
            device->Release();
        }
        enumerator->Release();
    }

    if (needUninit) {
        CoUninitialize();
    }
    return ok;
#else
    Q_UNUSED(outPercent);
    Q_UNUSED(outMuted);
    return false;
#endif
}

void IslandController::pollSystemVolume()
{
    int pct = 0;
    bool muted = false;
    if (!readMasterVolume(pct, muted)) {
        return;
    }
    if (!m_volInitialized) {
        m_volInitialized = true;
        m_lastVolPercent = pct;
        m_lastVolMuted = muted;
        return;
    }
    if (pct != m_lastVolPercent || muted != m_lastVolMuted) {
        m_lastVolPercent = pct;
        m_lastVolMuted = muted;
        m_hudLabel = muted ? QStringLiteral("已静音") : QStringLiteral("音量");
        m_hudValue = muted ? 0 : pct;
        m_hudMuted = muted;
        m_hudVisible = true;
        m_hudHideTimer.start();
        emit hudChanged();
    }
}

void IslandController::startNotifyServer()
{
    connect(&m_notifyServer, &QTcpServer::newConnection,
            this, &IslandController::onNotifyHttpConnection);
    m_notifyServer.listen(QHostAddress::LocalHost, 43821);
}

void IslandController::onNotifyHttpConnection()
{
    while (QTcpSocket* sock = m_notifyServer.nextPendingConnection()) {
        auto* buf = new QByteArray();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf]() {
            buf->append(sock->readAll());
            const qsizetype headerEnd = buf->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const QByteArray headerPart = buf->left(headerEnd);
            const QByteArray bodyPart = buf->mid(headerEnd + 4);

            // 检查 Content-Length 确保完整读完 body
            int contentLen = 0;
            for (const QByteArray& hline : headerPart.split('\n')) {
                if (hline.toLower().startsWith("content-length:")) {
                    contentLen = hline.mid(15).trimmed().toInt();
                    break;
                }
            }
            if (bodyPart.size() < contentLen) {
                return;
            }

            // 解析路径 /notify/<source>
            const QByteArray firstLine = headerPart.split('\n').value(0).trimmed();
            const QList<QByteArray> parts = firstLine.split(' ');
            const QString reqPath = parts.size() >= 2 ? QString::fromUtf8(parts[1]) : QString();
            QString source = QStringLiteral("通知");
            if (reqPath.startsWith(QLatin1String("/notify/"))) {
                source = QUrl::fromPercentEncoding(reqPath.mid(8).section(QLatin1Char('?'), 0, 0).toUtf8());
                if (source.isEmpty()) {
                    source = QStringLiteral("AI 助手");
                }
            }

            QString title = source;
            QString body;
            const QByteArray bodyClean = bodyPart.left(contentLen > 0 ? contentLen : bodyPart.size()).trimmed();
            if (!bodyClean.isEmpty()) {
                try {
                    const auto doc = nlohmann::json::parse(bodyClean.constData(), bodyClean.constData() + bodyClean.size());
                    if (doc.is_object()) {
                        if (doc.contains("title") && doc["title"].is_string()) {
                            title = QString::fromStdString(doc["title"].get<std::string>());
                        }
                        if (doc.contains("body") && doc["body"].is_string()) {
                            body = QString::fromStdString(doc["body"].get<std::string>());
                        } else if (doc.contains("message") && doc["message"].is_string()) {
                            body = QString::fromStdString(doc["message"].get<std::string>());
                        } else if (doc.contains("text") && doc["text"].is_string()) {
                            body = QString::fromStdString(doc["text"].get<std::string>());
                        }
                    } else {
                        body = QString::fromUtf8(bodyClean);
                    }
                } catch (...) {
                    body = QString::fromUtf8(bodyClean);
                }
            }
            if (body.isEmpty()) {
                body = QStringLiteral("任务已完成");
            }

            pushAlert(title, body, QStringLiteral("#0A84FF"));

            const QByteArray resp =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: application/json; charset=utf-8\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "Content-Length: 11\r\n"
                "Connection: close\r\n\r\n"
                "{\"ok\":true}";
            sock->write(resp);
            sock->flush();
            sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock, [sock, buf]() {
            delete buf;
            sock->deleteLater();
        });
    }
}

void IslandController::pushAlert(const QString& title, const QString& body, const QString& accent)
{
    m_alertQueue.enqueue(AlertItem{title, body, accent});
    if (!m_alertVisible) {
        showNextAlert();
    }
}

void IslandController::showNextAlert()
{
    if (m_alertQueue.isEmpty()) {
        if (m_alertVisible) {
            m_alertVisible = false;
            emit alertChanged();
        }
        return;
    }
    const AlertItem item = m_alertQueue.dequeue();
    m_alertTitle = item.title;
    m_alertBody = item.body;
    m_alertAccent = item.accent;
    m_alertVisible = true;
    m_alertTimer.start();
    emit alertChanged();
}

void IslandController::dismissAlert()
{
    m_alertTimer.stop();
    if (!m_alertQueue.isEmpty()) {
        showNextAlert();
        return;
    }
    if (m_alertVisible) {
        m_alertVisible = false;
        emit alertChanged();
    }
}

void IslandController::addShelfPath(const QString& rawPath)
{
    QString path = rawPath.trimmed();
    if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        path = QUrl(path).toLocalFile();
    }
    QFileInfo fi(path);
    if (!fi.exists()) {
        return;
    }
    const QString nativePath = QDir::toNativeSeparators(fi.absoluteFilePath());
    for (const auto& existing : m_shelfItems) {
        if (existing.toMap().value(QStringLiteral("path")).toString().compare(nativePath, Qt::CaseInsensitive) == 0) {
            return;
        }
    }

    const QByteArray b64 = nativePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QVariantMap item;
    item.insert(QStringLiteral("name"), fi.fileName());
    item.insert(QStringLiteral("path"), nativePath);
    item.insert(QStringLiteral("isDir"), fi.isDir());
    item.insert(QStringLiteral("iconUrl"),
                fi.isDir()
                    ? QStringLiteral("image://appicon/builtin/folder")
                    : QStringLiteral("image://appicon/file/%1").arg(QString::fromLatin1(b64)));
    m_shelfItems.prepend(std::move(item));
    emit shelfChanged();
    pushAlert(QStringLiteral("已暂存到文件架"), fi.fileName(), QStringLiteral("#30D158"));
}

void IslandController::removeShelfIndex(int index)
{
    if (index < 0 || index >= m_shelfItems.size()) {
        return;
    }
    m_shelfItems.removeAt(index);
    emit shelfChanged();
}

void IslandController::clearShelf()
{
    if (m_shelfItems.isEmpty()) {
        return;
    }
    m_shelfItems.clear();
    emit shelfChanged();
}

void IslandController::openShelfItem(const QString& path) const
{
    if (m_windowManager) {
        m_windowManager->openPath(path);
    }
}

void IslandController::revealShelfItem(const QString& path) const
{
    if (m_windowManager) {
        m_windowManager->revealInExplorer(path);
    }
}

} // namespace macglass
