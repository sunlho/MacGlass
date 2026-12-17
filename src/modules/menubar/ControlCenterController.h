#pragma once

#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <functional>

namespace macglass {

class ControlCenterController : public QObject {
    Q_OBJECT

    // ---- 连接状态 ----
    Q_PROPERTY(bool hasWifi READ hasWifi NOTIFY connectivityChanged)
    Q_PROPERTY(bool wifiOn READ wifiOn NOTIFY connectivityChanged)
    Q_PROPERTY(QString wifiName READ wifiName NOTIFY connectivityChanged)
    Q_PROPERTY(bool hasBluetooth READ hasBluetooth NOTIFY connectivityChanged)
    Q_PROPERTY(bool bluetoothOn READ bluetoothOn NOTIFY connectivityChanged)

    // ---- 亮度 ----
    Q_PROPERTY(int brightness READ brightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool brightnessSupported READ brightnessSupported NOTIFY brightnessChanged)

    // ---- 音量 ----
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY volumeChanged)

    // ---- 性能加速 ----
    Q_PROPERTY(bool perfActive READ perfActive NOTIFY perfChanged)
    Q_PROPERTY(QString perfPowerName READ perfPowerName NOTIFY perfChanged)
    Q_PROPERTY(int perfMemPercent READ perfMemPercent NOTIFY perfChanged)
    Q_PROPERTY(bool perfTrimming READ perfTrimming NOTIFY perfChanged)
    Q_PROPERTY(QString perfTrimText READ perfTrimText NOTIFY perfChanged)
    Q_PROPERTY(bool perfTrimDone READ perfTrimDone NOTIFY perfChanged)

    // ---- 详情列表 ----
    Q_PROPERTY(QVariantList audioDevices READ audioDevices NOTIFY audioDevicesChanged)
    Q_PROPERTY(bool audioLoading READ audioLoading NOTIFY audioDevicesChanged)
    Q_PROPERTY(QVariantList wifiKnown READ wifiKnown NOTIFY wifiListChanged)
    Q_PROPERTY(QVariantList wifiOther READ wifiOther NOTIFY wifiListChanged)
    Q_PROPERTY(bool wifiLoading READ wifiLoading NOTIFY wifiListChanged)
    Q_PROPERTY(QString wifiBusySsid READ wifiBusySsid NOTIFY wifiListChanged)
    Q_PROPERTY(QString wifiJoinError READ wifiJoinError NOTIFY wifiListChanged)
    Q_PROPERTY(QVariantList btDevices READ btDevices NOTIFY btListChanged)
    Q_PROPERTY(bool btLoading READ btLoading NOTIFY btListChanged)

public:
    explicit ControlCenterController(QString bridgeExePath, QObject* parent = nullptr);

    bool hasWifi() const { return m_hasWifi; }
    bool wifiOn() const { return m_wifiOn; }
    QString wifiName() const { return m_wifiName; }
    bool hasBluetooth() const { return m_hasBluetooth; }
    bool bluetoothOn() const { return m_bluetoothOn; }

    int brightness() const { return m_brightness; }
    bool brightnessSupported() const { return m_brightnessSupported; }

    int volume() const { return m_volume; }
    bool muted() const { return m_muted; }

    bool perfActive() const { return m_perfActive; }
    QString perfPowerName() const { return m_perfPowerName; }
    int perfMemPercent() const { return m_perfMemPercent; }
    bool perfTrimming() const { return m_perfTrimming; }
    QString perfTrimText() const { return m_perfTrimText; }
    bool perfTrimDone() const { return m_perfTrimDone; }

    QVariantList audioDevices() const { return m_audioDevices; }
    bool audioLoading() const { return m_audioLoading; }
    QVariantList wifiKnown() const { return m_wifiKnown; }
    QVariantList wifiOther() const { return m_wifiOther; }
    bool wifiLoading() const { return m_wifiLoading; }
    QString wifiBusySsid() const { return m_wifiBusySsid; }
    QString wifiJoinError() const { return m_wifiJoinError; }
    QVariantList btDevices() const { return m_btDevices; }
    bool btLoading() const { return m_btLoading; }

    Q_INVOKABLE void refreshOnOpen();
    Q_INVOKABLE void setVolume(int value);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void setBrightness(int value);

    Q_INVOKABLE void loadAudioDevices();
    Q_INVOKABLE void setDefaultAudioDevice(const QString& deviceId);

    Q_INVOKABLE void loadWifiList(bool scan = false);
    Q_INVOKABLE void toggleWifiRadio();
    Q_INVOKABLE void connectWifiProfile(const QString& profile, const QString& ssid);
    Q_INVOKABLE void disconnectWifi();
    Q_INVOKABLE void joinWifi(const QString& ssid, const QString& password);

    Q_INVOKABLE void loadBluetoothDevices();

    Q_INVOKABLE void togglePerfBoost();
    Q_INVOKABLE void trimMemory();

    Q_INVOKABLE void triggerScreenshot();
    Q_INVOKABLE void openUri(const QString& uri) const;

signals:
    void connectivityChanged();
    void brightnessChanged();
    void volumeChanged();
    void perfChanged();
    void audioDevicesChanged();
    void wifiListChanged();
    void btListChanged();

private:
    void runBridge(const QStringList& args,
                   std::function<void(const QByteArray&)> onDone,
                   const QByteArray& stdinPayload = {});
    void pumpVolume();
    void pumpBrightness();
    void refreshPerfStatus();

    QString m_bridgeExePath;

    bool m_hasWifi = true;
    bool m_wifiOn = false;
    QString m_wifiName;
    bool m_hasBluetooth = true;
    bool m_bluetoothOn = false;

    int m_brightness = 80;
    bool m_brightnessSupported = true;
    bool m_brightBusy = false;
    int m_pendingBright = -1;

    int m_volume = 50;
    bool m_muted = false;
    bool m_volBusy = false;
    int m_pendingVol = -1;

    bool m_perfActive = false;
    QString m_perfPrevGuid;
    QString m_perfPowerName;
    int m_perfMemPercent = 0;
    bool m_perfTrimming = false;
    QString m_perfTrimText = QStringLiteral("整理内存");
    bool m_perfTrimDone = false;
    QTimer m_perfTrimResetTimer;

    QVariantList m_audioDevices;
    bool m_audioLoading = false;

    QVariantList m_wifiKnown;
    QVariantList m_wifiOther;
    bool m_wifiLoading = false;
    QString m_wifiBusySsid;
    QString m_wifiJoinError;

    QVariantList m_btDevices;
    bool m_btLoading = false;
};

class ControlCenterIconProvider : public QQuickImageProvider {
public:
    ControlCenterIconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

} // namespace macglass
