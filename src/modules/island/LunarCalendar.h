#pragma once

#include <QDate>
#include <QString>
#include <QStringList>

namespace macglass {

struct LunarDateInfo {
    int lunarYear = 0;
    int lunarMonth = 1;
    int lunarDay = 1;
    bool isLeap = false;
    QString yearName;   // 例如 "丙午"
    QString monthBase;  // 例如 "正月" / "冬月" / "腊月"
    QString monthText;  // 例如 "闰六月" / "腊月"
    QString dayName;    // 例如 "初一" / "十五"
};

struct CalendarCellLabel {
    QString text;
    QString kind; // "major" | "fest" | "term" | "month" | "lunar"
};

class LunarCalendar {
public:
    static LunarDateInfo lunarOf(const QDate& date);
    static QString termOf(const QDate& date);
    static QStringList festivalsOf(const QDate& date);
    static CalendarCellLabel cellLabel(const QDate& date);
};

} // namespace macglass
