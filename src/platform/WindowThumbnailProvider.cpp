#include "platform/WindowThumbnailProvider.h"
#include "core/PerfMonitor.h"

#include <QSet>
#include <QThreadPool>
#include <algorithm>
#include <atomic>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace macglass {

QMutex WindowThumbnailProvider::s_mutex;
QHash<quint64, QImage> WindowThumbnailProvider::s_cache;

WindowThumbnailProvider::WindowThumbnailProvider()
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
{
}

QImage WindowThumbnailProvider::captureWindowBitmap(quint64 hwndVal, int maxEdge)
{
    MG_PERF_SCOPE_EX("thumb.capture", 120.0, QString::number(hwndVal));
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        return {};
    }
    if (IsHungAppWindow(hwnd)) {
        return {};
    }

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) {
        return {};
    }
    const int srcW = rc.right - rc.left;
    const int srcH = rc.bottom - rc.top;
    if (srcW < 40 || srcH < 30 || srcW > 8192 || srcH > 8192) {
        return {};
    }

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) {
        return {};
    }
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP hBmp = CreateCompatibleBitmap(screenDc, srcW, srcH);
    HGDIOBJ oldBmp = SelectObject(memDc, hBmp);

    // PW_RENDERFULLCONTENT (2) 支持 DWM / DirectComposition / Electron / Chromium 窗口
    constexpr UINT kPwRenderFullContent = 2;
    BOOL ok = PrintWindow(hwnd, memDc, kPwRenderFullContent);
    if (!ok) {
        ok = PrintWindow(hwnd, memDc, 0);
    }

    auto readBitmap = [&](QImage& outImg) -> bool {
        QImage raw(srcW, srcH, QImage::Format_RGB32);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = srcW;
        bi.bmiHeader.biHeight = -srcH; // Top-Down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        if (GetDIBits(memDc, hBmp, 0, static_cast<UINT>(srcH), raw.bits(), &bi, DIB_RGB_COLORS) <= 0) {
            return false;
        }
        // 抽样检测是否为全黑帧（部分硬件加速窗口如新版微信 PrintWindow 可能返回全黑）
        bool hasNonBlack = false;
        const int stepY = std::max(1, srcH / 16);
        const int stepX = std::max(1, srcW / 16);
        for (int y = stepY; y < srcH && !hasNonBlack; y += stepY) {
            const auto* row = reinterpret_cast<const QRgb*>(raw.constScanLine(y));
            for (int x = stepX; x < srcW; x += stepX) {
                if ((row[x] & 0x00FFFFFFu) != 0) {
                    hasNonBlack = true;
                    break;
                }
            }
        }
        if (!hasNonBlack) {
            return false;
        }
        outImg = (srcW > maxEdge || srcH > maxEdge)
            ? raw.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : std::move(raw);
        return true;
    };

    QImage result;
    bool captured = ok && readBitmap(result);
    // 若 PrintWindow 失败或返回纯黑，且当前窗口正是前台窗口，则直接从桌面 DC 截取真实画面
    if (!captured && GetForegroundWindow() == hwnd) {
        if (BitBlt(memDc, 0, 0, srcW, srcH, screenDc, rc.left, rc.top, SRCCOPY)) {
            readBitmap(result);
        }
    }

    SelectObject(memDc, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
    return result;
#else
    Q_UNUSED(hwndVal);
    Q_UNUSED(maxEdge);
    return {};
#endif
}

bool WindowThumbnailProvider::captureAndCache(quint64 hwnd, int maxEdge)
{
    QImage img = captureWindowBitmap(hwnd, maxEdge);
    if (img.isNull()) {
        return false;
    }
    QMutexLocker lock(&s_mutex);
    s_cache.insert(hwnd, std::move(img));
    return true;
}

void WindowThumbnailProvider::captureAsync(const QVector<quint64>& hwnds, int maxEdge)
{
    if (hwnds.isEmpty()) {
        return;
    }
    static std::atomic_bool s_busy{false};
    if (s_busy.exchange(true)) {
        return;
    }
    QThreadPool::globalInstance()->start([list = hwnds, maxEdge]() {
        for (const quint64 hwnd : list) {
            captureAndCache(hwnd, maxEdge);
        }
        s_busy.store(false);
    });
}

bool WindowThumbnailProvider::hasCachedThumbnail(quint64 hwnd)
{
    QMutexLocker lock(&s_mutex);
    return s_cache.contains(hwnd);
}

void WindowThumbnailProvider::pruneStaleThumbnails(const QSet<quint64>& aliveHwnds)
{
    QMutexLocker lock(&s_mutex);
    for (auto it = s_cache.begin(); it != s_cache.end();) {
        if (!aliveHwnds.contains(it.key())) {
            it = s_cache.erase(it);
        } else {
            ++it;
        }
    }
}

QImage WindowThumbnailProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    // id 格式: "<hwnd>" 或 "<hwnd>?v=<stamp>"
    const QString hwndStr = id.section(QLatin1Char('?'), 0, 0);
    bool ok = false;
    const quint64 hwnd = hwndStr.toULongLong(&ok);
    if (!ok || hwnd == 0) {
        return {};
    }

    const int maxEdge = std::clamp(
        std::max(requestedSize.width(), requestedSize.height()) > 0
            ? std::max(requestedSize.width(), requestedSize.height())
            : 360,
        120, 640);

    // 非最小化窗口优先实时抓最新画面；最小化窗口直接用缓存的最小化前画面
    QImage fresh = captureWindowBitmap(hwnd, maxEdge);
    if (!fresh.isNull()) {
        {
            QMutexLocker lock(&s_mutex);
            s_cache.insert(hwnd, fresh);
        }
        if (size) {
            *size = fresh.size();
        }
        return fresh;
    }

    QMutexLocker lock(&s_mutex);
    const auto it = s_cache.constFind(hwnd);
    if (it != s_cache.constEnd()) {
        if (size) {
            *size = it->size();
        }
        return *it;
    }
    return {};
}

} // namespace macglass
