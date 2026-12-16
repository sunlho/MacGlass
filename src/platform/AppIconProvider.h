#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>
#include <functional>

namespace macglass {

class AppIconProvider : public QQuickImageProvider {
public:
    enum class IconShapeKind {
        Jail,  // 非满幅/不规则图标：套 macOS 26 浅色圆角方块底
        Bleed, // 本身满幅方块图标：直接圆角裁切铺满
        Full   // 自带留白的圆角方块图标：按包围盒对齐铺满
    };

    explicit AppIconProvider(QString cacheDir = {});

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
    static IconShapeKind classifyExeIcon(const QString& exePath);
    // 非阻塞形态查询：命中缓存直接返回，未命中时立即返回默认形态并在后台异步解析后触发 onReady
    static IconShapeKind classifyExeIconNonBlocking(const QString& exePath, std::function<void()> onReady = {});
    static QImage extractLaunchpadIcon(const QString& pathOrShell, int px);

private:
    struct ShapeAnalysis {
        IconShapeKind kind = IconShapeKind::Jail;
        int minX = 0;
        int minY = 0;
        int bw = 64;
    };

    static ShapeAnalysis analyzeIconImage(const QImage& img);
    static QImage roundClipImage(const QImage& src, int px);
    static QImage extractRawExeIcon(const QString& exePath, int px);
    QImage renderBuiltinIcon(const QString& key, int px) const;
    QImage extractExeIcon(const QString& exePath, int px) const;
    QImage renderFallbackTile(const QString& label, int px) const;

    QString diskCachePath(const QString& cacheKey) const;

    QString m_cacheDir;
    mutable QMutex m_mutex;
    mutable QHash<QString, QImage> m_cache;
};

} // namespace macglass
