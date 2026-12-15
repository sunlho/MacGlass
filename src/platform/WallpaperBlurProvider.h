#pragma once

#include <QColor>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QTimer>

namespace macglass {

// 1:1 复刻原版 Vibrancy 模糊壁纸垫底：
// 读取 Windows 当前桌面壁纸，在后台轻量缩放到 480x270 并执行 3 轮快速盒式高斯近似模糊，
// 同时提取平均环境主色，通过 image://wallpaper/blur 提供给 QML 纯 GPU 圆角裁切渲染（0 卡顿、Win10/11 完美圆角）。
class WallpaperBlurService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString imageUrl READ imageUrl NOTIFY wallpaperChanged)
    Q_PROPERTY(QColor ambientColor READ ambientColor NOTIFY wallpaperChanged)
    Q_PROPERTY(bool available READ available NOTIFY wallpaperChanged)

public:
    explicit WallpaperBlurService(QObject* parent = nullptr);

    QString imageUrl() const;
    QColor ambientColor() const { return m_ambientColor; }
    bool available() const { return m_available; }

    QImage blurredImage() const;

public slots:
    void refreshIfNeeded();

signals:
    void wallpaperChanged();

private:
    static QString queryWindowsWallpaperPath();
    static QImage buildBlurredWallpaper(const QImage& src, QColor& outAmbient);

    mutable QMutex m_mutex;
    QImage m_blurred;
    QString m_lastPath;
    qint64 m_lastMtimeMs = 0;
    int m_revision = 0;
    bool m_available = false;
    QColor m_ambientColor = QColor(120, 155, 220);
    QTimer m_watchTimer;
};

class WallpaperImageProvider : public QQuickImageProvider {
public:
    explicit WallpaperImageProvider(WallpaperBlurService* service);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    WallpaperBlurService* m_service = nullptr;
};

} // namespace macglass
