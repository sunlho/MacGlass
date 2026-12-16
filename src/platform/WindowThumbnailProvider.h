#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QVector>

namespace macglass {

class WindowThumbnailProvider : public QQuickImageProvider {
public:
    WindowThumbnailProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    // 捕获窗口缩略图并写入共享缓存（异步版在独立后台线程执行 PrintWindow，绝不阻塞主线程）
    static bool captureAndCache(quint64 hwnd, int maxEdge = 360);
    static void captureAsync(const QVector<quint64>& hwnds, int maxEdge = 360);
    static bool hasCachedThumbnail(quint64 hwnd);
    static void pruneStaleThumbnails(const QSet<quint64>& aliveHwnds);

private:
    static QImage captureWindowBitmap(quint64 hwnd, int maxEdge);

    static QMutex s_mutex;
    static QHash<quint64, QImage> s_cache;
};

} // namespace macglass
