#pragma once

#include <QDate>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>

#include "platform/ForegroundMonitor.h"

namespace macglass {

class CalendarService : public QObject {
    Q_OBJECT

    Q_PROPERTY(int viewYear READ viewYear NOTIFY calendarChanged)
    Q_PROPERTY(int viewMonth READ viewMonth NOTIFY calendarChanged)
    Q_PROPERTY(QString monthLunarSubtitle READ monthLunarSubtitle NOTIFY calendarChanged)

    Q_PROPERTY(QString selectedDate READ selectedDate NOTIFY calendarChanged)
    Q_PROPERTY(QString dayTitle READ dayTitle NOTIFY calendarChanged)
    Q_PROPERTY(QString dayRelativeText READ dayRelativeText NOTIFY calendarChanged)
    Q_PROPERTY(QString dayLunarSubtitle READ dayLunarSubtitle NOTIFY calendarChanged)

    Q_PROPERTY(QVariantList monthCells READ monthCells NOTIFY calendarChanged)
    Q_PROPERTY(QVariantList dayEvents READ dayEvents NOTIFY calendarChanged)
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)

public:
    explicit CalendarService(QString userDataDir,
                             ForegroundMonitor* foregroundMonitor = nullptr,
                             QObject* parent = nullptr);
    ~CalendarService() override;

    int viewYear() const { return m_viewYear; }
    int viewMonth() const { return m_viewMonth; }
    QString monthLunarSubtitle() const { return m_monthLunarSubtitle; }

    QString selectedDate() const { return m_selectedDate.toString(QStringLiteral("yyyy-MM-dd")); }
    QString dayTitle() const { return m_dayTitle; }
    QString dayRelativeText() const { return m_dayRelativeText; }
    QString dayLunarSubtitle() const { return m_dayLunarSubtitle; }

    QVariantList monthCells() const { return m_monthCells; }
    QVariantList dayEvents() const { return m_dayEvents; }
    QString toastText() const { return m_toastText; }

    Q_INVOKABLE void prevMonth();
    Q_INVOKABLE void nextMonth();
    Q_INVOKABLE void goToday();
    Q_INVOKABLE void selectDate(const QString& ymd);
    Q_INVOKABLE void refreshNow();

    Q_INVOKABLE QString defaultStartTime() const;
    Q_INVOKABLE QString defaultEndTime() const;

    Q_INVOKABLE bool saveEvent(const QString& id,
                               const QString& title,
                               const QString& location,
                               const QString& dateYmd,
                               bool allDay,
                               const QString& startHm,
                               const QString& endHm,
                               int remindMinutes,
                               const QString& repeat,
                               const QString& color);

    Q_INVOKABLE void deleteEvent(const QString& id, bool onlyThisDay);

signals:
    void calendarChanged();
    void toastChanged();
    void reminderTriggered(const QString& title, const QString& body, const QString& accent);

private:
    struct CalendarEvent {
        QString id;
        QString title;
        QString location;
        QString date;      // "yyyy-MM-dd"
        bool allDay = false;
        QString start;     // "HH:mm"
        QString end;       // "HH:mm"
        int remind = -1;   // -1 不提醒, 0 开始时, 5/10/15/30/60/1440 分钟
        QString repeat = QStringLiteral("none"); // none | daily | weekdays | weekly | monthly | yearly
        QString color = QStringLiteral("#0a84ff");
        QString src = QStringLiteral("local");
        QStringList skip;  // 重复日程跳过的具体日期 "yyyy-MM-dd"
    };

    QString hubJsonPath() const;
    void loadFromHubJson();
    void saveToHubJson(bool saveEvents, bool saveFired) const;

    static bool occursOn(const CalendarEvent& ev, const QDate& date);
    static QString formatRemind(int minutes);
    static QString formatRepeat(const QString& repeat);
    static int parseHmMinutes(const QString& hm);

    QVector<const CalendarEvent*> eventsOnDate(const QDate& date) const;
    void rebuildViewModels();
    void checkReminders();
    void showToast(const QString& msg);

    QString m_userDataDir;
    ForegroundMonitor* m_foregroundMonitor = nullptr;

    int m_viewYear = 2026;
    int m_viewMonth = 1;
    QDate m_selectedDate;
    QDate m_lastToday;

    QVector<CalendarEvent> m_events;
    QHash<QString, qint64> m_fired;

    QString m_monthLunarSubtitle;
    QString m_dayTitle;
    QString m_dayRelativeText;
    QString m_dayLunarSubtitle;
    QVariantList m_monthCells;
    QVariantList m_dayEvents;
    QString m_toastText;

    QTimer m_reminderTimer;
    QTimer m_toastTimer;
};

} // namespace macglass
