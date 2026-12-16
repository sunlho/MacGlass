#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <chrono>
#include <thread>

namespace macglass {

class PerfMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString logFilePath READ logFilePath CONSTANT)
    Q_PROPERTY(int stallCount READ stallCount NOTIFY stallDetected)

public:
    explicit PerfMonitor(QString userDataDir, QObject* parent = nullptr);
    ~PerfMonitor() override;

    static PerfMonitor* instance();

    QString logFilePath() const { return m_logFilePath; }
    int stallCount() const { return m_stallCount.load(std::memory_order_relaxed); }

    void startWatchdog();
    void stopWatchdog();

    bool isMainThread() const { return std::this_thread::get_id() == m_mainThreadId; }
    const char* swapMainSpan(const char* nextSpan)
    {
        return m_activeMainSpan.exchange(nextSpan, std::memory_order_acq_rel);
    }

    void recordCpp(const char* tag, double elapsedMs, bool mainThread,
                   double warnThresholdMs, const QString& detail = {});

    Q_INVOKABLE void record(const QString& tag, double elapsedMs, const QString& detail = {});
    Q_INVOKABLE QVariantList summary() const;
    Q_INVOKABLE void openLogDir() const;

signals:
    void stallDetected(double stallMs, const QString& activeSpan);

private:
    struct TagStats {
        qint64 count = 0;
        qint64 slowCount = 0;
        double totalMs = 0.0;
        double maxMs = 0.0;
    };

    void appendJsonLine(const QByteArray& line);

    QString m_logDir;
    QString m_logFilePath;
    std::thread::id m_mainThreadId;
    QTimer m_heartbeatTimer;

    std::atomic<qint64> m_lastHeartbeatNs{0};
    std::atomic<const char*> m_activeMainSpan{nullptr};
    std::atomic_bool m_running{false};
    std::atomic_int m_stallCount{0};
    std::thread m_watchdogThread;

    mutable QMutex m_statsMutex;
    QHash<QString, TagStats> m_stats;
    QMutex m_fileMutex;
};

class ScopedPerfSpan {
public:
    ScopedPerfSpan(const char* tag, double warnThresholdMs = -1.0, QString detail = {})
        : m_tag(tag)
        , m_detail(std::move(detail))
        , m_warnThresholdMs(warnThresholdMs)
        , m_start(std::chrono::steady_clock::now())
    {
        if (auto* pm = PerfMonitor::instance()) {
            m_onMain = pm->isMainThread();
            if (m_onMain) {
                m_prevSpan = pm->swapMainSpan(m_tag);
            }
        }
    }

    ~ScopedPerfSpan()
    {
        auto* pm = PerfMonitor::instance();
        if (!pm) return;
        if (m_onMain) {
            pm->swapMainSpan(m_prevSpan);
        }
        const auto elapsed = std::chrono::steady_clock::now() - m_start;
        const double ms = std::chrono::duration<double, std::milli>(elapsed).count();
        const double threshold = m_warnThresholdMs >= 0.0
            ? m_warnThresholdMs
            : (m_onMain ? 16.0 : 200.0);
        pm->recordCpp(m_tag, ms, m_onMain, threshold, m_detail);
    }

    ScopedPerfSpan(const ScopedPerfSpan&) = delete;
    ScopedPerfSpan& operator=(const ScopedPerfSpan&) = delete;

private:
    const char* m_tag = nullptr;
    const char* m_prevSpan = nullptr;
    QString m_detail;
    double m_warnThresholdMs = -1.0;
    bool m_onMain = false;
    std::chrono::steady_clock::time_point m_start;
};

} // namespace macglass

#define MG_PERF_CONCAT_IMPL(a, b) a##b
#define MG_PERF_CONCAT(a, b) MG_PERF_CONCAT_IMPL(a, b)
#define MG_PERF_SCOPE(tagLiteral) \
    ::macglass::ScopedPerfSpan MG_PERF_CONCAT(_mgPerfScope_, __LINE__)(tagLiteral)
#define MG_PERF_SCOPE_EX(tagLiteral, thresholdMs, detailStr) \
    ::macglass::ScopedPerfSpan MG_PERF_CONCAT(_mgPerfScope_, __LINE__)(tagLiteral, thresholdMs, detailStr)
