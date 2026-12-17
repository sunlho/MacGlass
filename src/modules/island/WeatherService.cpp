#include "modules/island/WeatherService.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <limits>

namespace macglass {

namespace {

constexpr qint64 kWeatherCacheMs = 10 * 60 * 1000;
constexpr int kWeatherTimeoutMs = 9000;
constexpr int kLocateTimeoutMs = 6000;

QString buildCloudPath(double dx, double dy, const QString& fill)
{
    return QStringLiteral(
               "<path transform=\"translate(%1 %2)\" "
               "d=\"M9.5 25h14.5a5.5 5.5 0 0 0 .7-10.95A7.6 7.6 0 0 0 10.2 16a4.6 4.6 0 0 0-.7 9z\" "
               "fill=\"%3\"/>")
        .arg(dx, 0, 'f', 1)
        .arg(dy, 0, 'f', 1)
        .arg(fill);
}

QString buildSunCircle(double cx, double cy, double r)
{
    return QStringLiteral("<circle cx=\"%1\" cy=\"%2\" r=\"%3\" fill=\"#ffd60a\"/>")
        .arg(cx, 0, 'f', 1)
        .arg(cy, 0, 'f', 1)
        .arg(r, 0, 'f', 1);
}

QString buildMoonPath(double cx, double cy)
{
    return QStringLiteral(
               "<path d=\"M%1 %2a7.5 7.5 0 1 0 6 11.5 6 6 0 0 1-6-11.5z\" fill=\"#f2f2f7\"/>")
        .arg(cx + 4.0, 0, 'f', 1)
        .arg(cy - 7.0, 0, 'f', 1);
}

QByteArray buildWeatherGlyphSvg(const QString& kind)
{
    QString body;
    if (kind == QLatin1String("sun")) {
        body = buildSunCircle(16, 16, 7);
        body += QStringLiteral("<g stroke=\"#ffd60a\" stroke-width=\"2\" stroke-linecap=\"round\">");
        constexpr int angles[8] = {0, 45, 90, 135, 180, 225, 270, 315};
        constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
        for (int a : angles) {
            const double ra = a * kDegToRad;
            const double x1 = 16.0 + 10.5 * std::cos(ra);
            const double y1 = 16.0 + 10.5 * std::sin(ra);
            const double x2 = 16.0 + 13.5 * std::cos(ra);
            const double y2 = 16.0 + 13.5 * std::sin(ra);
            body += QStringLiteral("<line x1=\"%1\" y1=\"%2\" x2=\"%3\" y2=\"%4\"/>")
                        .arg(x1, 0, 'f', 2)
                        .arg(y1, 0, 'f', 2)
                        .arg(x2, 0, 'f', 2)
                        .arg(y2, 0, 'f', 2);
        }
        body += QStringLiteral("</g>");
    } else if (kind == QLatin1String("moon")) {
        body = buildMoonPath(13, 16);
    } else if (kind == QLatin1String("sunCloud")) {
        body = buildSunCircle(20, 11, 6) + buildCloudPath(-2, 2, QStringLiteral("#ffffff"));
    } else if (kind == QLatin1String("moonCloud")) {
        body = QStringLiteral("<g transform=\"translate(6 -4) scale(0.8)\">")
            + buildMoonPath(13, 16)
            + QStringLiteral("</g>")
            + buildCloudPath(-2, 2, QStringLiteral("#ffffff"));
    } else if (kind == QLatin1String("cloud")) {
        body = QStringLiteral("<g opacity=\"0.65\">")
            + buildCloudPath(4, -4, QStringLiteral("#d1d1d6"))
            + QStringLiteral("</g>")
            + buildCloudPath(-1, 1, QStringLiteral("#ffffff"));
    } else if (kind == QLatin1String("fog")) {
        body = buildCloudPath(0, -3, QStringLiteral("#d1d1d6"))
            + QStringLiteral(
                  "<g stroke=\"#ffffff\" stroke-width=\"2\" stroke-linecap=\"round\" opacity=\"0.85\">"
                  "<path d=\"M7 26h18M10 30h12\"/></g>");
    } else if (kind == QLatin1String("rain")) {
        body = buildCloudPath(0, -3, QStringLiteral("#ffffff"))
            + QStringLiteral(
                  "<g stroke=\"#64d2ff\" stroke-width=\"2\" stroke-linecap=\"round\">"
                  "<path d=\"M11 26l-1.5 4M16 26l-1.5 4M21 26l-1.5 4\"/></g>");
    } else if (kind == QLatin1String("snow")) {
        body = buildCloudPath(0, -3, QStringLiteral("#ffffff"))
            + QStringLiteral(
                  "<g fill=\"#ffffff\">"
                  "<circle cx=\"11\" cy=\"28\" r=\"1.4\"/>"
                  "<circle cx=\"16\" cy=\"30\" r=\"1.4\"/>"
                  "<circle cx=\"21\" cy=\"28\" r=\"1.4\"/></g>");
    } else if (kind == QLatin1String("storm")) {
        body = buildCloudPath(0, -3, QStringLiteral("#d1d1d6"))
            + QStringLiteral(
                  "<path d=\"M17 23l-4 6h3.5l-2 5 5.5-7h-3.5l2-4z\" fill=\"#ffd60a\"/>");
    } else {
        body = buildCloudPath(-1, 1, QStringLiteral("#ffffff"));
    }

    return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 32\">%1</svg>")
        .arg(body)
        .toUtf8();
}

QByteArray buildUiIconSvg(const QString& name, const QString& color)
{
    QString paths;
    if (name == QLatin1String("location")) {
        paths = QStringLiteral("<path d=\"M20 4 4 11l7 2 2 7z\"/>");
    } else if (name == QLatin1String("reset")) {
        paths = QStringLiteral(
            "<path d=\"M4.5 12a7.5 7.5 0 1 0 2.2-5.3\"/><path d=\"M4.5 4.5v4h4\"/>");
    } else if (name == QLatin1String("sunrise")) {
        paths = QStringLiteral(
            "<path d=\"M4 18h16M7 18a5 5 0 0 1 10 0M12 4v4M9.5 6.5 12 4l2.5 2.5M5 11l1.4 1.4M19 11l-1.4 1.4\"/>");
    } else if (name == QLatin1String("sunset")) {
        paths = QStringLiteral(
            "<path d=\"M4 18h16M7 18a5 5 0 0 1 10 0M12 4v4M9.5 5.5 12 8l2.5-2.5M5 11l1.4 1.4M19 11l-1.4 1.4\"/>");
    } else if (name == QLatin1String("wind")) {
        paths = QStringLiteral(
            "<path d=\"M3.5 9h11a2.8 2.8 0 1 0-2.8-2.8M3.5 13.5h15a2.8 2.8 0 1 1-2.8 2.8M3.5 18h7\"/>");
    } else if (name == QLatin1String("humidity")) {
        paths = QStringLiteral(
            "<path d=\"M12 3.5s6 6.4 6 10.6a6 6 0 0 1-12 0C6 9.9 12 3.5 12 3.5z\"/>"
            "<path d=\"M9.5 14.5a2.5 2.5 0 0 0 2.5 2.5\"/>");
    } else if (name == QLatin1String("thermo")) {
        paths = QStringLiteral("<path d=\"M10 14.5V5a2 2 0 0 1 4 0v9.5a4 4 0 1 1-4 0z\"/>");
    } else if (name == QLatin1String("uv")) {
        paths = QStringLiteral(
            "<circle cx=\"12\" cy=\"12\" r=\"4\"/>"
            "<path d=\"M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M5.6 18.4 7 17M17 7l1.4-1.4\"/>");
    } else {
        return {};
    }

    return QStringLiteral(
               "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" "
               "fill=\"none\" stroke=\"%1\" stroke-width=\"2\" "
               "stroke-linecap=\"round\" stroke-linejoin=\"round\">%2</svg>")
        .arg(color, paths)
        .toUtf8();
}

} // namespace

// ============================================================================
// WeatherService
// ============================================================================

WeatherService::WeatherService(QString userDataDir, QObject* parent)
    : QObject(parent)
    , m_userDataDir(std::move(userDataDir))
{
    loadSavedCity();

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(2600);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        if (!m_toastText.isEmpty()) {
            m_toastText.clear();
            emit toastChanged();
        }
    });

    // 与原版一致：启动 8 秒后静默拉一次天气，之后每 30 分钟自动更新
    m_autoRefreshTimer.setInterval(30 * 60 * 1000);
    connect(&m_autoRefreshTimer, &QTimer::timeout, this, [this]() {
        if (m_hasCity) {
            refresh(false);
        }
    });
    m_autoRefreshTimer.start();

    if (m_hasCity) {
        QTimer::singleShot(8000, this, [this]() {
            if (m_hasCity && !m_hasData && !m_loading) {
                refresh(false);
            }
        });
    }
}

WeatherService::~WeatherService() = default;

QString WeatherService::hubJsonPath() const
{
    return QDir(m_userDataDir).filePath(QStringLiteral("hub.json"));
}

void WeatherService::loadSavedCity()
{
    QFile f(hubJsonPath());
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject weatherObj = doc.object().value(QStringLiteral("weather")).toObject();
    const QJsonObject cityObj = weatherObj.value(QStringLiteral("city")).toObject();
    const QString name = cityObj.value(QStringLiteral("name")).toString().trimmed();
    const QJsonValue latVal = cityObj.value(QStringLiteral("lat"));
    const QJsonValue lonVal = cityObj.value(QStringLiteral("lon"));
    if (!name.isEmpty() && latVal.isDouble() && lonVal.isDouble()) {
        m_hasCity = true;
        m_cityName = name;
        m_cityAdmin1 = cityObj.value(QStringLiteral("admin1")).toString().trimmed();
        m_cityLat = latVal.toDouble();
        m_cityLon = lonVal.toDouble();
    }
}

void WeatherService::saveCityToHubJson() const
{
    QDir().mkpath(m_userDataDir);
    const QString path = hubJsonPath();

    // 保留 Electron 版 hub.json 中的其他所有键（events/todos/water/focus/prefs 等）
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

    QJsonObject weatherObj = root.value(QStringLiteral("weather")).toObject();
    QJsonObject cityObj;
    cityObj.insert(QStringLiteral("name"), m_cityName);
    cityObj.insert(QStringLiteral("admin1"), m_cityAdmin1);
    cityObj.insert(QStringLiteral("lat"), m_cityLat);
    cityObj.insert(QStringLiteral("lon"), m_cityLon);
    weatherObj.insert(QStringLiteral("city"), cityObj);
    root.insert(QStringLiteral("weather"), weatherObj);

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

QString WeatherService::cityKey(double lat, double lon)
{
    return QStringLiteral("%1,%2").arg(lat, 0, 'f', 2).arg(lon, 0, 'f', 2);
}

void WeatherService::classifyWeather(int code, bool isDay, QString& outText, QString& outKind)
{
    if (code == 0) {
        outText = isDay ? QStringLiteral("晴") : QStringLiteral("晴朗");
        outKind = isDay ? QStringLiteral("sun") : QStringLiteral("moon");
    } else if (code == 1) {
        outText = QStringLiteral("大部晴朗");
        outKind = isDay ? QStringLiteral("sunCloud") : QStringLiteral("moonCloud");
    } else if (code == 2) {
        outText = QStringLiteral("多云");
        outKind = isDay ? QStringLiteral("sunCloud") : QStringLiteral("moonCloud");
    } else if (code == 3) {
        outText = QStringLiteral("阴");
        outKind = QStringLiteral("cloud");
    } else if (code == 45 || code == 48) {
        outText = QStringLiteral("雾");
        outKind = QStringLiteral("fog");
    } else if (code >= 51 && code <= 57) {
        outText = QStringLiteral("毛毛雨");
        outKind = QStringLiteral("rain");
    } else if (code == 61 || code == 80) {
        outText = (code == 80) ? QStringLiteral("阵雨") : QStringLiteral("小雨");
        outKind = QStringLiteral("rain");
    } else if (code == 63 || code == 81) {
        outText = (code == 81) ? QStringLiteral("阵雨") : QStringLiteral("中雨");
        outKind = QStringLiteral("rain");
    } else if (code == 65 || code == 82 || code == 66 || code == 67) {
        outText = QStringLiteral("大雨");
        outKind = QStringLiteral("rain");
    } else if (code >= 71 && code <= 77) {
        outText = (code == 71) ? QStringLiteral("小雪")
                               : (code == 75 ? QStringLiteral("大雪") : QStringLiteral("雪"));
        outKind = QStringLiteral("snow");
    } else if (code == 85 || code == 86) {
        outText = QStringLiteral("阵雪");
        outKind = QStringLiteral("snow");
    } else if (code >= 95) {
        outText = QStringLiteral("雷阵雨");
        outKind = QStringLiteral("storm");
    } else {
        outText = QStringLiteral("—");
        outKind = QStringLiteral("cloud");
    }
}

void WeatherService::weatherGradient(const QString& kind, bool isDay, QString& outTop, QString& outBottom)
{
    if (!isDay) {
        outTop = QStringLiteral("#0b1630");
        outBottom = QStringLiteral("#22355c");
    } else if (kind == QLatin1String("sun") || kind == QLatin1String("sunCloud")) {
        outTop = QStringLiteral("#1f68c9");
        outBottom = QStringLiteral("#58a6ea");
    } else if (kind == QLatin1String("rain") || kind == QLatin1String("storm")) {
        outTop = QStringLiteral("#34404f");
        outBottom = QStringLiteral("#5c6b7c");
    } else if (kind == QLatin1String("snow")) {
        outTop = QStringLiteral("#7f93ab");
        outBottom = QStringLiteral("#a9bacd");
    } else {
        outTop = QStringLiteral("#4f6278");
        outBottom = QStringLiteral("#7d90a5");
    }
}

QString WeatherService::tempColor(double t)
{
    struct Stop {
        double temp;
        int r;
        int g;
        int b;
    };
    static constexpr Stop kStops[6] = {
        {-10.0, 94, 92, 230},
        {0.0, 100, 210, 255},
        {10.0, 48, 209, 88},
        {20.0, 255, 214, 10},
        {30.0, 255, 159, 10},
        {38.0, 255, 69, 58},
    };
    if (t <= kStops[0].temp) {
        return QStringLiteral("#%1%2%3")
            .arg(kStops[0].r, 2, 16, QLatin1Char('0'))
            .arg(kStops[0].g, 2, 16, QLatin1Char('0'))
            .arg(kStops[0].b, 2, 16, QLatin1Char('0'));
    }
    for (int i = 1; i < 6; ++i) {
        if (t <= kStops[i].temp) {
            const auto& s0 = kStops[i - 1];
            const auto& s1 = kStops[i];
            const double k = (t - s0.temp) / (s1.temp - s0.temp);
            const int r = static_cast<int>(std::lround(s0.r + (s1.r - s0.r) * k));
            const int g = static_cast<int>(std::lround(s0.g + (s1.g - s0.g) * k));
            const int b = static_cast<int>(std::lround(s0.b + (s1.b - s0.b) * k));
            return QStringLiteral("#%1%2%3")
                .arg(r, 2, 16, QLatin1Char('0'))
                .arg(g, 2, 16, QLatin1Char('0'))
                .arg(b, 2, 16, QLatin1Char('0'));
        }
    }
    return QStringLiteral("#%1%2%3")
        .arg(kStops[5].r, 2, 16, QLatin1Char('0'))
        .arg(kStops[5].g, 2, 16, QLatin1Char('0'))
        .arg(kStops[5].b, 2, 16, QLatin1Char('0'));
}

QString WeatherService::extractHhMm(const QString& iso)
{
    static const QRegularExpression re(QStringLiteral("T(\\d{2}:\\d{2})"));
    const auto m = re.match(iso);
    return m.hasMatch() ? m.captured(1) : QStringLiteral("--:--");
}

void WeatherService::applyWeatherEntry(const WeatherCacheEntry& entry, bool isStale)
{
    m_hasData = true;
    m_stale = isStale;
    m_errorText.clear();
    m_currentTemp = entry.currentTemp;
    m_currentFeels = entry.currentFeels;
    m_currentHumidity = entry.currentHumidity;
    m_currentWind = entry.currentWind;
    m_currentCode = entry.currentCode;
    m_currentIsDay = entry.currentIsDay;
    classifyWeather(m_currentCode, m_currentIsDay, m_currentCondition, m_currentKind);
    weatherGradient(m_currentKind, m_currentIsDay, m_gradTop, m_gradBottom);

    m_todayMax = entry.todayMax;
    m_todayMin = entry.todayMin;
    m_todaySunrise = entry.todaySunrise;
    m_todaySunset = entry.todaySunset;
    m_todayUvText = entry.todayUvText;
    m_hourlyModel = entry.hourly;
    m_dailyModel = entry.daily;

    const QString timeStr = QDateTime::fromMSecsSinceEpoch(entry.fetchedAtMs).toString(QStringLiteral("HH:mm"));
    m_updatedText = QStringLiteral("%1更新于 %2 · 数据来自 Open-Meteo")
                        .arg(isStale ? QStringLiteral("离线 · ") : QString(), timeStr);
    emit weatherChanged();
}

void WeatherService::refresh(bool force)
{
    if (!m_hasCity) {
        return;
    }

    const QString key = cityKey(m_cityLat, m_cityLon);
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (!force && m_cache.contains(key)) {
        const auto& cached = m_cache[key];
        if (nowMs - cached.fetchedAtMs < kWeatherCacheMs) {
            if (!m_hasData || m_stale) {
                applyWeatherEntry(cached, false);
            }
            return;
        }
    }

    if (m_loading && !force) {
        return;
    }

    if (QNetworkReply* old = m_weatherReply) {
        m_weatherReply = nullptr;
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }

    m_loading = true;
    emit weatherChanged();

    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(m_cityLat, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(m_cityLon, 'f', 4));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,is_day,wind_speed_10m"));
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("temperature_2m,weather_code,is_day,precipitation_probability"));
    q.addQueryItem(QStringLiteral("daily"),
                   QStringLiteral("weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,precipitation_probability_max,uv_index_max"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("7"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(kWeatherTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MacGlass/1.0"));

    QNetworkReply* reply = m_nam.get(req);
    m_weatherReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
        const bool isCurrent = (m_weatherReply == reply);
        if (isCurrent) {
            m_weatherReply = nullptr;
            m_loading = false;
        }
        reply->deleteLater();
        if (!isCurrent) {
            return;
        }

        const auto handleFail = [this, key]() {
            if (m_cache.contains(key)) {
                applyWeatherEntry(m_cache[key], true);
            } else {
                m_hasData = false;
                m_stale = false;
                m_errorText = QStringLiteral("天气暂时取不到，稍后再试");
                emit weatherChanged();
            }
        };

        if (reply->error() != QNetworkReply::NoError) {
            handleFail();
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            handleFail();
            return;
        }

        const QJsonObject root = doc.object();
        const QJsonObject cur = root.value(QStringLiteral("current")).toObject();
        const QJsonObject hourlyObj = root.value(QStringLiteral("hourly")).toObject();
        const QJsonObject dailyObj = root.value(QStringLiteral("daily")).toObject();

        WeatherCacheEntry entry;
        entry.fetchedAtMs = QDateTime::currentMSecsSinceEpoch();
        entry.currentTemp = static_cast<int>(std::lround(cur.value(QStringLiteral("temperature_2m")).toDouble()));
        entry.currentFeels = static_cast<int>(std::lround(cur.value(QStringLiteral("apparent_temperature")).toDouble()));
        entry.currentHumidity = static_cast<int>(std::lround(cur.value(QStringLiteral("relative_humidity_2m")).toDouble()));
        entry.currentWind = static_cast<int>(std::lround(cur.value(QStringLiteral("wind_speed_10m")).toDouble()));
        entry.currentCode = cur.value(QStringLiteral("weather_code")).toInt();
        entry.currentIsDay = cur.value(QStringLiteral("is_day")).toInt(1) == 1;

        // 逐小时（从当前小时起 24 小时）
        const QJsonArray hTimes = hourlyObj.value(QStringLiteral("time")).toArray();
        const QJsonArray hTemps = hourlyObj.value(QStringLiteral("temperature_2m")).toArray();
        const QJsonArray hCodes = hourlyObj.value(QStringLiteral("weather_code")).toArray();
        const QJsonArray hIsDay = hourlyObj.value(QStringLiteral("is_day")).toArray();
        const QJsonArray hPop = hourlyObj.value(QStringLiteral("precipitation_probability")).toArray();

        const QString curHourPrefix = cur.value(QStringLiteral("time")).toString().left(13);
        int startIdx = 0;
        for (int i = 0; i < hTimes.size(); ++i) {
            if (hTimes.at(i).toString().left(13) == curHourPrefix) {
                startIdx = i;
                break;
            }
        }
        const int endIdx = std::min<int>(hTimes.size(), startIdx + 24);
        for (int i = startIdx; i < endIdx; ++i) {
            const int hCode = hCodes.at(i).toInt();
            const bool hDay = hIsDay.at(i).toInt(1) == 1;
            QString condText;
            QString kind;
            classifyWeather(hCode, hDay, condText, kind);
            const QString hhmm = extractHhMm(hTimes.at(i).toString());
            const int hourNum = hhmm.left(2).toInt();
            const int popVal = hPop.at(i).toInt(0);

            QVariantMap item;
            item.insert(QStringLiteral("label"),
                        (i == startIdx) ? QStringLiteral("现在") : QStringLiteral("%1时").arg(hourNum));
            item.insert(QStringLiteral("kind"), kind);
            item.insert(QStringLiteral("temp"), static_cast<int>(std::lround(hTemps.at(i).toDouble())));
            item.insert(QStringLiteral("pop"), popVal);
            item.insert(QStringLiteral("popText"), popVal >= 20 ? QStringLiteral("%1%").arg(popVal) : QString());
            entry.hourly.push_back(item);
        }

        // 未来 7 天
        const QJsonArray dTimes = dailyObj.value(QStringLiteral("time")).toArray();
        const QJsonArray dCodes = dailyObj.value(QStringLiteral("weather_code")).toArray();
        const QJsonArray dMaxs = dailyObj.value(QStringLiteral("temperature_2m_max")).toArray();
        const QJsonArray dMins = dailyObj.value(QStringLiteral("temperature_2m_min")).toArray();
        const QJsonArray dSunrise = dailyObj.value(QStringLiteral("sunrise")).toArray();
        const QJsonArray dSunset = dailyObj.value(QStringLiteral("sunset")).toArray();
        const QJsonArray dUv = dailyObj.value(QStringLiteral("uv_index_max")).toArray();

        double globalMin = std::numeric_limits<double>::max();
        double globalMax = std::numeric_limits<double>::lowest();
        for (int i = 0; i < dTimes.size(); ++i) {
            globalMin = std::min(globalMin, dMins.at(i).toDouble());
            globalMax = std::max(globalMax, dMaxs.at(i).toDouble());
        }
        const double span = std::max(1.0, globalMax - globalMin);

        static const QString kWeekNames[7] = {
            QStringLiteral("周一"), QStringLiteral("周二"), QStringLiteral("周三"),
            QStringLiteral("周四"), QStringLiteral("周五"), QStringLiteral("周六"),
            QStringLiteral("周日")
        };

        for (int i = 0; i < dTimes.size(); ++i) {
            const double dMin = dMins.at(i).toDouble();
            const double dMax = dMaxs.at(i).toDouble();
            const int dCode = dCodes.at(i).toInt();
            QString condText;
            QString kind;
            classifyWeather(dCode, true, condText, kind);

            QString dayLabel = QStringLiteral("今天");
            if (i > 0) {
                const QDate dt = QDate::fromString(dTimes.at(i).toString(), QStringLiteral("yyyy-MM-dd"));
                if (dt.isValid()) {
                    dayLabel = kWeekNames[(dt.dayOfWeek() - 1) % 7];
                }
            }

            if (i == 0) {
                entry.todayMax = static_cast<int>(std::lround(dMax));
                entry.todayMin = static_cast<int>(std::lround(dMin));
                entry.todaySunrise = extractHhMm(dSunrise.at(i).toString());
                entry.todaySunset = extractHhMm(dSunset.at(i).toString());
                if (i < dUv.size() && dUv.at(i).isDouble()) {
                    entry.todayUvText = QString::number(static_cast<int>(std::lround(dUv.at(i).toDouble())));
                } else {
                    entry.todayUvText = QStringLiteral("—");
                }
            }

            const double barLeft = std::clamp((dMin - globalMin) / span, 0.0, 1.0);
            const double barRight = std::clamp((dMax - globalMin) / span, barLeft, 1.0);

            QVariantMap item;
            item.insert(QStringLiteral("dayLabel"), dayLabel);
            item.insert(QStringLiteral("kind"), kind);
            item.insert(QStringLiteral("minTemp"), static_cast<int>(std::lround(dMin)));
            item.insert(QStringLiteral("maxTemp"), static_cast<int>(std::lround(dMax)));
            item.insert(QStringLiteral("barLeft"), barLeft);
            item.insert(QStringLiteral("barWidth"), std::max(0.06, barRight - barLeft));
            item.insert(QStringLiteral("colorStart"), tempColor(dMin));
            item.insert(QStringLiteral("colorMid"), tempColor((dMin + dMax) * 0.5));
            item.insert(QStringLiteral("colorEnd"), tempColor(dMax));
            entry.daily.push_back(item);
        }

        m_cache.insert(key, entry);
        applyWeatherEntry(entry, false);
    });
}

void WeatherService::searchCity(const QString& query)
{
    const QString trimmed = query.trimmed().left(60);
    if (QNetworkReply* old = m_searchReply) {
        m_searchReply = nullptr;
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }

    if (trimmed.isEmpty()) {
        if (!m_searchResults.isEmpty() || m_searching) {
            m_searchResults.clear();
            m_searching = false;
            emit searchResultsChanged();
        }
        return;
    }

    m_searching = true;
    emit searchResultsChanged();

    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), trimmed);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("8"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("zh"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(kWeatherTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MacGlass/1.0"));

    QNetworkReply* reply = m_nam.get(req);
    m_searchReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const bool isCurrent = (m_searchReply == reply);
        if (isCurrent) {
            m_searchReply = nullptr;
            m_searching = false;
        }
        reply->deleteLater();
        if (!isCurrent) {
            return;
        }

        QVariantList list;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray results = doc.object().value(QStringLiteral("results")).toArray();
            for (const QJsonValue& val : results) {
                const QJsonObject obj = val.toObject();
                const QString name = obj.value(QStringLiteral("name")).toString();
                const QString admin1 = obj.value(QStringLiteral("admin1")).toString();
                const QString country = obj.value(QStringLiteral("country")).toString();
                QStringList parts;
                if (!admin1.isEmpty()) {
                    parts.push_back(admin1);
                }
                if (!country.isEmpty()) {
                    parts.push_back(country);
                }

                QVariantMap item;
                item.insert(QStringLiteral("name"), name);
                item.insert(QStringLiteral("admin1"), admin1);
                item.insert(QStringLiteral("country"), country);
                item.insert(QStringLiteral("subtitle"), parts.join(QStringLiteral(" · ")));
                item.insert(QStringLiteral("lat"), obj.value(QStringLiteral("latitude")).toDouble());
                item.insert(QStringLiteral("lon"), obj.value(QStringLiteral("longitude")).toDouble());
                list.push_back(item);
            }
        }
        m_searchResults = list;
        emit searchResultsChanged();
    });
}

void WeatherService::clearSearchResults()
{
    if (QNetworkReply* old = m_searchReply) {
        m_searchReply = nullptr;
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
    if (!m_searchResults.isEmpty() || m_searching) {
        m_searchResults.clear();
        m_searching = false;
        emit searchResultsChanged();
    }
}

void WeatherService::selectCity(const QString& name, const QString& admin1, double lat, double lon)
{
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        return;
    }

    m_hasCity = true;
    m_cityName = cleanName;
    m_cityAdmin1 = admin1.trimmed();
    m_cityLat = lat;
    m_cityLon = lon;
    saveCityToHubJson();
    emit cityChanged();

    clearSearchResults();
    m_hasData = false;
    m_stale = false;
    m_errorText.clear();
    emit weatherChanged();

    refresh(true);
}

void WeatherService::autoLocate()
{
    if (m_locating) {
        return;
    }
    m_locating = true;
    emit locateChanged();
    startLocateStep(0);
}

void WeatherService::startLocateStep(int providerIndex)
{
    static const QString kProviders[2] = {
        QStringLiteral("https://ipapi.co/json/"),
        QStringLiteral("https://ipwho.is/")
    };
    if (providerIndex >= 2) {
        m_locating = false;
        emit locateChanged();
        showToast(QStringLiteral("定位失败，请直接搜索城市"));
        return;
    }

    if (QNetworkReply* old = m_locateReply) {
        m_locateReply = nullptr;
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }

    QNetworkRequest req{QUrl(kProviders[providerIndex])};
    req.setTransferTimeout(kLocateTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MacGlass/1.0"));

    QNetworkReply* reply = m_nam.get(req);
    m_locateReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, providerIndex]() {
        const bool isCurrent = (m_locateReply == reply);
        if (isCurrent) {
            m_locateReply = nullptr;
        }
        reply->deleteLater();
        if (!isCurrent) {
            return;
        }

        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonObject obj = doc.object();
            const QJsonValue latVal = obj.value(QStringLiteral("latitude"));
            const QJsonValue lonVal = obj.value(QStringLiteral("longitude"));
            const QString city = obj.value(QStringLiteral("city")).toString().trimmed();
            const QString region = obj.value(QStringLiteral("region")).toString().trimmed();
            if (latVal.isDouble() && lonVal.isDouble() && !city.isEmpty()) {
                resolveChineseCityName(city, region, latVal.toDouble(), lonVal.toDouble());
                return;
            }
        }
        startLocateStep(providerIndex + 1);
    });
}

void WeatherService::resolveChineseCityName(const QString& rawName, const QString& rawAdmin1, double lat, double lon)
{
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), rawName);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("8"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("zh"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(kLocateTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MacGlass/1.0"));

    QNetworkReply* reply = m_nam.get(req);
    m_locateReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, rawName, rawAdmin1, lat, lon]() {
        const bool isCurrent = (m_locateReply == reply);
        if (isCurrent) {
            m_locateReply = nullptr;
            m_locating = false;
            emit locateChanged();
        }
        reply->deleteLater();
        if (!isCurrent) {
            return;
        }

        QString bestName = rawName;
        QString bestAdmin1 = rawAdmin1;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray results = doc.object().value(QStringLiteral("results")).toArray();
            double bestDist = 1.5;
            for (const QJsonValue& val : results) {
                const QJsonObject obj = val.toObject();
                const double rLat = obj.value(QStringLiteral("latitude")).toDouble();
                const double rLon = obj.value(QStringLiteral("longitude")).toDouble();
                const double d = std::hypot(rLat - lat, rLon - lon);
                if (d < bestDist) {
                    bestDist = d;
                    bestName = obj.value(QStringLiteral("name")).toString();
                    bestAdmin1 = obj.value(QStringLiteral("admin1")).toString();
                }
            }
        }
        selectCity(bestName, bestAdmin1, lat, lon);
    });
}

void WeatherService::showToast(const QString& msg)
{
    m_toastText = msg;
    emit toastChanged();
    m_toastTimer.start();
}

// ============================================================================
// WeatherIconProvider
// ============================================================================

WeatherIconProvider::WeatherIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage WeatherIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    // id 格式:
    //   "glyph/<kind>"          -> 32x32 天气图标（sun, moon, sunCloud, moonCloud, cloud, fog, rain, snow, storm）
    //   "ui/<name>" 或 "ui/<name>/<hexColor>" -> 24x24 线性小图标（location, reset, sunrise, sunset, wind, humidity, thermo, uv）
    const QStringList parts = id.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QByteArray svgData;
    if (parts.size() >= 2 && parts[0] == QLatin1String("glyph")) {
        svgData = buildWeatherGlyphSvg(parts[1]);
    } else if (parts.size() >= 2 && parts[0] == QLatin1String("ui")) {
        const QString color = (parts.size() >= 3 && !parts[2].isEmpty())
            ? (parts[2].startsWith(QLatin1Char('#')) ? parts[2] : (QStringLiteral("#") + parts[2]))
            : QStringLiteral("#ffffff");
        svgData = buildUiIconSvg(parts[1], color);
    }

    const int w = (requestedSize.width() > 0) ? requestedSize.width() : 64;
    const int h = (requestedSize.height() > 0) ? requestedSize.height() : w;
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    if (!svgData.isEmpty()) {
        QSvgRenderer renderer(svgData);
        if (renderer.isValid()) {
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            renderer.render(&p, QRectF(0, 0, w, h));
        }
    }

    if (size) {
        *size = img.size();
    }
    return img;
}

} // namespace macglass
