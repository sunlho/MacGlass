#include "modules/island/CalendarService.h"
#include "modules/island/LunarCalendar.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QVariantMap>

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

namespace {

constexpr qint64 kReminderCatchupWindowMs = 20LL * 60LL * 1000LL;
constexpr qint64 kFiredRetentionMs = 3LL * 86400LL * 1000LL;

QString weekdayZh(int qtDayOfWeek)
{
    static const QString kWeek[7] = {
        QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
        QStringLiteral("四"), QStringLiteral("五"), QStringLiteral("六"),
        QStringLiteral("日")
    };
    return kWeek[(qtDayOfWeek - 1 + 7) % 7];
}

QString normalizeHm(const QString& raw)
{
    QString t = raw.trimmed();
    t.replace(QChar(0xFF1A), QLatin1Char(':')); // 兼容中文全角冒号
    const QStringList parts = t.split(QLatin1Char(':'));
    if (parts.size() != 2) {
        return {};
    }
    bool okH = false;
    bool okM = false;
    const int h = parts[0].toInt(&okH);
    const int m = parts[1].toInt(&okM);
    if (!okH || !okM || h < 0 || h > 23 || m < 0 || m > 59) {
        return {};
    }
    return QStringLiteral("%1:%2")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'));
}

} // namespace

CalendarService::CalendarService(QString userDataDir,
                                 ForegroundMonitor* foregroundMonitor,
                                 QObject* parent)
    : QObject(parent)
    , m_userDataDir(std::move(userDataDir))
    , m_foregroundMonitor(foregroundMonitor)
{
    const QDate today = QDate::currentDate();
    m_viewYear = today.year();
    m_viewMonth = today.month();
    m_selectedDate = today;
    m_lastToday = today;

    loadFromHubJson();
    rebuildViewModels();

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(2200);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        if (!m_toastText.isEmpty()) {
            m_toastText.clear();
            emit toastChanged();
        }
    });

    // 每 5 秒检查一次日程提醒（保证到点准时触发），并同步跨天/进行中状态
    m_reminderTimer.setInterval(5 * 1000);
    connect(&m_reminderTimer, &QTimer::timeout, this, [this]() {
        const QDate nowDate = QDate::currentDate();
        if (nowDate != m_lastToday) {
            m_lastToday = nowDate;
            rebuildViewModels();
        } else if (m_selectedDate == nowDate && QTime::currentTime().second() < 5) {
            rebuildViewModels();
        }
        checkReminders();
    });
    m_reminderTimer.start();

    // 启动 5 秒后检查一次 20 分钟窗口内错过的提醒
    QTimer::singleShot(5000, this, &CalendarService::checkReminders);
}

CalendarService::~CalendarService() = default;

QString CalendarService::hubJsonPath() const
{
    return QDir(m_userDataDir).filePath(QStringLiteral("hub.json"));
}

void CalendarService::loadFromHubJson()
{
    QFile f(hubJsonPath());
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject root = doc.object();
    const QJsonArray arr = root.value(QStringLiteral("events")).toArray();
    m_events.clear();
    m_events.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        if (!v.isObject()) {
            continue;
        }
        const QJsonObject o = v.toObject();
        CalendarEvent ev;
        ev.id = o.value(QStringLiteral("id")).toString();
        ev.title = o.value(QStringLiteral("title")).toString();
        ev.location = o.value(QStringLiteral("location")).toString();
        ev.date = o.value(QStringLiteral("date")).toString();
        ev.allDay = o.value(QStringLiteral("allDay")).toBool(false);
        ev.start = o.value(QStringLiteral("start")).toString();
        ev.end = o.value(QStringLiteral("end")).toString();
        ev.remind = o.value(QStringLiteral("remind")).toInt(-1);
        ev.repeat = o.value(QStringLiteral("repeat")).toString(QStringLiteral("none"));
        ev.color = o.value(QStringLiteral("color")).toString(QStringLiteral("#0a84ff"));
        ev.src = o.value(QStringLiteral("src")).toString(QStringLiteral("local"));
        const QJsonArray skipArr = o.value(QStringLiteral("skip")).toArray();
        for (const QJsonValue& sv : skipArr) {
            const QString s = sv.toString();
            if (!s.isEmpty()) {
                ev.skip.push_back(s);
            }
        }
        if (!ev.id.isEmpty() && !ev.title.isEmpty() && QDate::fromString(ev.date, QStringLiteral("yyyy-MM-dd")).isValid()) {
            m_events.push_back(std::move(ev));
        }
    }

    const QJsonObject firedObj = root.value(QStringLiteral("fired")).toObject();
    m_fired.clear();
    for (auto it = firedObj.begin(); it != firedObj.end(); ++it) {
        m_fired.insert(it.key(), static_cast<qint64>(it.value().toDouble(0)));
    }
}

void CalendarService::saveToHubJson(bool saveEvents, bool saveFired) const
{
    QDir().mkpath(m_userDataDir);
    const QString path = hubJsonPath();

    QJsonObject root;
    {
        QFile rf(path);
        if (rf.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(rf.readAll());
            if (doc.isObject()) {
                root = doc.object();
            }
        }
    }

    if (saveEvents) {
        QJsonArray arr;
        for (const CalendarEvent& ev : m_events) {
            QJsonObject o;
            o.insert(QStringLiteral("id"), ev.id);
            o.insert(QStringLiteral("title"), ev.title);
            o.insert(QStringLiteral("location"), ev.location);
            o.insert(QStringLiteral("date"), ev.date);
            o.insert(QStringLiteral("allDay"), ev.allDay);
            o.insert(QStringLiteral("start"), ev.start);
            o.insert(QStringLiteral("end"), ev.end);
            o.insert(QStringLiteral("remind"), ev.remind);
            o.insert(QStringLiteral("repeat"), ev.repeat);
            o.insert(QStringLiteral("color"), ev.color);
            o.insert(QStringLiteral("src"), ev.src);
            QJsonArray skipArr;
            for (const QString& s : ev.skip) {
                skipArr.push_back(s);
            }
            o.insert(QStringLiteral("skip"), skipArr);
            arr.push_back(o);
        }
        root.insert(QStringLiteral("events"), arr);
    }

    if (saveFired) {
        QJsonObject firedObj;
        for (auto it = m_fired.constBegin(); it != m_fired.constEnd(); ++it) {
            firedObj.insert(it.key(), static_cast<double>(it.value()));
        }
        root.insert(QStringLiteral("fired"), firedObj);
    }

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    const QString tmpPath = path + QStringLiteral(".tmp");
    QFile wf(tmpPath);
    if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        wf.write(payload);
        wf.close();
        QFile::remove(path);
        if (!QFile::rename(tmpPath, path)) {
            QFile fallback(path);
            if (fallback.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                fallback.write(payload);
            }
        }
    }
}

bool CalendarService::occursOn(const CalendarEvent& ev, const QDate& date)
{
    const QString ds = date.toString(QStringLiteral("yyyy-MM-dd"));
    if (ds < ev.date) {
        return false;
    }
    if (ev.skip.contains(ds)) {
        return false;
    }
    const QDate base = QDate::fromString(ev.date, QStringLiteral("yyyy-MM-dd"));
    if (!base.isValid()) {
        return false;
    }
    if (ev.repeat == QLatin1String("daily")) {
        return true;
    }
    if (ev.repeat == QLatin1String("weekdays")) {
        return date.dayOfWeek() >= 1 && date.dayOfWeek() <= 5;
    }
    if (ev.repeat == QLatin1String("weekly")) {
        return base.dayOfWeek() == date.dayOfWeek();
    }
    if (ev.repeat == QLatin1String("monthly")) {
        return base.day() == date.day();
    }
    if (ev.repeat == QLatin1String("yearly")) {
        return base.month() == date.month() && base.day() == date.day();
    }
    return ds == ev.date;
}

QString CalendarService::formatRemind(int minutes)
{
    if (minutes < 0) {
        return {};
    }
    if (minutes == 0) {
        return QStringLiteral("日程开始时");
    }
    if (minutes % 1440 == 0) {
        return QStringLiteral("提前 %1 天").arg(minutes / 1440);
    }
    if (minutes % 60 == 0) {
        return QStringLiteral("提前 %1 小时").arg(minutes / 60);
    }
    return QStringLiteral("提前 %1 分钟").arg(minutes);
}

QString CalendarService::formatRepeat(const QString& repeat)
{
    if (repeat == QLatin1String("daily")) return QStringLiteral("每天");
    if (repeat == QLatin1String("weekdays")) return QStringLiteral("工作日");
    if (repeat == QLatin1String("weekly")) return QStringLiteral("每周");
    if (repeat == QLatin1String("monthly")) return QStringLiteral("每月");
    if (repeat == QLatin1String("yearly")) return QStringLiteral("每年");
    return {};
}

int CalendarService::parseHmMinutes(const QString& hm)
{
    const QStringList p = hm.split(QLatin1Char(':'));
    if (p.size() != 2) {
        return 0;
    }
    return p[0].toInt() * 60 + p[1].toInt();
}

QVector<const CalendarService::CalendarEvent*> CalendarService::eventsOnDate(const QDate& date) const
{
    QVector<const CalendarEvent*> result;
    for (const CalendarEvent& ev : m_events) {
        if (occursOn(ev, date)) {
            result.push_back(&ev);
        }
    }
    std::sort(result.begin(), result.end(), [](const CalendarEvent* a, const CalendarEvent* b) {
        if (a->allDay != b->allDay) {
            return a->allDay;
        }
        return a->start < b->start;
    });
    return result;
}

void CalendarService::rebuildViewModels()
{
    const QDate today = QDate::currentDate();
    const QTime nowTime = QTime::currentTime();
    const int nowMin = nowTime.hour() * 60 + nowTime.minute();

    // 左侧月历副标题（干支年 + 农历月）
    const LunarDateInfo midLunar = LunarCalendar::lunarOf(QDate(m_viewYear, m_viewMonth, 15));
    m_monthLunarSubtitle = QStringLiteral("%1年 %2").arg(midLunar.yearName, midLunar.monthText);

    // 42 格月历网格（周一起始）
    const QDate firstOfMonth(m_viewYear, m_viewMonth, 1);
    const int offset = firstOfMonth.dayOfWeek() - 1; // Mon=0 .. Sun=6
    const QDate gridStart = firstOfMonth.addDays(-offset);

    QVariantList cells;
    cells.reserve(42);
    for (int i = 0; i < 42; ++i) {
        const QDate d = gridStart.addDays(i);
        const CalendarCellLabel lab = LunarCalendar::cellLabel(d);
        const int evCount = eventsOnDate(d).size();

        QVariantMap cell;
        cell.insert(QStringLiteral("ymd"), d.toString(QStringLiteral("yyyy-MM-dd")));
        cell.insert(QStringLiteral("day"), d.day());
        cell.insert(QStringLiteral("label"), lab.text);
        cell.insert(QStringLiteral("labelKind"), lab.kind);
        cell.insert(QStringLiteral("isOtherMonth"), d.month() != m_viewMonth);
        cell.insert(QStringLiteral("isWeekend"), d.dayOfWeek() >= 6);
        cell.insert(QStringLiteral("isToday"), d == today);
        cell.insert(QStringLiteral("isSelected"), d == m_selectedDate);
        cell.insert(QStringLiteral("dotCount"), std::min(3, evCount));
        cells.push_back(cell);
    }
    m_monthCells = std::move(cells);

    // 右侧所选日期标题与农历/节日/节气
    const qint64 diff = today.daysTo(m_selectedDate);
    if (diff == 0) {
        m_dayRelativeText = QStringLiteral("今天");
    } else if (diff == 1) {
        m_dayRelativeText = QStringLiteral("明天");
    } else if (diff == -1) {
        m_dayRelativeText = QStringLiteral("昨天");
    } else if (diff > 0) {
        m_dayRelativeText = QStringLiteral("%1 天后").arg(diff);
    } else {
        m_dayRelativeText = QStringLiteral("%1 天前").arg(-diff);
    }

    m_dayTitle = QStringLiteral("%1月%2日 星期%3")
                     .arg(m_selectedDate.month())
                     .arg(m_selectedDate.day())
                     .arg(weekdayZh(m_selectedDate.dayOfWeek()));

    const LunarDateInfo selLunar = LunarCalendar::lunarOf(m_selectedDate);
    QStringList extras = LunarCalendar::festivalsOf(m_selectedDate);
    const QString term = LunarCalendar::termOf(m_selectedDate);
    if (!term.isEmpty() && !extras.contains(term)) {
        extras.push_back(term);
    }
    QString sub = QStringLiteral("农历%1%2").arg(selLunar.monthText, selLunar.dayName);
    if (!extras.isEmpty()) {
        sub += QStringLiteral(" · ") + extras.join(QStringLiteral(" · "));
    }
    m_dayLunarSubtitle = sub;

    // 当日日程列表
    const bool isToday = (m_selectedDate == today);
    QVariantList dayList;
    const auto evPtrs = eventsOnDate(m_selectedDate);
    dayList.reserve(evPtrs.size());
    for (const CalendarEvent* ev : evPtrs) {
        const int sm = ev->start.isEmpty() ? 0 : parseHmMinutes(ev->start);
        const int em = ev->end.isEmpty() ? (sm + 60) : parseHmMinutes(ev->end);
        const bool isPast = isToday && !ev->allDay && em <= nowMin;
        const bool isNow = isToday && !ev->allDay && sm <= nowMin && nowMin < em;

        QVariantMap item;
        item.insert(QStringLiteral("id"), ev->id);
        item.insert(QStringLiteral("title"), ev->title);
        item.insert(QStringLiteral("location"), ev->location);
        item.insert(QStringLiteral("date"), ev->date);
        item.insert(QStringLiteral("allDay"), ev->allDay);
        item.insert(QStringLiteral("start"), ev->start);
        item.insert(QStringLiteral("end"), ev->end);
        item.insert(QStringLiteral("remind"), ev->remind);
        item.insert(QStringLiteral("remindText"), formatRemind(ev->remind));
        item.insert(QStringLiteral("repeat"), ev->repeat);
        item.insert(QStringLiteral("repeatText"), formatRepeat(ev->repeat));
        item.insert(QStringLiteral("isRepeating"), ev->repeat != QLatin1String("none") && !ev->repeat.isEmpty());
        item.insert(QStringLiteral("color"), ev->color.isEmpty() ? QStringLiteral("#0a84ff") : ev->color);
        item.insert(QStringLiteral("isPast"), isPast);
        item.insert(QStringLiteral("isNow"), isNow);
        dayList.push_back(item);
    }
    m_dayEvents = std::move(dayList);

    emit calendarChanged();
}

void CalendarService::prevMonth()
{
    const QDate prev = QDate(m_viewYear, m_viewMonth, 1).addMonths(-1);
    m_viewYear = prev.year();
    m_viewMonth = prev.month();
    rebuildViewModels();
}

void CalendarService::nextMonth()
{
    const QDate next = QDate(m_viewYear, m_viewMonth, 1).addMonths(1);
    m_viewYear = next.year();
    m_viewMonth = next.month();
    rebuildViewModels();
}

void CalendarService::goToday()
{
    const QDate today = QDate::currentDate();
    m_viewYear = today.year();
    m_viewMonth = today.month();
    m_selectedDate = today;
    rebuildViewModels();
}

void CalendarService::selectDate(const QString& ymd)
{
    const QDate d = QDate::fromString(ymd, QStringLiteral("yyyy-MM-dd"));
    if (!d.isValid()) {
        return;
    }
    m_selectedDate = d;
    m_viewYear = d.year();
    m_viewMonth = d.month();
    rebuildViewModels();
}

void CalendarService::refreshNow()
{
    rebuildViewModels();
}

QString CalendarService::defaultStartTime() const
{
    const int h = std::min(23, QTime::currentTime().hour() + 1);
    return QStringLiteral("%1:00").arg(h, 2, 10, QLatin1Char('0'));
}

QString CalendarService::defaultEndTime() const
{
    const int h = std::min(23, QTime::currentTime().hour() + 1);
    return (h < 23)
        ? QStringLiteral("%1:00").arg(h + 1, 2, 10, QLatin1Char('0'))
        : QStringLiteral("23:59");
}

bool CalendarService::saveEvent(const QString& id,
                                const QString& title,
                                const QString& location,
                                const QString& dateYmd,
                                bool allDay,
                                const QString& startHm,
                                const QString& endHm,
                                int remindMinutes,
                                const QString& repeat,
                                const QString& color)
{
    const QString cleanTitle = title.trimmed().left(120);
    if (cleanTitle.isEmpty()) {
        return false;
    }

    QDate targetDate = QDate::fromString(dateYmd.trimmed(), QStringLiteral("yyyy-MM-dd"));
    if (!targetDate.isValid()) {
        targetDate = m_selectedDate;
    }

    const QString cleanStart = allDay ? QString() : normalizeHm(startHm);
    QString cleanEnd = allDay ? QString() : normalizeHm(endHm);
    if (!allDay && !cleanStart.isEmpty() && !cleanEnd.isEmpty() && cleanEnd <= cleanStart) {
        cleanEnd.clear();
    }

    QStringList existingSkip;
    QString existingSrc = QStringLiteral("local");
    bool isEdit = false;
    if (!id.isEmpty()) {
        for (int i = 0; i < m_events.size(); ++i) {
            if (m_events[i].id == id) {
                existingSkip = m_events[i].skip;
                existingSrc = m_events[i].src;
                m_events.removeAt(i);
                isEdit = true;
                break;
            }
        }
    }

    CalendarEvent ev;
    ev.id = id.isEmpty()
        ? QStringLiteral("e-%1%2")
              .arg(QDateTime::currentMSecsSinceEpoch(), 0, 36)
              .arg(QRandomGenerator::global()->bounded(1000, 9999))
        : id;
    ev.title = cleanTitle;
    ev.location = location.trimmed().left(80);
    ev.date = targetDate.toString(QStringLiteral("yyyy-MM-dd"));
    ev.allDay = allDay;
    ev.start = allDay ? QString() : (cleanStart.isEmpty() ? defaultStartTime() : cleanStart);
    ev.end = cleanEnd;
    ev.remind = remindMinutes;
    ev.repeat = repeat.isEmpty() ? QStringLiteral("none") : repeat;
    ev.color = color.isEmpty() ? QStringLiteral("#0a84ff") : color;
    ev.src = existingSrc;
    ev.skip = existingSkip;

    const QString savedId = ev.id;
    m_events.push_back(std::move(ev));
    // 编辑或新建后清除该日程旧的已触发记录，允许修改时间/提醒后重新触发
    const QString prefix = QStringLiteral("ev:%1:").arg(savedId);
    bool clearedFired = false;
    for (auto it = m_fired.begin(); it != m_fired.end();) {
        if (it.key().startsWith(prefix)) {
            it = m_fired.erase(it);
            clearedFired = true;
        } else {
            ++it;
        }
    }
    saveToHubJson(true, clearedFired);

    m_selectedDate = targetDate;
    m_viewYear = targetDate.year();
    m_viewMonth = targetDate.month();
    rebuildViewModels();
    showToast(isEdit ? QStringLiteral("已保存") : QStringLiteral("已添加日程"));
    QTimer::singleShot(300, this, &CalendarService::checkReminders);
    return true;
}

void CalendarService::deleteEvent(const QString& id, bool onlyThisDay)
{
    const QString sel = selectedDate();
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].id != id) {
            continue;
        }
        if (onlyThisDay && m_events[i].repeat != QLatin1String("none")) {
            if (!m_events[i].skip.contains(sel)) {
                m_events[i].skip.push_back(sel);
            }
        } else {
            m_events.removeAt(i);
        }
        saveToHubJson(true, false);
        rebuildViewModels();
        showToast(QStringLiteral("已删除"));
        return;
    }
}

void CalendarService::checkReminders()
{
    if (m_foregroundMonitor && m_foregroundMonitor->gameFullscreen()) {
        return;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const QDate today = QDate::currentDate();
    const QDate checkDates[2] = {today, today.addDays(1)};
    bool firedChanged = false;

    for (const QDate& d : checkDates) {
        const QString ds = d.toString(QStringLiteral("yyyy-MM-dd"));
        for (const CalendarEvent* ev : eventsOnDate(d)) {
            if (ev->remind < 0) {
                continue;
            }
            const QString hm = ev->allDay ? QStringLiteral("09:00") : ev->start;
            const int minsOfDay = parseHmMinutes(hm);
            const QDateTime startDt(d, QTime(minsOfDay / 60, minsOfDay % 60));
            const qint64 startMs = startDt.toMSecsSinceEpoch();
            const qint64 fireAtMs = startMs - static_cast<qint64>(ev->remind) * 60000LL;

            if (nowMs >= fireAtMs && (nowMs - fireAtMs) < kReminderCatchupWindowMs && nowMs < startMs + 30LL * 60000LL) {
                const QString key = QStringLiteral("ev:%1:%2").arg(ev->id, ds);
                if (m_fired.contains(key)) {
                    continue;
                }
                m_fired.insert(key, nowMs);
                firedChanged = true;

                QString body;
                if (ev->allDay) {
                    body = QStringLiteral("今天 · 全天");
                } else {
                    const int minsLeft = static_cast<int>((startMs - nowMs + 30000LL) / 60000LL);
                    body = ev->start;
                    if (!ev->end.isEmpty()) {
                        body += QStringLiteral(" – ") + ev->end;
                    }
                    if (!ev->location.isEmpty()) {
                        body += QStringLiteral(" · ") + ev->location;
                    }
                    body += (minsLeft > 0)
                        ? QStringLiteral("（%1 分钟后）").arg(minsLeft)
                        : QStringLiteral("（现在）");
                }

                qInfo() << "[CalendarService] Reminder triggered:" << ev->title << body;
#ifdef _WIN32
                MessageBeep(MB_ICONASTERISK);
#endif
                emit reminderTriggered(
                    ev->title,
                    body,
                    ev->color.isEmpty() ? QStringLiteral("#0A84FF") : ev->color);
            }
        }
    }

    if (firedChanged) {
        const qint64 cutoff = nowMs - kFiredRetentionMs;
        for (auto it = m_fired.begin(); it != m_fired.end();) {
            if (it.value() < cutoff) {
                it = m_fired.erase(it);
            } else {
                ++it;
            }
        }
        saveToHubJson(false, true);
    }
}

void CalendarService::showToast(const QString& msg)
{
    m_toastText = msg;
    emit toastChanged();
    m_toastTimer.start();
}

} // namespace macglass
