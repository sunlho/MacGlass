#include "core/PerfMonitor.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <algorithm>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace macglass {

namespace {

PerfMonitor* g_perfInstance = nullptr;

qint64 steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace

PerfMonitor::PerfMonitor(QString userDataDir, QObject* parent)
    : QObject(parent)
    , m_logDir(QDir(userDataDir).filePath(QStringLiteral("logs")))
    , m_logFilePath(QDir(m_logDir).filePath(QStringLiteral("perf.jsonl")))
    , m_mainThreadId(std::this_thread::get_id())
{
    g_perfInstance = this;
    QDir().mkpath(m_logDir);

    m_lastHeartbeatNs.store(steadyNowNs(), std::memory_order_release);
    m_heartbeatTimer.setInterval(50);
    m_heartbeatTimer.setTimerType(Qt::CoarseTimer);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, [this]() {
        m_lastHeartbeatNs.store(steadyNowNs(), std::memory_order_release);
    });
}

PerfMonitor::~PerfMonitor()
{
    stopWatchdog();
    if (g_perfInstance == this) {
        g_perfInstance = nullptr;
    }
}

PerfMonitor* PerfMonitor::instance()
{
    return g_perfInstance;
}

void PerfMonitor::startWatchdog()
{
    if (m_running.exchange(true)) {
        return;
    }
    m_lastHeartbeatNs.store(steadyNowNs(), std::memory_order_release);
    m_heartbeatTimer.start();

    m_watchdogThread = std::thread([this]() {
        bool inStall = false;
        qint64 stallStartNs = 0;
        QString stallSpan;
        bool reportedLiveHang = false;
        qint64 prevLoopNs = steadyNowNs();

        while (m_running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if (!m_running.load(std::memory_order_acquire)) {
                break;
            }
            const qint64 nowNs = steadyNowNs();
            const double loopDeltaMs = static_cast<double>(nowNs - prevLoopNs) / 1e6;
            prevLoopNs = nowNs;

            // 若连独立后台看门狗的 50ms sleep 都被挂起超过 500ms，说明是整个进程被系统/杀软暂停，而非单线程卡死
            if (loopDeltaMs >= 500.0) {
                inStall = false;
                reportedLiveHang = false;
                m_lastHeartbeatNs.store(nowNs, std::memory_order_release);
                nlohmann::json j = {
                    {"ts", QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toStdString()},
                    {"type", "process_suspended"},
                    {"ms", std::round(loopDeltaMs * 10.0) / 10.0},
                };
                appendJsonLine(QByteArray::fromStdString(j.dump() + "\n"));
                continue;
            }

            const qint64 lastNs = m_lastHeartbeatNs.load(std::memory_order_acquire);
            const double gapMs = static_cast<double>(nowNs - lastNs) / 1e6;

            if (gapMs >= 150.0) {
                if (!inStall) {
                    inStall = true;
                    stallStartNs = lastNs;
                    reportedLiveHang = false;
                    const char* sp = m_activeMainSpan.load(std::memory_order_acquire);
                    stallSpan = sp ? QString::fromLatin1(sp) : QStringLiteral("event_loop");
                } else if (stallSpan == QLatin1String("event_loop")) {
                    const char* sp = m_activeMainSpan.load(std::memory_order_acquire);
                    if (sp) stallSpan = QString::fromLatin1(sp);
                }

                // 严重卡死超过 1000ms 时先实时落盘一条，避免用户强杀进程丢现场
                if (!reportedLiveHang && gapMs >= 1000.0) {
                    reportedLiveHang = true;
                    nlohmann::json j = {
                        {"ts", QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toStdString()},
                        {"type", "hang_live"},
                        {"ms", std::round(gapMs * 10.0) / 10.0},
                        {"span", stallSpan.toStdString()},
                    };
                    appendJsonLine(QByteArray::fromStdString(j.dump() + "\n"));
                }
            } else if (inStall) {
                const double totalStallMs = static_cast<double>(lastNs - stallStartNs) / 1e6;
                inStall = false;
                if (totalStallMs >= 150.0) {
                    m_stallCount.fetch_add(1, std::memory_order_relaxed);
                    nlohmann::json j = {
                        {"ts", QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toStdString()},
                        {"type", "stall"},
                        {"ms", std::round(totalStallMs * 10.0) / 10.0},
                        {"span", stallSpan.toStdString()},
                    };
                    appendJsonLine(QByteArray::fromStdString(j.dump() + "\n"));
                    QMetaObject::invokeMethod(this, [this, totalStallMs, stallSpan]() {
                        emit stallDetected(totalStallMs, stallSpan);
                    }, Qt::QueuedConnection);
                }
            }
        }
    });
}

void PerfMonitor::stopWatchdog()
{
    m_heartbeatTimer.stop();
    if (!m_running.exchange(false)) {
        return;
    }
    if (m_watchdogThread.joinable()) {
        m_watchdogThread.join();
    }
}

void PerfMonitor::recordCpp(const char* tag, double elapsedMs, bool mainThread,
                            double warnThresholdMs, const QString& detail)
{
    if (!tag) return;
    const QString key = QString::fromLatin1(tag);
    const bool isSlow = elapsedMs >= warnThresholdMs;
    {
        QMutexLocker lock(&m_statsMutex);
        auto& st = m_stats[key];
        ++st.count;
        st.totalMs += elapsedMs;
        if (elapsedMs > st.maxMs) st.maxMs = elapsedMs;
        if (isSlow) ++st.slowCount;
    }

    if (isSlow) {
        nlohmann::json j = {
            {"ts", QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toStdString()},
            {"type", "slow"},
            {"tag", tag},
            {"ms", std::round(elapsedMs * 10.0) / 10.0},
            {"main", mainThread},
        };
        if (!detail.isEmpty()) {
            j["detail"] = detail.toStdString();
        }
        appendJsonLine(QByteArray::fromStdString(j.dump() + "\n"));
    }
}

void PerfMonitor::record(const QString& tag, double elapsedMs, const QString& detail)
{
    if (tag.isEmpty()) return;
    const bool isSlow = elapsedMs >= 16.0;
    {
        QMutexLocker lock(&m_statsMutex);
        auto& st = m_stats[tag];
        ++st.count;
        st.totalMs += elapsedMs;
        if (elapsedMs > st.maxMs) st.maxMs = elapsedMs;
        if (isSlow) ++st.slowCount;
    }
    if (isSlow) {
        nlohmann::json j = {
            {"ts", QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toStdString()},
            {"type", "qml"},
            {"tag", tag.toStdString()},
            {"ms", std::round(elapsedMs * 10.0) / 10.0},
            {"main", true},
        };
        if (!detail.isEmpty()) {
            j["detail"] = detail.toStdString();
        }
        appendJsonLine(QByteArray::fromStdString(j.dump() + "\n"));
    }
}

QVariantList PerfMonitor::summary() const
{
    QVector<std::pair<QString, TagStats>> rows;
    {
        QMutexLocker lock(&m_statsMutex);
        rows.reserve(m_stats.size());
        for (auto it = m_stats.constBegin(); it != m_stats.constEnd(); ++it) {
            rows.push_back({it.key(), it.value()});
        }
    }
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
        return a.second.maxMs > b.second.maxMs;
    });

    QVariantList out;
    out.reserve(rows.size());
    for (const auto& [tag, st] : rows) {
        QVariantMap m;
        m.insert(QStringLiteral("tag"), tag);
        m.insert(QStringLiteral("count"), st.count);
        m.insert(QStringLiteral("slowCount"), st.slowCount);
        m.insert(QStringLiteral("avgMs"), st.count > 0 ? std::round((st.totalMs / st.count) * 10.0) / 10.0 : 0.0);
        m.insert(QStringLiteral("maxMs"), std::round(st.maxMs * 10.0) / 10.0);
        out.push_back(m);
    }
    return out;
}

void PerfMonitor::openLogDir() const
{
#ifdef _WIN32
    QDir().mkpath(m_logDir);
    const std::wstring wDir = QDir::toNativeSeparators(m_logDir).toStdWString();
    ShellExecuteW(nullptr, L"open", wDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
}

void PerfMonitor::appendJsonLine(const QByteArray& line)
{
    QMutexLocker lock(&m_fileMutex);
    constexpr qint64 kMaxLogBytes = 2 * 1024 * 1024; // 2MB 自动轮转
    QFileInfo fi(m_logFilePath);
    if (fi.exists() && fi.size() >= kMaxLogBytes) {
        const QString prev = QDir(m_logDir).filePath(QStringLiteral("perf.prev.jsonl"));
        QFile::remove(prev);
        QFile::rename(m_logFilePath, prev);
    }
    QFile f(m_logFilePath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append)) {
        f.write(line);
    }
}

} // namespace macglass
