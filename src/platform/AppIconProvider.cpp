#include "platform/AppIconProvider.h"
#include "core/PerfMonitor.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QSet>
#include <QThreadPool>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#endif

namespace macglass {

namespace {

QByteArray builtinSvgData(const QString& key)
{
    if (key == QLatin1String("start")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs>"
            "<linearGradient id='bg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ffffff'/><stop offset='1' stop-color='#e6e8ee'/></linearGradient>"
            "<linearGradient id='t' x1='0' y1='0' x2='0.9' y2='1'><stop offset='0' stop-color='#4fc6ff'/><stop offset='1' stop-color='#0a6be0'/></linearGradient>"
            "</defs>"
            "<rect width='64' height='64' rx='14' fill='url(#bg)'/>"
            "<rect x='15.2' y='15.2' width='16' height='16' rx='2' fill='url(#t)'/>"
            "<rect x='33' y='15.2' width='16' height='16' rx='2' fill='url(#t)'/>"
            "<rect x='15.2' y='33' width='16' height='16' rx='2' fill='url(#t)'/>"
            "<rect x='33' y='33' width='16' height='16' rx='2' fill='url(#t)'/>"
            "</svg>");
    }
    if (key == QLatin1String("finder")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs>"
            "<linearGradient id='bg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#66cfff'/><stop offset='1' stop-color='#1767ea'/></linearGradient>"
            "<linearGradient id='l' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#47b2ff'/><stop offset='1' stop-color='#1c74ee'/></linearGradient>"
            "<linearGradient id='r' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#f4faff'/><stop offset='1' stop-color='#d6ebff'/></linearGradient>"
            "</defs>"
            "<rect width='64' height='64' rx='14' fill='url(#bg)'/>"
            "<rect x='9' y='12.4' width='46' height='33.4' rx='5' fill='#f2f7fe'/>"
            "<rect x='12.4' y='15.8' width='39.2' height='26.6' rx='2.6' fill='url(#l)'/>"
            "<path d='M34.6 15.8h17v26.6H34.7c-1.7-4.2-2.2-8.8-1.6-13.2.3-2.3.9-4.6 1.4-6.7.5-2.3.6-4.6.1-6.7z' fill='url(#r)'/>"
            "<path d='M24.4 23v3.6M40.6 23v3.6' stroke='#10213f' stroke-width='2' stroke-linecap='round'/>"
            "<path d='M22 33c5.8 3.8 14.2 3.8 20 0' fill='none' stroke='#10213f' stroke-width='2' stroke-linecap='round'/>"
            "<rect x='20.5' y='50.6' width='23' height='3.4' rx='1.7' fill='#f2f7fe'/>"
            "</svg>");
    }
    if (key == QLatin1String("launchpad")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs><linearGradient id='bg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ffffff'/><stop offset='1' stop-color='#e9eaee'/></linearGradient></defs>"
            "<rect width='64' height='64' rx='14' fill='url(#bg)'/>"
            "<rect x='11' y='11' width='42' height='9' rx='4.5' fill='#e2e3e8'/>"
            "<rect x='11' y='26' width='12' height='12' rx='3.4' fill='#3b8cf5'/>"
            "<rect x='26' y='26' width='12' height='12' rx='3.4' fill='#34c759'/>"
            "<rect x='41' y='26' width='12' height='12' rx='3.4' fill='#ff4f8b'/>"
            "<rect x='11' y='41' width='12' height='12' rx='3.4' fill='#ff9f0a'/>"
            "<rect x='26' y='41' width='12' height='12' rx='3.4' fill='#af52de'/>"
            "<rect x='41' y='41' width='12' height='12' rx='3.4' fill='#a2a4ab'/>"
            "</svg>");
    }
    if (key == QLatin1String("browser")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs><linearGradient id='bg' x1='0' y1='0' x2='1' y2='1'><stop offset='0%' stop-color='#38bdf8'/><stop offset='100%' stop-color='#2563eb'/></linearGradient></defs>"
            "<rect width='64' height='64' rx='14' fill='#ffffff'/>"
            "<circle cx='32' cy='32' r='24' fill='url(#bg)'/>"
            "<polygon points='32,14 38,32 32,50 26,32' fill='#ffffff' transform='rotate(42 32 32)'/>"
            "<polygon points='32,14 38,32 26,32' fill='#ef4444' transform='rotate(42 32 32)'/>"
            "</svg>");
    }
    if (key == QLatin1String("terminal")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs><linearGradient id='bg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#2a2a2d'/><stop offset='1' stop-color='#0c0c0d'/></linearGradient></defs>"
            "<rect width='64' height='64' rx='14' fill='url(#bg)'/>"
            "<path d='M13 15.5l7 5-7 5' stroke='#f2f2f4' stroke-width='2.6' stroke-linecap='round' stroke-linejoin='round' fill='none'/>"
            "<line x1='23' y1='26.5' x2='32' y2='26.5' stroke='#f2f2f4' stroke-width='2.6' stroke-linecap='round'/>"
            "</svg>");
    }
    if (key == QLatin1String("notes")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<rect width='64' height='64' rx='14' fill='#fefce8'/>"
            "<path d='M14 0 H50 A14 14 0 0 1 64 14 V18 H0 V14 A14 14 0 0 1 14 0 Z' fill='#facc15'/>"
            "<line x1='12' y1='30' x2='52' y2='30' stroke='#cbd5e1' stroke-width='2.5' stroke-linecap='round'/>"
            "<line x1='12' y1='40' x2='46' y2='40' stroke='#cbd5e1' stroke-width='2.5' stroke-linecap='round'/>"
            "<line x1='12' y1='50' x2='36' y2='50' stroke='#cbd5e1' stroke-width='2.5' stroke-linecap='round'/>"
            "</svg>");
    }
    if (key == QLatin1String("calc")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs><linearGradient id='bg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ececf0'/><stop offset='1' stop-color='#c9cad0'/></linearGradient></defs>"
            "<rect width='64' height='64' rx='14' fill='url(#bg)'/>"
            "<rect x='17' y='8.5' width='30' height='48' rx='7' fill='#1f1f22'/>"
            "<rect x='20.5' y='12.5' width='23' height='9.5' rx='3' fill='#48484c'/>"
            "<circle cx='24.6' cy='29' r='2.7' fill='#a7a7ad'/><circle cx='32' cy='29' r='2.7' fill='#a7a7ad'/><circle cx='39.4' cy='29' r='2.7' fill='#ff9f0a'/>"
            "<circle cx='24.6' cy='36' r='2.7' fill='#f2f2f4'/><circle cx='32' cy='36' r='2.7' fill='#f2f2f4'/><circle cx='39.4' cy='36' r='2.7' fill='#ff9f0a'/>"
            "<circle cx='24.6' cy='43' r='2.7' fill='#f2f2f4'/><circle cx='32' cy='43' r='2.7' fill='#f2f2f4'/><circle cx='39.4' cy='43' r='2.7' fill='#ff9f0a'/>"
            "<circle cx='24.6' cy='50' r='2.7' fill='#f2f2f4'/><circle cx='32' cy='50' r='2.7' fill='#f2f2f4'/><circle cx='39.4' cy='50' r='2.7' fill='#ff9f0a'/>"
            "</svg>");
    }
    if (key == QLatin1String("settings")) {
        QByteArray svg =
            "<svg viewBox='0 0 64 64'>"
            "<defs>"
            "<linearGradient id='sgb' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#b9bdc4'/><stop offset='1' stop-color='#7d828b'/></linearGradient>"
            "<linearGradient id='sgg' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#f4f5f7'/><stop offset='1' stop-color='#b8bcc4'/></linearGradient>"
            "</defs>"
            "<rect width='64' height='64' rx='14' fill='url(#sgb)'/>"
            "<circle cx='32' cy='32' r='25.5' fill='#3d4046'/>"
            "<circle cx='32' cy='32' r='24.5' fill='none' stroke='rgba(255,255,255,0.18)' stroke-width='1'/>"
            "<g fill='url(#sgg)'>";
        for (int i = 0; i < 12; ++i) {
            svg += "<rect x='29.2' y='10.5' width='5.6' height='9' rx='1.4' transform='rotate("
                + QByteArray::number(i * 30) + " 32 32)'/>";
        }
        svg += "<circle cx='32' cy='32' r='17'/></g>"
               "<circle cx='32' cy='32' r='11.5' fill='#55595f'/>"
               "<circle cx='32' cy='32' r='7' fill='url(#sgg)'/>"
               "<circle cx='32' cy='32' r='3.2' fill='#55595f'/>"
               "</svg>";
        return svg;
    }
    if (key == QLatin1String("folder")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs>"
            "<linearGradient id='fb' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#63baf7'/><stop offset='1' stop-color='#3b97ea'/></linearGradient>"
            "<linearGradient id='ff' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#9cd8ff'/><stop offset='1' stop-color='#5db3f4'/></linearGradient>"
            "</defs>"
            "<path d='M0 11.5a5.5 5.5 0 0 1 5.5-5.5h16.5a4.5 4.5 0 0 1 3.4 1.55L29 11.2H58.5a5.5 5.5 0 0 1 5.5 5.5v6H0z' fill='url(#fb)'/>"
            "<rect x='0' y='16.5' width='64' height='43.5' rx='6' fill='url(#ff)'/>"
            "<rect x='1.5' y='16.5' width='61' height='1.2' rx='0.6' fill='#ffffff' fill-opacity='0.55'/>"
            "</svg>");
    }
    if (key == QLatin1String("downloads")) {
        return QByteArrayLiteral(
            "<svg viewBox='0 0 64 64'>"
            "<defs>"
            "<linearGradient id='dfb' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#63baf7'/><stop offset='1' stop-color='#3b97ea'/></linearGradient>"
            "<linearGradient id='dff' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#9cd8ff'/><stop offset='1' stop-color='#5db3f4'/></linearGradient>"
            "</defs>"
            "<path d='M0 11.5a5.5 5.5 0 0 1 5.5-5.5h16.5a4.5 4.5 0 0 1 3.4 1.55L29 11.2H58.5a5.5 5.5 0 0 1 5.5 5.5v6H0z' fill='url(#dfb)'/>"
            "<rect x='0' y='16.5' width='64' height='43.5' rx='6' fill='url(#dff)'/>"
            "<rect x='1.5' y='16.5' width='61' height='1.2' rx='0.6' fill='#ffffff' fill-opacity='0.55'/>"
            "<circle cx='32' cy='38.5' r='12' fill='none' stroke='#2f86d6' stroke-width='2.9'/>"
            "<path d='M32 31.8v13M26.2 39.6l5.8 5.8 5.8-5.8' fill='none' stroke='#2f86d6' stroke-width='2.9' stroke-linecap='round' stroke-linejoin='round'/>"
            "</svg>");
    }
    if (key == QLatin1String("trashEmpty") || key == QLatin1String("trashFull")) {
        const bool full = (key == QLatin1String("trashFull"));
        QByteArray svg = "<svg viewBox='0 0 64 64'>"
                         "<defs>"
                         "<linearGradient id='tb' x1='0' y1='0' x2='1' y2='0'><stop offset='0' stop-color='#f3f4f6'/><stop offset='0.5' stop-color='#d1d5db'/><stop offset='1' stop-color='#f3f4f6'/></linearGradient>"
                         "<linearGradient id='tr' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ffffff'/><stop offset='1' stop-color='#c8ccd3'/></linearGradient>"
                         "</defs>";
        if (full) {
            svg += "<path d='M18 13l9-5 7 6-4 9-11-2z' fill='#fde68a'/>"
                   "<path d='M29 10l11-3 6 9-8 6-9-4z' fill='#bae6fd'/>"
                   "<path d='M38 13l9 1 1 10-9 2-4-6z' fill='#fecaca'/>";
        }
        svg += "<path d='M13.5 11.5h37l-3.1 46.2a4 4 0 0 1-4 3.8H20.6a4 4 0 0 1-4-3.8z' fill='url(#tb)' stroke='#ffffff' stroke-width='0.9'/>"
               "<g stroke='#646a76' stroke-opacity='0.4' stroke-width='1.6' stroke-linecap='round'>"
               "<path d='M21.5 17l1.4 38'/><path d='M28 17l0.6 39'/><path d='M36 17l-0.6 39'/><path d='M42.5 17l-1.4 38'/>"
               "</g>"
               "<rect x='11' y='6.5' width='42' height='6.5' rx='3.25' fill='url(#tr)'/>"
               "</svg>";
        return svg;
    }
    return {};
}

} // namespace

AppIconProvider::AppIconProvider(QString cacheDir)
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
    , m_cacheDir(std::move(cacheDir))
{
    if (!m_cacheDir.isEmpty()) {
        QDir().mkpath(m_cacheDir);
    }
}

QString AppIconProvider::diskCachePath(const QString& cacheKey) const
{
    if (m_cacheDir.isEmpty()) {
        return {};
    }
    const QByteArray hash = QCryptographicHash::hash(cacheKey.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir(m_cacheDir).filePath(QString::fromLatin1(hash) + QStringLiteral(".png"));
}

QImage AppIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    MG_PERF_SCOPE_EX("icon.requestImage", 120.0, id.left(64));
    const int px = std::clamp(
        std::max(requestedSize.width(), requestedSize.height()) > 0
            ? std::max(requestedSize.width(), requestedSize.height())
            : 256,
        64, 256);

    const QString cacheKey = QStringLiteral("%1@%2").arg(id).arg(px);
    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_cache.constFind(cacheKey);
        if (it != m_cache.constEnd()) {
            if (size) {
                *size = it->size();
            }
            return *it;
        }
    }

    const bool useDiskCache = !m_cacheDir.isEmpty()
        && (id.startsWith(QLatin1String("lp/")) || id.startsWith(QLatin1String("exe/")));
    const QString diskPath = useDiskCache ? diskCachePath(cacheKey) : QString();
    if (!diskPath.isEmpty()) {
        const QFileInfo fi(diskPath);
        if (fi.exists() && fi.lastModified().daysTo(QDateTime::currentDateTime()) < 7) {
            QImage cachedImg(diskPath);
            if (!cachedImg.isNull()) {
                cachedImg = cachedImg.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                {
                    QMutexLocker lock(&m_mutex);
                    if (m_cache.size() > 1024) {
                        m_cache.clear();
                    }
                    m_cache.insert(cacheKey, cachedImg);
                }
                if (size) {
                    *size = cachedImg.size();
                }
                return cachedImg;
            }
        }
    }

    QImage img;
    bool extractedReal = false;
    if (id.startsWith(QLatin1String("builtin/"))) {
        img = renderBuiltinIcon(id.mid(8), px);
    } else if (id.startsWith(QLatin1String("exe/"))) {
        const QByteArray b64 = id.mid(4).toUtf8();
        const QString exePath = QString::fromUtf8(QByteArray::fromBase64(b64, QByteArray::Base64UrlEncoding));
        img = extractExeIcon(exePath, px);
        extractedReal = !img.isNull();
        if (img.isNull()) {
            img = renderFallbackTile(QFileInfo(exePath).completeBaseName(), px);
        }
    } else if (id.startsWith(QLatin1String("file/"))) {
        const QByteArray b64 = id.mid(5).toUtf8();
        const QString filePath = QString::fromUtf8(QByteArray::fromBase64(b64, QByteArray::Base64UrlEncoding));
        img = extractRawExeIcon(filePath, px);
        if (img.isNull()) {
            img = renderFallbackTile(QFileInfo(filePath).suffix(), px);
        }
    } else if (id.startsWith(QLatin1String("lp/"))) {
        const QByteArray b64 = id.mid(3).toUtf8();
        const QString target = QString::fromUtf8(QByteArray::fromBase64(b64, QByteArray::Base64UrlEncoding));
        img = extractLaunchpadIcon(target, px);
        extractedReal = !img.isNull();
        if (img.isNull()) {
            QString label = QFileInfo(target).completeBaseName();
            if (label.isEmpty()) label = target;
            img = renderFallbackTile(label, px);
        }
    }

    if (img.isNull()) {
        img = renderFallbackTile(id, px);
    } else if (extractedReal && !diskPath.isEmpty()) {
        img.save(diskPath, "PNG");
    }

    {
        QMutexLocker lock(&m_mutex);
        if (m_cache.size() > 1024) {
            m_cache.clear();
        }
        m_cache.insert(cacheKey, img);
    }
    if (size) {
        *size = img.size();
    }
    return img;
}

QImage AppIconProvider::renderBuiltinIcon(const QString& key, int px) const
{
    const QByteArray svg = builtinSvgData(key);
    if (svg.isEmpty()) {
        return {};
    }
    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) {
        return {};
    }
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // 四周留出透明安全边（256px 下 4px），避免 GPU 亚像素移动/缩放时纹理硬边界跨过像素中心 .5 导致左右边缘少一列/多一列像素跳变
    const qreal pad = std::max(2.0, static_cast<qreal>(px) / 64.0);
    renderer.render(&painter, QRectF(pad, pad, px - pad * 2.0, px - pad * 2.0));
    return img;
}

AppIconProvider::ShapeAnalysis AppIconProvider::analyzeIconImage(const QImage& img)
{
    // 1:1 复刻原版 dock.js classifyIcon() 64x64 形态判定算法
    constexpr int N = 64;
    ShapeAnalysis res;
    if (img.isNull()) {
        return res;
    }

    const QImage sample = img.scaled(N, N, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32);
    int minX = N, maxX = -1, minY = N, maxY = -1;
    for (int y = 0; y < N; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(sample.constScanLine(y));
        for (int x = 0; x < N; ++x) {
            // 与原版 dock.js classifyIcon() 一致：找外接框用 alpha > 24（包含抗锯齿/阴影）
            if (qAlpha(row[x]) > 24) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                if (y < minY) minY = y;
                if (y > maxY) maxY = y;
            }
        }
    }
    if (maxX < 0) {
        return res;
    }
    const int bw = maxX - minX + 1;
    const int bh = maxY - minY + 1;
    if (bh < bw - 3 || bh > bw + 9) {
        return res; // 非方形 -> jail
    }

    // 若高度明显大于宽度（bh > bw + 2），检查超出正方形底边（y >= minY + bw）的区域：
    // 真正的“圆角方块 + 底部柔和投影”超出部分仅含半透明阴影；
    // 若超出部分包含明显不透明本体（如火绒盾牌底尖等竖长轮廓），则绝不可按 bw×bw 裁切 -> jail
    if (bh > bw + 2) {
        int extraOpaque = 0;
        int extraOpaqueRows = 0;
        for (int y = minY + bw; y <= maxY; ++y) {
            const auto* row = reinterpret_cast<const QRgb*>(sample.constScanLine(y));
            int rowOpaque = 0;
            for (int x = minX; x <= maxX; ++x) {
                if (qAlpha(row[x]) > 200) {
                    ++rowOpaque;
                }
            }
            if (rowOpaque > 0) {
                ++extraOpaqueRows;
                extraOpaque += rowOpaque;
            }
        }
        if (extraOpaqueRows > 2 || extraOpaque > bw / 2) {
            return res;
        }
    }

    int opaque = 0;
    int total = 0;
    const int yEnd = std::min(N, minY + bw);
    for (int y = minY; y < yEnd; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(sample.constScanLine(y));
        for (int x = minX; x <= maxX; ++x) {
            ++total;
            if (qAlpha(row[x]) > 200) {
                ++opaque;
            }
        }
    }
    if (total == 0 || static_cast<double>(opaque) / static_cast<double>(total) < 0.86) {
        return res; // 透明空洞多/不规则轮廓 -> jail
    }

    res.minX = minX;
    res.minY = minY;
    res.bw = bw;
    res.kind = (bw <= 58) ? IconShapeKind::Full : IconShapeKind::Bleed;
    return res;
}

QImage AppIconProvider::roundClipImage(const QImage& src, int px)
{
    QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, px, px), px * 0.225, px * 0.225);
    p.setClipPath(clip);
    p.drawImage(QRectF(0, 0, px, px), src);
    return out;
}

namespace {

QMutex g_shapeMutex;
QHash<QString, AppIconProvider::IconShapeKind> g_shapeCache;
QSet<QString> g_shapePending;

} // namespace

AppIconProvider::IconShapeKind AppIconProvider::classifyExeIcon(const QString& exePath)
{
    MG_PERF_SCOPE_EX("icon.classifyExe", 16.0, exePath);
    const QString key = exePath.toLower();
    {
        QMutexLocker lock(&g_shapeMutex);
        const auto it = g_shapeCache.constFind(key);
        if (it != g_shapeCache.constEnd()) {
            return *it;
        }
    }
    // 与 Dock 请求的 256px 原图保持一致，避免 64px 与 256px 图标资源形态判定不一致
    const QImage raw = extractRawExeIcon(exePath, 256);
    const IconShapeKind kind = analyzeIconImage(raw).kind;
    {
        QMutexLocker lock(&g_shapeMutex);
        if (g_shapeCache.size() > 512) {
            g_shapeCache.clear();
        }
        g_shapeCache.insert(key, kind);
    }
    return kind;
}

AppIconProvider::IconShapeKind AppIconProvider::classifyExeIconNonBlocking(
    const QString& exePath, std::function<void()> onReady)
{
    if (exePath.isEmpty()) {
        return IconShapeKind::Jail;
    }
    const QString key = exePath.toLower();
    {
        QMutexLocker lock(&g_shapeMutex);
        const auto it = g_shapeCache.constFind(key);
        if (it != g_shapeCache.constEnd()) {
            return *it;
        }
        if (g_shapePending.contains(key)) {
            return IconShapeKind::Bleed;
        }
        g_shapePending.insert(key);
    }

    QThreadPool::globalInstance()->start([exePath, key, cb = std::move(onReady)]() {
        const QImage raw = extractRawExeIcon(exePath, 256);
        const IconShapeKind kind = analyzeIconImage(raw).kind;
        {
            QMutexLocker lock(&g_shapeMutex);
            if (g_shapeCache.size() > 512) {
                g_shapeCache.clear();
            }
            g_shapeCache.insert(key, kind);
            g_shapePending.remove(key);
        }
        if (cb) {
            cb();
        }
    });

    return IconShapeKind::Bleed;
}

QImage AppIconProvider::extractRawExeIcon(const QString& exePath, int px)
{
#ifdef _WIN32
    if (exePath.isEmpty()) {
        return {};
    }
    const bool isShellPath = exePath.startsWith(QLatin1String("shell:"), Qt::CaseInsensitive);
    if (!isShellPath) {
        if (!QFileInfo::exists(exePath)) {
            return {};
        }
        // 直接图片文件（如 Steam librarycache *_icon.jpg / .png）
        const QString ext = QFileInfo(exePath).suffix().toLower();
        if (ext == QLatin1String("png") || ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")
            || ext == QLatin1String("webp") || ext == QLatin1String("bmp")) {
            QImage direct(exePath);
            if (!direct.isNull()) {
                return direct.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32_Premultiplied);
            }
        }
    }
    // Windows Shell API (SHCreateItemFromParsingName / SHGetFileInfoW) 严格要求反斜杠路径
    const std::wstring wPath = isShellPath
        ? exePath.toStdWString()
        : QDir::toNativeSeparators(exePath).toStdWString();

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(comHr);
    QImage hiRes;
    {
        static constexpr IID kIidShellItemImageFactory = {
            0xBCC18B79, 0xBA16, 0x442F, {0x80, 0xC4, 0x8A, 0x59, 0xC3, 0x0C, 0x46, 0x3B}
        };
        IShellItemImageFactory* factory = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(
                wPath.c_str(), nullptr, kIidShellItemImageFactory, reinterpret_cast<void**>(&factory)))
            && factory) {
            HBITMAP hBmp = nullptr;
            const SIZE reqSize{px, px};
            HRESULT hr = factory->GetImage(reqSize, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hBmp);
            if (FAILED(hr) || !hBmp) {
                hr = factory->GetImage(reqSize, SIIGBF_ICONONLY, &hBmp);
            }
            if (SUCCEEDED(hr) && hBmp) {
                BITMAP bm{};
                if (GetObjectW(hBmp, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0) {
                    QImage img(bm.bmWidth, bm.bmHeight, QImage::Format_ARGB32);
                    img.fill(Qt::transparent);

                    BITMAPINFO bi{};
                    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                    bi.bmiHeader.biWidth = bm.bmWidth;
                    bi.bmiHeader.biHeight = -bm.bmHeight; // Top-Down
                    bi.bmiHeader.biPlanes = 1;
                    bi.bmiHeader.biBitCount = 32;
                    bi.bmiHeader.biCompression = BI_RGB;

                    HDC hdc = GetDC(nullptr);
                    const int lines = GetDIBits(hdc, hBmp, 0, static_cast<UINT>(bm.bmHeight),
                                                img.bits(), &bi, DIB_RGB_COLORS);
                    ReleaseDC(nullptr, hdc);

                    if (lines > 0) {
                        bool hasAlpha = false;
                        bool isStraightAlpha = false;
                        for (int y = 0; y < img.height(); ++y) {
                            const auto* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
                            for (int x = 0; x < img.width(); ++x) {
                                const int a = qAlpha(row[x]);
                                if (a != 0) {
                                    hasAlpha = true;
                                }
                                if (qRed(row[x]) > a || qGreen(row[x]) > a || qBlue(row[x]) > a) {
                                    isStraightAlpha = true;
                                }
                            }
                        }

                        if (!hasAlpha) {
                            img = img.convertToFormat(QImage::Format_RGB32)
                                     .convertToFormat(QImage::Format_ARGB32_Premultiplied);
                        } else if (isStraightAlpha) {
                            img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                        } else {
                            img.reinterpretAsFormat(QImage::Format_ARGB32_Premultiplied);
                        }
                        hiRes = std::move(img);
                    }
                }
                DeleteObject(hBmp);
            }
            factory->Release();
        }
    }
    if (needUninit) {
        CoUninitialize();
    }
    if (!hiRes.isNull()) {
        if (hiRes.width() != px || hiRes.height() != px) {
            hiRes = hiRes.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return hiRes;
    }

    if (isShellPath) {
        return {};
    }

    HICON hIcon = nullptr;
    static constexpr IID kIidIImageList = {
        0x46EB5926, 0x582E, 0x4017, {0x9F, 0xDF, 0xE8, 0x99, 0x8D, 0xAA, 0x09, 0x50}
    };
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(wPath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX)) {
        IImageList* imgList = nullptr;
        if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, kIidIImageList, reinterpret_cast<void**>(&imgList))) && imgList) {
            imgList->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &hIcon);
            imgList->Release();
        }
    }
    if (!hIcon) {
        SHFILEINFOW fallback{};
        if (SHGetFileInfoW(wPath.c_str(), 0, &fallback, sizeof(fallback), SHGFI_ICON | SHGFI_LARGEICON)) {
            hIcon = fallback.hIcon;
        }
    }
    if (!hIcon) {
        return {};
    }

    QImage img = QImage::fromHICON(hIcon);
    DestroyIcon(hIcon);
    if (img.isNull()) {
        return {};
    }
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (img.width() != px || img.height() != px) {
        img = img.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return img;
#else
    Q_UNUSED(exePath);
    Q_UNUSED(px);
    return {};
#endif
}

QImage AppIconProvider::extractExeIcon(const QString& exePath, int px) const
{
    const QImage raw = extractRawExeIcon(exePath, px);
    if (raw.isNull()) {
        return {};
    }
    const ShapeAnalysis shape = analyzeIconImage(raw);
    if (shape.kind == IconShapeKind::Bleed) {
        return roundClipImage(raw, px);
    }
    if (shape.kind == IconShapeKind::Full) {
        // 裁去自带外围透明留白并按 22.5% 圆角铺满
        const double scale = static_cast<double>(raw.width()) / 64.0;
        const QRect crop(
            std::clamp(static_cast<int>(std::floor(shape.minX * scale)), 0, raw.width() - 1),
            std::clamp(static_cast<int>(std::floor(shape.minY * scale)), 0, raw.height() - 1),
            std::clamp(static_cast<int>(std::ceil(shape.bw * scale)), 1, raw.width()),
            std::clamp(static_cast<int>(std::ceil(shape.bw * scale)), 1, raw.height()));
        const QImage cropped = raw.copy(crop.intersected(raw.rect()));
        return roundClipImage(cropped.scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), px);
    }
    // Jail：返回纯净透明图标，由 QML 矢量圆角白底磁贴承载
    return raw;
}

QImage AppIconProvider::extractLaunchpadIcon(const QString& pathOrShell, int px)
{
    const QImage raw = extractRawExeIcon(pathOrShell, px);
    if (raw.isNull()) {
        return {};
    }
    const ShapeAnalysis shape = analyzeIconImage(raw);
    if (shape.kind == IconShapeKind::Bleed) {
        // 与 macOS 图标视觉尺寸对齐（82% 圆角方块，四周留白 9%）
        QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        const qreal inset = px * 0.09;
        const qreal inner = px - inset * 2.0;
        const QImage clipped = roundClipImage(raw, std::max(16, static_cast<int>(std::round(inner))));
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF(inset, inset, inner, inner), clipped);
        return out;
    }
    if (shape.kind == IconShapeKind::Full) {
        const double scale = static_cast<double>(raw.width()) / 64.0;
        const QRect crop(
            std::clamp(static_cast<int>(std::floor(shape.minX * scale)), 0, raw.width() - 1),
            std::clamp(static_cast<int>(std::floor(shape.minY * scale)), 0, raw.height() - 1),
            std::clamp(static_cast<int>(std::ceil(shape.bw * scale)), 1, raw.width()),
            std::clamp(static_cast<int>(std::ceil(shape.bw * scale)), 1, raw.height()));
        const QImage cropped = raw.copy(crop.intersected(raw.rect()));
        QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        const qreal inset = px * 0.09;
        const qreal inner = px - inset * 2.0;
        const QImage clipped = roundClipImage(
            cropped.scaled(std::max(16, static_cast<int>(std::round(inner))),
                           std::max(16, static_cast<int>(std::round(inner))),
                           Qt::IgnoreAspectRatio, Qt::SmoothTransformation),
            std::max(16, static_cast<int>(std::round(inner))));
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF(inset, inset, inner, inner), clipped);
        return out;
    }
    // Jail：小/不规则 exe 图标放进 macOS 浅色圆角方块底板（inset 9%, radius 22.5%，图标居中占 52%）
    QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal inset = px * 0.09;
    const qreal inner = px - inset * 2.0;
    const QRectF plateRect(inset, inset, inner, inner);
    QLinearGradient grad(plateRect.topLeft(), plateRect.bottomLeft());
    grad.setColorAt(0.0, QColor(255, 255, 255));
    grad.setColorAt(1.0, QColor(236, 236, 240));
    p.setBrush(grad);
    p.setPen(QPen(QColor(0, 0, 0, 26), std::max(1.0, px * 0.008)));
    p.drawRoundedRect(plateRect, inner * 0.225, inner * 0.225);

    const qreal iconSize = px * 0.52;
    const QRectF iconRect((px - iconSize) * 0.5, (px - iconSize) * 0.5, iconSize, iconSize);
    p.drawImage(iconRect, raw);
    return out;
}

QImage AppIconProvider::renderFallbackTile(const QString& label, int px) const
{
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal r = px * 0.22;
    p.setBrush(QColor(58, 123, 213));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, 0, px, px), r, r);

    const QString ch = label.trimmed().isEmpty() ? QStringLiteral("A") : label.trimmed().left(1).toUpper();
    QFont font(QStringLiteral("Segoe UI"), static_cast<int>(px * 0.42), QFont::DemiBold);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, px, px), Qt::AlignCenter, ch);
    return img;
}

} // namespace macglass
