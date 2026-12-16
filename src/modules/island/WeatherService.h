#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQuickImageProvider>
#include <QString>
#include <QTimer>
#include <QVariantList>

namespace macglass {

class WeatherService : public QObject {
    Q_OBJECT

    // ---- 城市信息 ----
    Q_PROPERTY(bool hasCity READ hasCity NOTIFY cityChanged)
    Q_PROPERTY(QString cityName READ cityName NOTIFY cityChanged)
    Q_PROPERTY(QString cityAdmin1 READ cityAdmin1 NOTIFY cityChanged)
    Q_PROPERTY(double cityLat READ cityLat NOTIFY cityChanged)
    Q_PROPERTY(double cityLon READ cityLon NOTIFY cityChanged)

    // ---- 加载与状态 ----
    Q_PROPERTY(bool loading READ loading NOTIFY weatherChanged)
    Q_PROPERTY(bool locating READ locating NOTIFY locateChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchResultsChanged)
    Q_PROPERTY(bool hasData READ hasData NOTIFY weatherChanged)
    Q_PROPERTY(bool stale READ stale NOTIFY weatherChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY weatherChanged)
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(QString updatedText READ updatedText NOTIFY weatherChanged)

    // ---- 当前实况 ----
    Q_PROPERTY(int currentTemp READ currentTemp NOTIFY weatherChanged)
    Q_PROPERTY(int currentFeels READ currentFeels NOTIFY weatherChanged)
    Q_PROPERTY(int currentHumidity READ currentHumidity NOTIFY weatherChanged)
    Q_PROPERTY(int currentWind READ currentWind NOTIFY weatherChanged)
    Q_PROPERTY(int currentCode READ currentCode NOTIFY weatherChanged)
    Q_PROPERTY(bool currentIsDay READ currentIsDay NOTIFY weatherChanged)
    Q_PROPERTY(QString currentCondition READ currentCondition NOTIFY weatherChanged)
    Q_PROPERTY(QString currentKind READ currentKind NOTIFY weatherChanged)
    Q_PROPERTY(QString gradTop READ gradTop NOTIFY weatherChanged)
    Q_PROPERTY(QString gradBottom READ gradBottom NOTIFY weatherChanged)

    // ---- 今日极值与日出日落 ----
    Q_PROPERTY(int todayMax READ todayMax NOTIFY weatherChanged)
    Q_PROPERTY(int todayMin READ todayMin NOTIFY weatherChanged)
    Q_PROPERTY(QString todaySunrise READ todaySunrise NOTIFY weatherChanged)
    Q_PROPERTY(QString todaySunset READ todaySunset NOTIFY weatherChanged)
    Q_PROPERTY(QString todayUvText READ todayUvText NOTIFY weatherChanged)

    // ---- 逐小时 / 7 日 / 城市搜索 ----
    Q_PROPERTY(QVariantList hourlyModel READ hourlyModel NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList dailyModel READ dailyModel NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)

public:
    explicit WeatherService(QString userDataDir, QObject* parent = nullptr);
    ~WeatherService() override;

    bool hasCity() const { return m_hasCity; }
    QString cityName() const { return m_cityName; }
    QString cityAdmin1() const { return m_cityAdmin1; }
    double cityLat() const { return m_cityLat; }
    double cityLon() const { return m_cityLon; }

    bool loading() const { return m_loading; }
    bool locating() const { return m_locating; }
    bool searching() const { return m_searching; }
    bool hasData() const { return m_hasData; }
    bool stale() const { return m_stale; }
    QString errorText() const { return m_errorText; }
    QString toastText() const { return m_toastText; }
    QString updatedText() const { return m_updatedText; }

    int currentTemp() const { return m_currentTemp; }
    int currentFeels() const { return m_currentFeels; }
    int currentHumidity() const { return m_currentHumidity; }
    int currentWind() const { return m_currentWind; }
    int currentCode() const { return m_currentCode; }
    bool currentIsDay() const { return m_currentIsDay; }
    QString currentCondition() const { return m_currentCondition; }
    QString currentKind() const { return m_currentKind; }
    QString gradTop() const { return m_gradTop; }
    QString gradBottom() const { return m_gradBottom; }

    int todayMax() const { return m_todayMax; }
    int todayMin() const { return m_todayMin; }
    QString todaySunrise() const { return m_todaySunrise; }
    QString todaySunset() const { return m_todaySunset; }
    QString todayUvText() const { return m_todayUvText; }

    QVariantList hourlyModel() const { return m_hourlyModel; }
    QVariantList dailyModel() const { return m_dailyModel; }
    QVariantList searchResults() const { return m_searchResults; }

    Q_INVOKABLE void refresh(bool force = false);
    Q_INVOKABLE void searchCity(const QString& query);
    Q_INVOKABLE void clearSearchResults();
    Q_INVOKABLE void selectCity(const QString& name, const QString& admin1, double lat, double lon);
    Q_INVOKABLE void autoLocate();

signals:
    void cityChanged();
    void weatherChanged();
    void locateChanged();
    void searchResultsChanged();
    void toastChanged();

private:
    struct WeatherCacheEntry {
        qint64 fetchedAtMs = 0;
        int currentTemp = 0;
        int currentFeels = 0;
        int currentHumidity = 0;
        int currentWind = 0;
        int currentCode = 0;
        bool currentIsDay = true;
        int todayMax = 0;
        int todayMin = 0;
        QString todaySunrise;
        QString todaySunset;
        QString todayUvText;
        QVariantList hourly;
        QVariantList daily;
    };

    QString hubJsonPath() const;
    void loadSavedCity();
    void saveCityToHubJson() const;
    void applyWeatherEntry(const WeatherCacheEntry& entry, bool isStale);
    void startLocateStep(int providerIndex);
    void resolveChineseCityName(const QString& rawName, const QString& rawAdmin1, double lat, double lon);
    void showToast(const QString& msg);

    static QString cityKey(double lat, double lon);
    static void classifyWeather(int code, bool isDay, QString& outText, QString& outKind);
    static void weatherGradient(const QString& kind, bool isDay, QString& outTop, QString& outBottom);
    static QString tempColor(double t);
    static QString extractHhMm(const QString& iso);

    QString m_userDataDir;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_weatherReply;
    QPointer<QNetworkReply> m_searchReply;
    QPointer<QNetworkReply> m_locateReply;
    QTimer m_autoRefreshTimer;
    QTimer m_toastTimer;

    QHash<QString, WeatherCacheEntry> m_cache;

    bool m_hasCity = false;
    QString m_cityName;
    QString m_cityAdmin1;
    double m_cityLat = 0.0;
    double m_cityLon = 0.0;

    bool m_loading = false;
    bool m_locating = false;
    bool m_searching = false;
    bool m_hasData = false;
    bool m_stale = false;
    QString m_errorText;
    QString m_toastText;
    QString m_updatedText;

    int m_currentTemp = 0;
    int m_currentFeels = 0;
    int m_currentHumidity = 0;
    int m_currentWind = 0;
    int m_currentCode = 0;
    bool m_currentIsDay = true;
    QString m_currentCondition = QStringLiteral("—");
    QString m_currentKind = QStringLiteral("cloud");
    QString m_gradTop = QStringLiteral("#2a6fc9");
    QString m_gradBottom = QStringLiteral("#5aa2e6");

    int m_todayMax = 0;
    int m_todayMin = 0;
    QString m_todaySunrise = QStringLiteral("--:--");
    QString m_todaySunset = QStringLiteral("--:--");
    QString m_todayUvText = QStringLiteral("—");

    QVariantList m_hourlyModel;
    QVariantList m_dailyModel;
    QVariantList m_searchResults;
};

// 使用 Qt6::Svg (QSvgRenderer) 1:1 渲染原版天气图标与实况小图标（无需额外 SVG 图像格式插件）
class WeatherIconProvider : public QQuickImageProvider {
public:
    WeatherIconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

} // namespace macglass
