#include "modules/island/LunarCalendar.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QTimeZone>

#include <cmath>
#include <cstdint>

namespace macglass {

namespace {

// 1900 - 2100 年农历压缩编码表（201 项）：
//   bit 0..3:   闰月月份（1..12，0 表示无闰月）
//   bit 4..15:  农历 1..12 月大小（1=30天, 0=29天，bit15=正月 ... bit4=腊月）
//   bit 16:     闰月大小（1=30天, 0=29天）
constexpr uint32_t kLunarInfo[201] = {
    0x04bd8, 0x04ae0, 0x0a570, 0x054d5, 0x0d260, 0x0d950, 0x16554, 0x056a0, 0x09ad0, 0x055d2,
    0x04ae0, 0x0a5b6, 0x0a4d0, 0x0d250, 0x1d255, 0x0b540, 0x0d6a0, 0x0ada2, 0x095b0, 0x14977,
    0x04970, 0x0a4b0, 0x0b4b5, 0x06a50, 0x06d40, 0x1ab54, 0x02b60, 0x09570, 0x052f2, 0x04970,
    0x06566, 0x0d4a0, 0x0ea50, 0x06e95, 0x05ad0, 0x02b60, 0x186e3, 0x092e0, 0x1c8d7, 0x0c950,
    0x0d4a0, 0x1d8a6, 0x0b550, 0x056a0, 0x1a5b4, 0x025d0, 0x092d0, 0x0d2b2, 0x0a950, 0x0b557,
    0x06ca0, 0x0b550, 0x15355, 0x04da0, 0x0a5b0, 0x14573, 0x052b0, 0x0a9a8, 0x0e950, 0x06aa0,
    0x0aea6, 0x0ab50, 0x04b60, 0x0aae4, 0x0a570, 0x05260, 0x0f263, 0x0d950, 0x05b57, 0x056a0,
    0x096d0, 0x04dd5, 0x04ad0, 0x0a4d0, 0x0d4d4, 0x0d250, 0x0d558, 0x0b540, 0x0b6a0, 0x195a6,
    0x095b0, 0x049b0, 0x0a974, 0x0a4b0, 0x0b27a, 0x06a50, 0x06d40, 0x0af46, 0x0ab60, 0x09570,
    0x04af5, 0x04970, 0x064b0, 0x074a3, 0x0ea50, 0x06b58, 0x05ac0, 0x0ab60, 0x096d5, 0x092e0,
    0x0c960, 0x0d954, 0x0d4a0, 0x0da50, 0x07552, 0x056a0, 0x0abb7, 0x025d0, 0x092d0, 0x0cab5,
    0x0a950, 0x0b4a0, 0x0baa4, 0x0ad50, 0x055d9, 0x04ba0, 0x0a5b0, 0x15176, 0x052b0, 0x0a930,
    0x07954, 0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4e0, 0x0d260, 0x0ea65, 0x0d530,
    0x05aa0, 0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x1d0b6, 0x0d250, 0x0d520, 0x0dd45,
    0x0b5a0, 0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x1b255, 0x06d20, 0x0ada0,
    0x14b63, 0x09370, 0x049f8, 0x04970, 0x064b0, 0x168a6, 0x0ea50, 0x06b20, 0x1a6c4, 0x0aae0,
    0x092e0, 0x0d2e3, 0x0c960, 0x0d557, 0x0d4a0, 0x0da50, 0x05d55, 0x056a0, 0x0a6d0, 0x055d4,
    0x052d0, 0x0a9b8, 0x0a950, 0x0b4a0, 0x0b6a6, 0x0ad50, 0x055a0, 0x0aba4, 0x0a5b0, 0x052b0,
    0x0b273, 0x06930, 0x07337, 0x06aa0, 0x0ad50, 0x14b55, 0x04b60, 0x0a570, 0x054e4, 0x0d160,
    0x0e968, 0x0d520, 0x0daa0, 0x16aa6, 0x056d0, 0x04ae0, 0x0a9d4, 0x0a2d0, 0x0d150, 0x0f252,
    0x0d520
};

constexpr int kLunarMinYear = 1900;
constexpr int kLunarMaxYear = 2100;

int leapMonth(int year)
{
    return static_cast<int>(kLunarInfo[year - kLunarMinYear] & 0x0Fu);
}

int leapDays(int year)
{
    if (leapMonth(year) == 0) {
        return 0;
    }
    return (kLunarInfo[year - kLunarMinYear] & 0x10000u) ? 30 : 29;
}

int monthDays(int year, int month)
{
    return (kLunarInfo[year - kLunarMinYear] & (0x10000u >> month)) ? 30 : 29;
}

int lunarYearDays(int year)
{
    int sum = 348;
    const uint32_t info = kLunarInfo[year - kLunarMinYear];
    for (uint32_t mask = 0x8000u; mask > 0x08u; mask >>= 1) {
        sum += (info & mask) ? 1 : 0;
    }
    return sum + leapDays(year);
}

QString ganzhiYear(int year)
{
    static const QString kStems[10] = {
        QStringLiteral("甲"), QStringLiteral("乙"), QStringLiteral("丙"), QStringLiteral("丁"),
        QStringLiteral("戊"), QStringLiteral("己"), QStringLiteral("庚"), QStringLiteral("辛"),
        QStringLiteral("壬"), QStringLiteral("癸")
    };
    static const QString kBranches[12] = {
        QStringLiteral("子"), QStringLiteral("丑"), QStringLiteral("寅"), QStringLiteral("卯"),
        QStringLiteral("辰"), QStringLiteral("巳"), QStringLiteral("午"), QStringLiteral("未"),
        QStringLiteral("申"), QStringLiteral("酉"), QStringLiteral("戌"), QStringLiteral("亥")
    };
    const int offset = (year - 4) % 60;
    const int idx = (offset + 60) % 60;
    return kStems[idx % 10] + kBranches[idx % 12];
}

QString monthBaseName(int m)
{
    static const QString kMonths[12] = {
        QStringLiteral("正月"), QStringLiteral("二月"), QStringLiteral("三月"), QStringLiteral("四月"),
        QStringLiteral("五月"), QStringLiteral("六月"), QStringLiteral("七月"), QStringLiteral("八月"),
        QStringLiteral("九月"), QStringLiteral("十月"), QStringLiteral("冬月"), QStringLiteral("腊月")
    };
    if (m >= 1 && m <= 12) {
        return kMonths[m - 1];
    }
    return QString::number(m) + QStringLiteral("月");
}

QString lunarDayName(int d)
{
    static const QString kDays[30] = {
        QStringLiteral("初一"), QStringLiteral("初二"), QStringLiteral("初三"), QStringLiteral("初四"),
        QStringLiteral("初五"), QStringLiteral("初六"), QStringLiteral("初七"), QStringLiteral("初八"),
        QStringLiteral("初九"), QStringLiteral("初十"), QStringLiteral("十一"), QStringLiteral("十二"),
        QStringLiteral("十三"), QStringLiteral("十四"), QStringLiteral("十五"), QStringLiteral("十六"),
        QStringLiteral("十七"), QStringLiteral("十八"), QStringLiteral("十九"), QStringLiteral("二十"),
        QStringLiteral("廿一"), QStringLiteral("廿二"), QStringLiteral("廿三"), QStringLiteral("廿四"),
        QStringLiteral("廿五"), QStringLiteral("廿六"), QStringLiteral("廿七"), QStringLiteral("廿八"),
        QStringLiteral("廿九"), QStringLiteral("三十")
    };
    if (d >= 1 && d <= 30) {
        return kDays[d - 1];
    }
    return QString::number(d);
}

// Meeus 太阳视黄经公式（与原版 renderer/lunar.js 1:1 一致）
double sunLon(double jd)
{
    constexpr double kRad = 3.14159265358979323846 / 180.0;
    const double T = (jd - 2451545.0) / 36525.0;
    const double L0 = 280.46646 + 36000.76983 * T + 0.0003032 * T * T;
    const double M = (357.52911 + 35999.05029 * T - 0.0001537 * T * T) * kRad;
    const double C = (1.914602 - 0.004817 * T - 0.000014 * T * T) * std::sin(M)
                   + (0.019993 - 0.000101 * T) * std::sin(2.0 * M)
                   + 0.000289 * std::sin(3.0 * M);
    const double om = (125.04 - 1934.136 * T) * kRad;
    const double lam = L0 + C - 0.00569 - 0.00478 * std::sin(om);
    double r = std::fmod(lam, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    return r;
}

const QHash<QString, QString>& termsOfYear(int year)
{
    static QHash<int, QHash<QString, QString>> s_cache;
    auto it = s_cache.find(year);
    if (it != s_cache.end()) {
        return it.value();
    }

    static const QString kTermNames[24] = {
        QStringLiteral("春分"), QStringLiteral("清明"), QStringLiteral("谷雨"), QStringLiteral("立夏"),
        QStringLiteral("小满"), QStringLiteral("芒种"), QStringLiteral("夏至"), QStringLiteral("小暑"),
        QStringLiteral("大暑"), QStringLiteral("立秋"), QStringLiteral("处暑"), QStringLiteral("白露"),
        QStringLiteral("秋分"), QStringLiteral("寒露"), QStringLiteral("霜降"), QStringLiteral("立冬"),
        QStringLiteral("小雪"), QStringLiteral("大雪"), QStringLiteral("冬至"), QStringLiteral("小寒"),
        QStringLiteral("大寒"), QStringLiteral("立春"), QStringLiteral("雨水"), QStringLiteral("惊蛰")
    };

    QHash<QString, QString> map;
    const qint64 mar20Ms = QDateTime(QDate(year, 3, 20), QTime(0, 0), QTimeZone::utc()).toMSecsSinceEpoch();
    const double jdMar20 = static_cast<double>(mar20Ms) / 86400000.0 + 2440587.5;

    for (int k = -6; k < 21; ++k) {
        double target = std::fmod(k * 15.0, 360.0);
        if (target < 0.0) {
            target += 360.0;
        }
        double jd = jdMar20 + k * 15.0 * 365.2422 / 360.0;
        for (int i = 0; i < 6; ++i) {
            double diff = target - sunLon(jd);
            diff = std::fmod(diff + 540.0, 360.0);
            if (diff < 0.0) {
                diff += 360.0;
            }
            diff -= 180.0;
            jd += diff * 365.2422 / 360.0;
        }
        const qint64 bjMs = static_cast<qint64>(std::llround((jd - 2440587.5) * 86400000.0)) + 8LL * 3600000LL;
        const QDate bjDate = QDateTime::fromMSecsSinceEpoch(bjMs, QTimeZone::utc()).date();
        if (bjDate.year() != year) {
            continue;
        }
        const QString mmdd = QStringLiteral("%1-%2")
                                 .arg(bjDate.month(), 2, 10, QLatin1Char('0'))
                                 .arg(bjDate.day(), 2, 10, QLatin1Char('0'));
        const int idx = ((k % 24) + 24) % 24;
        map.insert(mmdd, kTermNames[idx]);
    }

    auto inserted = s_cache.insert(year, std::move(map));
    return inserted.value();
}

bool isNthWeekday(const QDate& date, int month, int qtDayOfWeek, int n)
{
    if (date.month() != month || date.dayOfWeek() != qtDayOfWeek) {
        return false;
    }
    return ((date.day() - 1) / 7) == (n - 1);
}

} // namespace

LunarDateInfo LunarCalendar::lunarOf(const QDate& date)
{
    LunarDateInfo info;
    if (!date.isValid()) {
        return info;
    }

    // 1900-01-31 为农历 1900 年正月初一
    static const QDate kBaseDate(1900, 1, 31);
    qint64 offset = kBaseDate.daysTo(date);
    if (offset < 0) {
        info.lunarYear = date.year();
        info.yearName = ganzhiYear(date.year());
        info.monthBase = monthBaseName(date.month());
        info.monthText = info.monthBase;
        info.dayName = lunarDayName(date.day());
        return info;
    }

    int year = kLunarMinYear;
    while (year <= kLunarMaxYear) {
        const int yd = lunarYearDays(year);
        if (offset < yd) {
            break;
        }
        offset -= yd;
        ++year;
    }
    if (year > kLunarMaxYear) {
        year = kLunarMaxYear;
    }

    const int leap = leapMonth(year);
    bool isLeap = false;
    int month = 1;
    while (month <= 12) {
        int md = 0;
        if (leap > 0 && month == leap + 1 && !isLeap) {
            --month;
            isLeap = true;
            md = leapDays(year);
        } else {
            md = monthDays(year, month);
        }
        if (offset < md) {
            break;
        }
        offset -= md;
        if (isLeap && month == leap) {
            isLeap = false;
        }
        ++month;
    }

    info.lunarYear = year;
    info.lunarMonth = month;
    info.lunarDay = static_cast<int>(offset) + 1;
    info.isLeap = isLeap;
    info.yearName = ganzhiYear(year);
    info.monthBase = monthBaseName(month);
    info.monthText = isLeap ? (QStringLiteral("闰") + info.monthBase) : info.monthBase;
    info.dayName = lunarDayName(info.lunarDay);
    return info;
}

QString LunarCalendar::termOf(const QDate& date)
{
    if (!date.isValid()) {
        return {};
    }
    const QString mmdd = QStringLiteral("%1-%2")
                             .arg(date.month(), 2, 10, QLatin1Char('0'))
                             .arg(date.day(), 2, 10, QLatin1Char('0'));
    return termsOfYear(date.year()).value(mmdd);
}

QStringList LunarCalendar::festivalsOf(const QDate& date)
{
    if (!date.isValid()) {
        return {};
    }

    static const QHash<QString, QString> kSolarFest = {
        {QStringLiteral("01-01"), QStringLiteral("元旦")},
        {QStringLiteral("02-14"), QStringLiteral("情人节")},
        {QStringLiteral("03-08"), QStringLiteral("妇女节")},
        {QStringLiteral("03-12"), QStringLiteral("植树节")},
        {QStringLiteral("04-01"), QStringLiteral("愚人节")},
        {QStringLiteral("05-01"), QStringLiteral("劳动节")},
        {QStringLiteral("05-04"), QStringLiteral("青年节")},
        {QStringLiteral("06-01"), QStringLiteral("儿童节")},
        {QStringLiteral("07-01"), QStringLiteral("建党节")},
        {QStringLiteral("08-01"), QStringLiteral("建军节")},
        {QStringLiteral("09-10"), QStringLiteral("教师节")},
        {QStringLiteral("10-01"), QStringLiteral("国庆节")},
        {QStringLiteral("12-24"), QStringLiteral("平安夜")},
        {QStringLiteral("12-25"), QStringLiteral("圣诞节")}
    };

    static const QHash<QString, QString> kLunarFest = {
        {QStringLiteral("正月-1"),  QStringLiteral("春节")},
        {QStringLiteral("正月-15"), QStringLiteral("元宵节")},
        {QStringLiteral("二月-2"),  QStringLiteral("龙抬头")},
        {QStringLiteral("五月-5"),  QStringLiteral("端午节")},
        {QStringLiteral("七月-7"),  QStringLiteral("七夕")},
        {QStringLiteral("七月-15"), QStringLiteral("中元节")},
        {QStringLiteral("八月-15"), QStringLiteral("中秋节")},
        {QStringLiteral("九月-9"),  QStringLiteral("重阳节")},
        {QStringLiteral("腊月-8"),  QStringLiteral("腊八节")},
        {QStringLiteral("腊月-23"), QStringLiteral("小年")}
    };

    QStringList out;
    const LunarDateInfo l = lunarOf(date);
    if (!l.isLeap) {
        const QString key = QStringLiteral("%1-%2").arg(l.monthBase).arg(l.lunarDay);
        const QString lf = kLunarFest.value(key);
        if (!lf.isEmpty()) {
            out.push_back(lf);
        }
    }

    // 除夕：明天是正月初一
    const LunarDateInfo tomorrowLunar = lunarOf(date.addDays(1));
    if (!tomorrowLunar.isLeap && tomorrowLunar.lunarMonth == 1 && tomorrowLunar.lunarDay == 1) {
        out.push_back(QStringLiteral("除夕"));
    }

    const QString mmdd = QStringLiteral("%1-%2")
                             .arg(date.month(), 2, 10, QLatin1Char('0'))
                             .arg(date.day(), 2, 10, QLatin1Char('0'));
    const QString sf = kSolarFest.value(mmdd);
    if (!sf.isEmpty()) {
        out.push_back(sf);
    }

    // 母亲节：5 月第 2 个星期日；父亲节：6 月第 3 个星期日
    if (isNthWeekday(date, 5, 7, 2)) {
        out.push_back(QStringLiteral("母亲节"));
    }
    if (isNthWeekday(date, 6, 7, 3)) {
        out.push_back(QStringLiteral("父亲节"));
    }

    const QString t = termOf(date);
    if (t == QLatin1String("清明")) {
        out.prepend(QStringLiteral("清明"));
    }

    return out;
}

CalendarCellLabel LunarCalendar::cellLabel(const QDate& date)
{
    static const QSet<QString> kMajor = {
        QStringLiteral("元旦"), QStringLiteral("春节"), QStringLiteral("除夕"),
        QStringLiteral("元宵节"), QStringLiteral("清明"), QStringLiteral("劳动节"),
        QStringLiteral("端午节"), QStringLiteral("中秋节"), QStringLiteral("国庆节"),
        QStringLiteral("七夕")
    };

    const QStringList fests = festivalsOf(date);
    if (!fests.isEmpty()) {
        const QString& first = fests.first();
        return {first, kMajor.contains(first) ? QStringLiteral("major") : QStringLiteral("fest")};
    }

    const QString term = termOf(date);
    if (!term.isEmpty()) {
        return {term, QStringLiteral("term")};
    }

    const LunarDateInfo l = lunarOf(date);
    if (l.lunarDay == 1) {
        return {l.monthText, QStringLiteral("month")};
    }
    return {l.dayName, QStringLiteral("lunar")};
}

} // namespace macglass
