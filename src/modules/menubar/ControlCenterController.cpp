#include "modules/menubar/ControlCenterController.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QSvgRenderer>
#include <QVariantMap>

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace macglass {

namespace {

QString inferAudioKind(const QString& name)
{
    const QString lower = name.toLower();
    if (lower.contains(QLatin1String("headphone")) || lower.contains(QLatin1String("headset"))
        || lower.contains(QLatin1String("airpods")) || lower.contains(QLatin1String("buds"))
        || lower.contains(QLatin1String("耳机")) || lower.contains(QLatin1String("耳麦"))) {
        return QStringLiteral("headphones");
    }
    if (lower.contains(QLatin1String("display")) || lower.contains(QLatin1String("hdmi"))
        || lower.contains(QLatin1String("monitor")) || lower.contains(QLatin1String("显示器"))) {
        return QStringLiteral("display");
    }
    return QStringLiteral("speaker");
}

QString inferBtKind(const QString& name)
{
    const QString lower = name.toLower();
    if (lower.contains(QLatin1String("airpods")) || lower.contains(QLatin1String("buds"))
        || lower.contains(QLatin1String("headphone")) || lower.contains(QLatin1String("headset"))
        || lower.contains(QLatin1String("wh-")) || lower.contains(QLatin1String("wf-"))
        || lower.contains(QLatin1String("耳机")) || lower.contains(QLatin1String("耳麦"))) {
        return QStringLiteral("headphones");
    }
    if (lower.contains(QLatin1String("iphone")) || lower.contains(QLatin1String("phone"))
        || lower.contains(QLatin1String("pixel")) || lower.contains(QLatin1String("huawei"))
        || lower.contains(QLatin1String("xiaomi")) || lower.contains(QLatin1String("手机"))) {
        return QStringLiteral("phone");
    }
    return QStringLiteral("bluetooth");
}

QByteArray buildCcIconSvg(const QString& name, const QString& color)
{
    QString body;
    bool fillOnly = false;

    if (name == QLatin1String("wifi")) {
        body = QStringLiteral(
            "<path d='M2.6 9.3a13.6 13.6 0 0 1 18.8 0'/>"
            "<path d='M5.8 12.7a9 9 0 0 1 12.4 0'/>"
            "<path d='M9 16a4.4 4.4 0 0 1 6 0'/>"
            "<circle cx='12' cy='19.2' r='1.3' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("wifi2")) {
        body = QStringLiteral(
            "<path d='M2.6 9.3a13.6 13.6 0 0 1 18.8 0' opacity='0.3'/>"
            "<path d='M5.8 12.7a9 9 0 0 1 12.4 0'/>"
            "<path d='M9 16a4.4 4.4 0 0 1 6 0'/>"
            "<circle cx='12' cy='19.2' r='1.3' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("wifi1")) {
        body = QStringLiteral(
            "<path d='M2.6 9.3a13.6 13.6 0 0 1 18.8 0' opacity='0.3'/>"
            "<path d='M5.8 12.7a9 9 0 0 1 12.4 0' opacity='0.3'/>"
            "<path d='M9 16a4.4 4.4 0 0 1 6 0'/>"
            "<circle cx='12' cy='19.2' r='1.3' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("bluetooth")) {
        body = QStringLiteral("<path d='M6.8 7.6 17 16.4 12 20.8V3.2l5 4.4L6.8 16.4'/>");
    } else if (name == QLatin1String("airdrop")) {
        body = QStringLiteral(
            "<path d='M8.2 15.8a5.4 5.4 0 1 1 7.6 0'/>"
            "<path d='M5.3 18.7a9.5 9.5 0 1 1 13.4 0'/>"
            "<path d='M12 12.6 9.6 20h4.8z' fill='currentColor' stroke-width='1.2'/>");
    } else if (name == QLatin1String("moon")) {
        body = QStringLiteral("<path d='M19.6 14.6A8 8 0 0 1 9.4 4.4a8 8 0 1 0 10.2 10.2z' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("appearance")) {
        body = QStringLiteral("<circle cx='12' cy='12' r='8.2'/><path d='M12 3.8a8.2 8.2 0 0 1 0 16.4z' fill='currentColor'/>");
    } else if (name == QLatin1String("sun")) {
        body = QStringLiteral(
            "<circle cx='12' cy='12' r='3.6' fill='currentColor' stroke='none'/>"
            "<path d='M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M5.6 18.4 7 17M17 7l1.4-1.4'/>");
    } else if (name == QLatin1String("speaker")) {
        body = QStringLiteral(
            "<path d='M3.8 9.4h3.3L11.6 5.6v12.8L7.1 14.6H3.8z' fill='currentColor' stroke-width='1.4'/>"
            "<path d='M15.2 9.2a4 4 0 0 1 0 5.6'/><path d='M17.8 6.6a7.7 7.7 0 0 1 0 10.8'/>");
    } else if (name == QLatin1String("speakerLow")) {
        body = QStringLiteral(
            "<path d='M3.8 9.4h3.3L11.6 5.6v12.8L7.1 14.6H3.8z' fill='currentColor' stroke-width='1.4'/>"
            "<path d='M15.2 9.2a4 4 0 0 1 0 5.6'/>");
    } else if (name == QLatin1String("mute")) {
        body = QStringLiteral(
            "<path d='M3.8 9.4h3.3L11.6 5.6v12.8L7.1 14.6H3.8z' fill='currentColor' stroke-width='1.4'/>"
            "<path d='M15.4 9.4l5 5M20.4 9.4l-5 5'/>");
    } else if (name == QLatin1String("taskbar")) {
        body = QStringLiteral("<rect x='3' y='4.5' width='18' height='15' rx='3'/><path d='M3.5 15h17'/><path d='M8 17.3h8' stroke-width='1.6'/>");
    } else if (name == QLatin1String("dock")) {
        body = QStringLiteral("<rect x='3' y='4.5' width='18' height='15' rx='3'/><rect x='7' y='14.2' width='10' height='3' rx='1.5' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("power")) {
        body = QStringLiteral("<path d='M12 3.6v7.6'/><path d='M7.1 6.4a7.6 7.6 0 1 0 9.8 0'/>");
    } else if (name == QLatin1String("screenshot")) {
        body = QStringLiteral(
            "<path d='M4 8.5V6.5A2.5 2.5 0 0 1 6.5 4h2M15.5 4h2A2.5 2.5 0 0 1 20 6.5v2M20 15.5v2a2.5 2.5 0 0 1-2.5 2.5h-2M8.5 20h-2A2.5 2.5 0 0 1 4 17.5v-2'/>"
            "<circle cx='12' cy='12' r='3.2'/>");
    } else if (name == QLatin1String("launchpad")) {
        body = QStringLiteral(
            "<rect x='4' y='4' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='10' y='4' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='16' y='4' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='4' y='10' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='10' y='10' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='16' y='10' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='4' y='16' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='10' y='16' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>"
            "<rect x='16' y='16' width='4' height='4' rx='1' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("desktop")) {
        body = QStringLiteral("<rect x='3' y='4.5' width='18' height='14' rx='2.6'/><path d='M7.5 15.2h9'/>");
    } else if (name == QLatin1String("bolt")) {
        body = QStringLiteral("<path d='M13.2 2.8 5.6 13h5.6l-1 8.2L18.4 11h-5.6z' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("lock")) {
        body = QStringLiteral("<rect x='5' y='10.6' width='14' height='10' rx='2.6' fill='currentColor' stroke='none'/><path d='M8 10.6V8a4 4 0 0 1 8 0v2.6'/>");
    } else if (name == QLatin1String("lockSm")) {
        body = QStringLiteral("<rect x='6' y='11' width='12' height='9' rx='2.2' fill='currentColor' stroke='none'/><path d='M8.6 11V8.4a3.4 3.4 0 0 1 6.8 0V11'/>");
    } else if (name == QLatin1String("sleep")) {
        body = QStringLiteral("<path d='M18.5 14.5A7.5 7.5 0 0 1 9.5 5.5a7.5 7.5 0 1 0 9 9z'/><path d='M15 4h4l-4 4h4'/>");
    } else if (name == QLatin1String("gear")) {
        body = QStringLiteral(
            "<circle cx='12' cy='12' r='8.2' stroke-width='3.4' stroke-linecap='butt' stroke-dasharray='2.9 3.54'/>"
            "<circle cx='12' cy='12' r='5.6' stroke-width='2.4'/>"
            "<circle cx='12' cy='12' r='1.6' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("note")) {
        body = QStringLiteral("<path d='M9 18V5.5l11-2.3V15.6'/><circle cx='6.5' cy='18' r='2.6' fill='currentColor'/><circle cx='17.5' cy='15.6' r='2.6' fill='currentColor'/>");
    } else if (name == QLatin1String("prev")) {
        fillOnly = true;
        body = QStringLiteral("<path d='M11.4 6.2v11.6L3.2 12z'/><path d='M20.6 6.2v11.6L12.4 12z'/>");
    } else if (name == QLatin1String("next")) {
        fillOnly = true;
        body = QStringLiteral("<path d='M12.6 6.2v11.6L20.8 12z'/><path d='M3.4 6.2v11.6L11.6 12z'/>");
    } else if (name == QLatin1String("play")) {
        fillOnly = true;
        body = QStringLiteral("<path d='M7 4.6v14.8L19.4 12z'/>");
    } else if (name == QLatin1String("pause")) {
        fillOnly = true;
        body = QStringLiteral("<rect x='6' y='4.8' width='4.2' height='14.4' rx='1.2'/><rect x='13.8' y='4.8' width='4.2' height='14.4' rx='1.2'/>");
    } else if (name == QLatin1String("chev")) {
        body = QStringLiteral("<path d='m9 5 7 7-7 7'/>");
    } else if (name == QLatin1String("back")) {
        body = QStringLiteral("<path d='m15 5-7 7 7 7'/>");
    } else if (name == QLatin1String("headphones")) {
        body = QStringLiteral(
            "<path d='M4.2 15.5v-3.3a7.8 7.8 0 0 1 15.6 0v3.3'/>"
            "<rect x='3.4' y='13.6' width='4.4' height='6.6' rx='1.8' fill='currentColor' stroke='none'/>"
            "<rect x='16.2' y='13.6' width='4.4' height='6.6' rx='1.8' fill='currentColor' stroke='none'/>");
    } else if (name == QLatin1String("display")) {
        body = QStringLiteral("<rect x='3' y='4.5' width='18' height='12' rx='2.2'/><path d='M9 20h6M12 16.5V20'/>");
    } else if (name == QLatin1String("phone")) {
        body = QStringLiteral("<rect x='7' y='2.8' width='10' height='18.4' rx='2.6'/><path d='M10.6 5.4h2.8'/>");
    } else if (name == QLatin1String("check")) {
        body = QStringLiteral("<path d='m5 12.5 4.4 4.4L19 7.4' stroke-width='2.4'/>");
    }

    const QString attrs = fillOnly
        ? QStringLiteral("fill='%1' stroke='none'").arg(color)
        : QStringLiteral("fill='none' stroke='%1' stroke-width='2' stroke-linecap='round' stroke-linejoin='round' color='%1'").arg(color);

    return QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' %1>%2</svg>")
        .arg(attrs, body)
        .toUtf8();
}

} // namespace

ControlCenterController::ControlCenterController(QString bridgeExePath, QObject* parent)
    : QObject(parent)
    , m_bridgeExePath(std::move(bridgeExePath))
{
    m_perfTrimResetTimer.setSingleShot(true);
    m_perfTrimResetTimer.setInterval(3000);
    connect(&m_perfTrimResetTimer, &QTimer::timeout, this, [this]() {
        m_perfTrimDone = false;
        m_perfTrimText = QStringLiteral("整理内存");
        emit perfChanged();
    });
}

void ControlCenterController::runBridge(const QStringList& args,
                                        std::function<void(const QByteArray&)> onDone,
                                        const QByteArray& stdinPayload)
{
    if (m_bridgeExePath.isEmpty()) {
        if (onDone) {
            onDone({});
        }
        return;
    }

    auto* proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [proc, onDone = std::move(onDone)](int, QProcess::ExitStatus) {
                const QByteArray out = proc->readAllStandardOutput().trimmed();
                proc->deleteLater();
                if (onDone) {
                    onDone(out);
                }
            });
    connect(proc, &QProcess::errorOccurred, this, [proc](QProcess::ProcessError) {
        if (proc->state() == QProcess::NotRunning) {
            proc->deleteLater();
        }
    });

    proc->start(m_bridgeExePath, args);
    if (!stdinPayload.isEmpty()) {
        proc->write(stdinPayload);
        proc->write("\n");
        proc->closeWriteChannel();
    } else {
        proc->closeWriteChannel();
    }
}

void ControlCenterController::refreshOnOpen()
{
    // 1. 音量
    runBridge({QStringLiteral("volume-get")}, [this](const QByteArray& out) {
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.contains(QStringLiteral("volume"))) {
            const int v = std::clamp(obj.value(QStringLiteral("volume")).toInt(m_volume), 0, 100);
            const bool m = obj.value(QStringLiteral("muted")).toBool(m_muted);
            if (v != m_volume || m != m_muted) {
                m_volume = v;
                m_muted = m;
                emit volumeChanged();
            }
        }
    });

    // 2. 亮度
    runBridge({QStringLiteral("brightness-get")}, [this](const QByteArray& out) {
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.contains(QStringLiteral("supported"))) {
            const bool sup = obj.value(QStringLiteral("supported")).toBool(false);
            const int b = std::clamp(obj.value(QStringLiteral("brightness")).toInt(m_brightness), 0, 100);
            if (sup != m_brightnessSupported || b != m_brightness) {
                m_brightnessSupported = sup;
                m_brightness = b;
                emit brightnessChanged();
            }
        }
    });

    // 3. 网络与蓝牙概览
    runBridge({QStringLiteral("system-info")}, [this](const QByteArray& out) {
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.isEmpty()) {
            return;
        }
        bool changed = false;
        if (obj.contains(QStringLiteral("hasWifi"))) {
            const bool hw = obj.value(QStringLiteral("hasWifi")).toBool(true);
            if (hw != m_hasWifi) { m_hasWifi = hw; changed = true; }
        }
        if (obj.contains(QStringLiteral("wifi"))) {
            const bool w = obj.value(QStringLiteral("wifi")).toBool(false);
            if (w != m_wifiOn) { m_wifiOn = w; changed = true; }
        }
        if (obj.contains(QStringLiteral("wifiName"))) {
            const QString wn = obj.value(QStringLiteral("wifiName")).toString().trimmed();
            if (wn != m_wifiName) { m_wifiName = wn; changed = true; }
        }
        if (obj.contains(QStringLiteral("hasBluetooth"))) {
            const bool hb = obj.value(QStringLiteral("hasBluetooth")).toBool(true);
            if (hb != m_hasBluetooth) { m_hasBluetooth = hb; changed = true; }
        }
        if (obj.contains(QStringLiteral("bluetooth"))) {
            const bool bt = obj.value(QStringLiteral("bluetooth")).toBool(false);
            if (bt != m_bluetoothOn) { m_bluetoothOn = bt; changed = true; }
        }
        if (changed) {
            emit connectivityChanged();
        }
    });

    // 4. 性能状态
    refreshPerfStatus();
}

void ControlCenterController::setVolume(int value)
{
    const int clamped = std::clamp(value, 0, 100);
    if (clamped != m_volume || (clamped > 0 && m_muted)) {
        m_volume = clamped;
        if (clamped > 0) {
            m_muted = false;
        }
        emit volumeChanged();
    }
    m_pendingVol = clamped;
    pumpVolume();
}

void ControlCenterController::pumpVolume()
{
    if (m_volBusy || m_pendingVol < 0) {
        return;
    }
    const int val = m_pendingVol;
    m_pendingVol = -1;
    m_volBusy = true;

    runBridge({QStringLiteral("volume-set"), QString::number(val)}, [this](const QByteArray& out) {
        m_volBusy = false;
        if (m_pendingVol >= 0) {
            pumpVolume();
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.contains(QStringLiteral("volume"))) {
            const int v = std::clamp(obj.value(QStringLiteral("volume")).toInt(m_volume), 0, 100);
            const bool m = obj.value(QStringLiteral("muted")).toBool(m_muted);
            if (v != m_volume || m != m_muted) {
                m_volume = v;
                m_muted = m;
                emit volumeChanged();
            }
        }
    });
}

void ControlCenterController::toggleMute()
{
    m_muted = !m_muted;
    emit volumeChanged();
    runBridge({QStringLiteral("volume-mute-toggle")}, [this](const QByteArray& out) {
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.contains(QStringLiteral("muted"))) {
            const int v = std::clamp(obj.value(QStringLiteral("volume")).toInt(m_volume), 0, 100);
            const bool m = obj.value(QStringLiteral("muted")).toBool(m_muted);
            if (v != m_volume || m != m_muted) {
                m_volume = v;
                m_muted = m;
                emit volumeChanged();
            }
        }
    });
}

void ControlCenterController::setBrightness(int value)
{
    const int clamped = std::clamp(value, 5, 100);
    if (clamped != m_brightness) {
        m_brightness = clamped;
        emit brightnessChanged();
    }
    m_pendingBright = clamped;
    pumpBrightness();
}

void ControlCenterController::pumpBrightness()
{
    if (m_brightBusy || m_pendingBright < 0) {
        return;
    }
    const int val = m_pendingBright;
    m_pendingBright = -1;
    m_brightBusy = true;

    runBridge({QStringLiteral("brightness-set"), QString::number(val)}, [this](const QByteArray&) {
        m_brightBusy = false;
        if (m_pendingBright >= 0) {
            pumpBrightness();
        }
    });
}

void ControlCenterController::loadAudioDevices()
{
    m_audioLoading = true;
    emit audioDevicesChanged();

    runBridge({QStringLiteral("audio-devices"), QStringLiteral("out")}, [this](const QByteArray& out) {
        m_audioLoading = false;
        QVariantList list;
        const QJsonArray arr = QJsonDocument::fromJson(out).array();
        for (const QJsonValue& val : arr) {
            const QJsonObject obj = val.toObject();
            const QString id = obj.value(QStringLiteral("id")).toString();
            const QString name = obj.value(QStringLiteral("name")).toString();
            if (id.isEmpty() || name.isEmpty()) {
                continue;
            }
            QVariantMap item;
            item.insert(QStringLiteral("id"), id);
            item.insert(QStringLiteral("name"), name);
            item.insert(QStringLiteral("isDefault"), obj.value(QStringLiteral("default")).toBool(false));
            item.insert(QStringLiteral("kind"), inferAudioKind(name));
            list.push_back(item);
        }
        m_audioDevices = list;
        emit audioDevicesChanged();
    });
}

void ControlCenterController::setDefaultAudioDevice(const QString& deviceId)
{
    if (deviceId.isEmpty()) {
        return;
    }
    // 乐观更新选中态
    for (int i = 0; i < m_audioDevices.size(); ++i) {
        QVariantMap item = m_audioDevices[i].toMap();
        item.insert(QStringLiteral("isDefault"), item.value(QStringLiteral("id")).toString() == deviceId);
        m_audioDevices[i] = item;
    }
    emit audioDevicesChanged();

    runBridge({QStringLiteral("audio-set-default"), deviceId}, [this](const QByteArray&) {
        loadAudioDevices();
        runBridge({QStringLiteral("volume-get")}, [this](const QByteArray& out) {
            const QJsonObject obj = QJsonDocument::fromJson(out).object();
            if (obj.contains(QStringLiteral("volume"))) {
                m_volume = std::clamp(obj.value(QStringLiteral("volume")).toInt(m_volume), 0, 100);
                m_muted = obj.value(QStringLiteral("muted")).toBool(m_muted);
                emit volumeChanged();
            }
        });
    });
}

void ControlCenterController::loadWifiList(bool scan)
{
    m_wifiLoading = true;
    m_wifiJoinError.clear();
    emit wifiListChanged();

    QStringList args = {QStringLiteral("wifi-list")};
    if (scan) {
        args.push_back(QStringLiteral("scan"));
    }

    runBridge(args, [this](const QByteArray& out) {
        m_wifiLoading = false;
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (obj.value(QStringLiteral("noWifi")).toBool(false)) {
            m_hasWifi = false;
            m_wifiOn = false;
            m_wifiName.clear();
            m_wifiKnown.clear();
            m_wifiOther.clear();
            emit connectivityChanged();
            emit wifiListChanged();
            return;
        }
        if (obj.value(QStringLiteral("ok")).toBool(false)) {
            m_hasWifi = true;
            m_wifiOn = obj.value(QStringLiteral("on")).toBool(false);
            QVariantList known;
            QVariantList other;
            QString connectedName;
            const QJsonArray nets = obj.value(QStringLiteral("networks")).toArray();
            for (const QJsonValue& val : nets) {
                const QJsonObject n = val.toObject();
                const QString ssid = n.value(QStringLiteral("ssid")).toString();
                if (ssid.isEmpty()) {
                    continue;
                }
                const bool conn = n.value(QStringLiteral("connected")).toBool(false);
                const bool isKnown = n.value(QStringLiteral("known")).toBool(false);
                const int sig = n.value(QStringLiteral("signal")).toInt(0);
                if (conn) {
                    connectedName = ssid;
                }
                QVariantMap item;
                item.insert(QStringLiteral("ssid"), ssid);
                item.insert(QStringLiteral("profile"), n.value(QStringLiteral("profile")).toString());
                item.insert(QStringLiteral("signal"), sig);
                item.insert(QStringLiteral("signalIcon"), sig >= 66 ? QStringLiteral("wifi") : (sig >= 33 ? QStringLiteral("wifi2") : QStringLiteral("wifi1")));
                item.insert(QStringLiteral("secure"), n.value(QStringLiteral("secure")).toBool(false));
                item.insert(QStringLiteral("connected"), conn);
                item.insert(QStringLiteral("known"), isKnown);
                if (conn || isKnown) {
                    known.push_back(item);
                } else {
                    other.push_back(item);
                }
            }
            m_wifiName = connectedName;
            m_wifiKnown = known;
            m_wifiOther = other;
            emit connectivityChanged();
            emit wifiListChanged();
        } else {
            emit wifiListChanged();
        }
    });
}

void ControlCenterController::toggleWifiRadio()
{
    const bool next = !m_wifiOn;
    m_wifiOn = next;
    emit connectivityChanged();
    runBridge({QStringLiteral("wifi-radio"), next ? QStringLiteral("on") : QStringLiteral("off")},
              [this](const QByteArray&) {
                  QTimer::singleShot(500, this, [this]() { loadWifiList(false); });
              });
}

void ControlCenterController::connectWifiProfile(const QString& profile, const QString& ssid)
{
    const QString target = profile.isEmpty() ? ssid : profile;
    if (target.isEmpty()) {
        return;
    }
    m_wifiBusySsid = ssid;
    m_wifiJoinError.clear();
    emit wifiListChanged();

    runBridge({QStringLiteral("wifi-connect"), target}, [this](const QByteArray&) {
        QTimer::singleShot(1200, this, [this]() {
            m_wifiBusySsid.clear();
            loadWifiList(false);
        });
    });
}

void ControlCenterController::disconnectWifi()
{
    runBridge({QStringLiteral("wifi-disconnect")}, [this](const QByteArray&) {
        QTimer::singleShot(400, this, [this]() { loadWifiList(false); });
    });
}

void ControlCenterController::joinWifi(const QString& ssid, const QString& password)
{
    if (ssid.isEmpty()) {
        return;
    }
    m_wifiBusySsid = ssid;
    m_wifiJoinError.clear();
    emit wifiListChanged();

    runBridge({QStringLiteral("wifi-join"), ssid, QStringLiteral("--pwd-stdin")},
              [this](const QByteArray& out) {
                  m_wifiBusySsid.clear();
                  const QJsonObject obj = QJsonDocument::fromJson(out).object();
                  if (!obj.value(QStringLiteral("ok")).toBool(false)) {
                      m_wifiJoinError = obj.value(QStringLiteral("error")).toString(QStringLiteral("连接失败，请检查密码"));
                      emit wifiListChanged();
                      return;
                  }
                  QTimer::singleShot(1200, this, [this]() { loadWifiList(false); });
              },
              password.toUtf8());
}

void ControlCenterController::loadBluetoothDevices()
{
    m_btLoading = true;
    emit btListChanged();

    runBridge({QStringLiteral("bt-list")}, [this](const QByteArray& out) {
        m_btLoading = false;
        QVariantList list;
        const QJsonArray arr = QJsonDocument::fromJson(out).array();
        for (const QJsonValue& val : arr) {
            const QJsonObject obj = val.toObject();
            const QString name = obj.value(QStringLiteral("name")).toString();
            if (name.isEmpty()) {
                continue;
            }
            QVariantMap item;
            item.insert(QStringLiteral("name"), name);
            item.insert(QStringLiteral("connected"), obj.value(QStringLiteral("connected")).toBool(false));
            item.insert(QStringLiteral("kind"), inferBtKind(name));
            list.push_back(item);
        }
        m_btDevices = list;
        emit btListChanged();
    });
}

void ControlCenterController::refreshPerfStatus()
{
    runBridge({QStringLiteral("perf-status")}, [this](const QByteArray& out) {
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        if (!obj.value(QStringLiteral("ok")).toBool(false)) {
            return;
        }
        m_perfPowerName = obj.value(QStringLiteral("powerName")).toString();
        m_perfMemPercent = obj.value(QStringLiteral("memLoadPct")).toInt(0);
        const bool isHigh = obj.value(QStringLiteral("isHighPerf")).toBool(false);
        const QString guid = obj.value(QStringLiteral("powerGuid")).toString();
        if (!isHigh && !guid.isEmpty()) {
            m_perfPrevGuid = guid;
        }
        m_perfActive = isHigh;
        emit perfChanged();
    });
}

void ControlCenterController::togglePerfBoost()
{
    const bool next = !m_perfActive;
    m_perfActive = next;
    emit perfChanged();

    QStringList args = {QStringLiteral("perf-power-set"), next ? QStringLiteral("high") : QStringLiteral("restore")};
    if (!next && !m_perfPrevGuid.isEmpty()) {
        args.push_back(m_perfPrevGuid);
    }
    runBridge(args, [this](const QByteArray&) {
        refreshPerfStatus();
    });
}

void ControlCenterController::trimMemory()
{
    if (m_perfTrimming) {
        return;
    }
    m_perfTrimResetTimer.stop();
    m_perfTrimming = true;
    m_perfTrimDone = false;
    m_perfTrimText = QStringLiteral("整理中…");
    emit perfChanged();

    runBridge({QStringLiteral("perf-trim-mem")}, [this](const QByteArray& out) {
        m_perfTrimming = false;
        const QJsonObject obj = QJsonDocument::fromJson(out).object();
        const qint64 freedMb = obj.value(QStringLiteral("freedMb")).toInteger(0);
        m_perfTrimDone = true;
        if (freedMb >= 1024) {
            m_perfTrimText = QStringLiteral("已释放 %1 GB").arg(static_cast<double>(freedMb) / 1024.0, 0, 'f', 1);
        } else if (freedMb > 0) {
            m_perfTrimText = QStringLiteral("已释放 %1 MB").arg(freedMb);
        } else {
            m_perfTrimText = QStringLiteral("已整理");
        }
        emit perfChanged();
        refreshPerfStatus();
        m_perfTrimResetTimer.start();
    });
}

void ControlCenterController::triggerScreenshot()
{
    QTimer::singleShot(180, this, [this]() {
        runBridge({QStringLiteral("screenshot")}, nullptr);
    });
}

void ControlCenterController::openUri(const QString& uri) const
{
    if (uri.isEmpty()) {
        return;
    }
#ifdef _WIN32
    const std::wstring wUri = uri.toStdWString();
    ShellExecuteW(nullptr, L"open", wUri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
}

// ============================================================================
// ControlCenterIconProvider
// ============================================================================

ControlCenterIconProvider::ControlCenterIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage ControlCenterIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    // id 格式: "<name>" 或 "<name>/<hexColor>"（如 "wifi/ffffff"）
    const QStringList parts = id.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const QString iconName = parts.isEmpty() ? QString() : parts[0];
    QString color = QStringLiteral("#ffffff");
    if (parts.size() >= 2) {
        color = parts[1].startsWith(QLatin1Char('#')) ? parts[1] : (QStringLiteral("#") + parts[1]);
    }

    const int w = (requestedSize.width() > 0) ? requestedSize.width() : 32;
    const int h = (requestedSize.height() > 0) ? requestedSize.height() : w;
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    const QByteArray svg = buildCcIconSvg(iconName, color);
    QSvgRenderer renderer(svg);
    if (renderer.isValid()) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&p, QRectF(0, 0, w, h));
    }

    if (size) {
        *size = img.size();
    }
    return img;
}

} // namespace macglass
