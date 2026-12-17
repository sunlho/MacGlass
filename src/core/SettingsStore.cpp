#include "core/SettingsStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSaveFile>
#include <QSettings>
#include <QStyleHints>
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

bool detectSystemDark()
{
    if (auto* hints = QGuiApplication::styleHints()) {
        const Qt::ColorScheme scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#ifdef _WIN32
    QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    if (personalize.contains(QStringLiteral("AppsUseLightTheme"))) {
        return personalize.value(QStringLiteral("AppsUseLightTheme"), 0).toInt() == 0;
    }
#endif
    return true;
}

} // namespace

SettingsStore::SettingsStore(QString userDataDir, QObject* parent)
    : QObject(parent)
    , m_userDataDir(std::move(userDataDir))
    , m_systemDark(detectSystemDark())
    , m_pinnedApps(defaultPinnedApps())
    , m_hiddenTrayApps(defaultHiddenTrayApps())
{
    if (auto* hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            const bool next = detectSystemDark();
            if (next == m_systemDark) {
                return;
            }
            const bool wasEffective = effectiveDark();
            m_systemDark = next;
            if (effectiveDark() != wasEffective) {
                emit effectiveDarkChanged();
            }
        });
    }
    load();
}

QVector<PinnedAppItem> SettingsStore::defaultPinnedApps()
{
    return {
        {QStringLiteral("finder"), QStringLiteral("计算机"), QStringLiteral("finder"), QStringLiteral("explorer"), QStringLiteral("explorer")},
        {QStringLiteral("launchpad"), QStringLiteral("启动台"), QStringLiteral("launchpad"), QStringLiteral("__spotlight__"), QString()},
        {QStringLiteral("browser"), QStringLiteral("浏览器"), QStringLiteral("browser"), QStringLiteral("msedge"), QStringLiteral("msedge")},
        {QStringLiteral("terminal"), QStringLiteral("终端"), QStringLiteral("terminal"), QStringLiteral("wt"), QStringLiteral("windowsterminal")},
        {QStringLiteral("notes"), QStringLiteral("备忘录"), QStringLiteral("notes"), QStringLiteral("notepad"), QStringLiteral("notepad")},
        {QStringLiteral("calc"), QStringLiteral("计算器"), QStringLiteral("calc"), QStringLiteral("calc"), QStringLiteral("calculatorapp")},
        {QStringLiteral("settings"), QStringLiteral("系统设置"), QStringLiteral("settings"), QStringLiteral("ms-settings:"), QStringLiteral("systemsettings")},
    };
}

QStringList SettingsStore::defaultHiddenTrayApps()
{
    return {
        QStringLiteral("ravcpl64"),
        QStringLiteral("explorer:volume"),
        QStringLiteral("explorer:network"),
        QStringLiteral("taskmgr"),
    };
}

QString SettingsStore::stateFilePath() const
{
    return QDir(m_userDataDir).filePath(QStringLiteral("workspace/state.json"));
}

void SettingsStore::load()
{
    QFile file(stateFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray raw = file.readAll();
    file.close();

    try {
        const auto doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (!doc.is_object()) {
            return;
        }

        if (doc.contains("settings") && doc["settings"].is_object()) {
            const auto& s = doc["settings"];
            if (s.contains("dockScale") && s["dockScale"].is_number()) {
                m_dockScale = std::clamp(s["dockScale"].get<double>(), 0.5, 1.6);
            }
            if (s.contains("dockMagnification")) {
                if (s["dockMagnification"].is_boolean()) {
                    m_dockMagnification = s["dockMagnification"].get<bool>();
                } else if (s["dockMagnification"].is_number()) {
                    const double v = s["dockMagnification"].get<double>();
                    m_dockMagnification = v > 1.0;
                    if (v > 1.0) {
                        m_dockMagAmount = std::clamp(v, 1.0, 2.2);
                    }
                }
            }
            if (s.contains("dockMagAmount") && s["dockMagAmount"].is_number()) {
                m_dockMagAmount = std::clamp(s["dockMagAmount"].get<double>(), 1.0, 2.2);
            }
            if (s.contains("dockAutoHide") && s["dockAutoHide"].is_boolean()) {
                m_dockAutoHide = s["dockAutoHide"].get<bool>();
            }
            if (s.contains("dockHideDelay") && s["dockHideDelay"].is_number()) {
                m_dockHideDelay = std::clamp(s["dockHideDelay"].get<double>(), 0.1, 5.0);
            }
            if (s.contains("fullscreenAutoHide") && s["fullscreenAutoHide"].is_boolean()) {
                m_fullscreenAutoHide = s["fullscreenAutoHide"].get<bool>();
            }
            if (s.contains("maximizeCoversMenubar") && s["maximizeCoversMenubar"].is_boolean()) {
                m_maximizeCoversMenubar = s["maximizeCoversMenubar"].get<bool>();
            }
            if (s.contains("hideWindowsTaskbar") && s["hideWindowsTaskbar"].is_boolean()) {
                m_hideWindowsTaskbar = s["hideWindowsTaskbar"].get<bool>();
            }
            if (s.contains("themeMode") && s["themeMode"].is_string()) {
                m_themeMode = QString::fromStdString(s["themeMode"].get<std::string>());
            }
            if (s.contains("glassStyle") && s["glassStyle"].is_string()) {
                // 统一只保留液态玻璃风格
                m_glassStyle = QStringLiteral("tahoe");
            }
            if (s.contains("autoStart") && s["autoStart"].is_boolean()) {
                m_autoStart = s["autoStart"].get<bool>();
            }
            if (s.contains("clickWallpaperReveal") && s["clickWallpaperReveal"].is_boolean()) {
                m_clickWallpaperReveal = s["clickWallpaperReveal"].get<bool>();
            }
            if (s.contains("doNotDisturb") && s["doNotDisturb"].is_boolean()) {
                m_doNotDisturb = s["doNotDisturb"].get<bool>();
            }
            if (s.contains("islandLastTab") && s["islandLastTab"].is_string()) {
                const QString tab = QString::fromStdString(s["islandLastTab"].get<std::string>());
                if (tab == QLatin1String("music") || tab == QLatin1String("timer")
                    || tab == QLatin1String("calendar") || tab == QLatin1String("weather")
                    || tab == QLatin1String("shelf")) {
                    m_islandLastTab = tab;
                }
            }
            if (s.contains("trayFilterInitialized") && s["trayFilterInitialized"].is_boolean()) {
                m_trayFilterInitialized = s["trayFilterInitialized"].get<bool>();
            }
        }
#ifdef _WIN32
        // 以注册表真实状态为准同步 autoStart
        QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                         QSettings::NativeFormat);
        m_autoStart = runKey.contains(QStringLiteral("MacGlass"));
#endif

        if (doc.contains("pinnedApps") && doc["pinnedApps"].is_array() && !doc["pinnedApps"].empty()) {
            QVector<PinnedAppItem> loaded;
            for (const auto& item : doc["pinnedApps"]) {
                if (!item.is_object()) {
                    continue;
                }
                PinnedAppItem app;
                app.id = QString::fromStdString(item.value("id", ""));
                app.name = QString::fromStdString(item.value("name", ""));
                app.icon = QString::fromStdString(item.value("icon", ""));
                app.target = QString::fromStdString(item.value("target", ""));
                app.processMatch = QString::fromStdString(item.value("processMatch", ""));
                if (!app.id.isEmpty() && !app.target.isEmpty()) {
                    loaded.push_back(std::move(app));
                }
            }
            if (!loaded.isEmpty()) {
                m_pinnedApps = std::move(loaded);
            }
        }

        if (doc.contains("hiddenTrayApps") && doc["hiddenTrayApps"].is_array()) {
            QStringList loaded;
            for (const auto& item : doc["hiddenTrayApps"]) {
                if (!item.is_string()) {
                    continue;
                }
                const QString key = QString::fromStdString(item.get<std::string>()).trimmed().toLower();
                if (!key.isEmpty() && !loaded.contains(key)) {
                    loaded.push_back(key);
                }
            }
            if (m_trayFilterInitialized) {
                m_hiddenTrayApps = std::move(loaded);
            } else {
                // 首次启用托盘默认过滤时，保留原有条目并合并默认隐藏项
                QStringList merged = defaultHiddenTrayApps();
                for (const QString& key : loaded) {
                    if (!merged.contains(key)) {
                        merged.push_back(key);
                    }
                }
                m_hiddenTrayApps = std::move(merged);
            }
        } else if (m_trayFilterInitialized) {
            m_hiddenTrayApps.clear();
        }
    } catch (...) {
        // 配置文件损坏时安全回退到默认值
    }
}

bool SettingsStore::save() const
{
    const QString path = stateFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    // 先读取原文件，保留 Electron 版其余字段，只更新 Qt 修改的字段
    nlohmann::json doc = nlohmann::json::object();
    {
        QFile existing(path);
        if (existing.exists() && existing.open(QIODevice::ReadOnly)) {
            const QByteArray raw = existing.readAll();
            existing.close();
            try {
                auto parsed = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
                if (parsed.is_object()) {
                    doc = std::move(parsed);
                }
            } catch (...) {
            }
        }
    }

    if (!doc.contains("settings") || !doc["settings"].is_object()) {
        doc["settings"] = nlohmann::json::object();
    }
    doc["settings"]["dockScale"] = m_dockScale;
    doc["settings"]["dockMagnification"] = m_dockMagnification;
    doc["settings"]["dockMagAmount"] = m_dockMagAmount;
    doc["settings"]["dockAutoHide"] = m_dockAutoHide;
    doc["settings"]["dockHideDelay"] = m_dockHideDelay;
    doc["settings"]["fullscreenAutoHide"] = m_fullscreenAutoHide;
    doc["settings"]["maximizeCoversMenubar"] = m_maximizeCoversMenubar;
    doc["settings"]["hideWindowsTaskbar"] = m_hideWindowsTaskbar;
    doc["settings"]["themeMode"] = m_themeMode.toStdString();
    doc["settings"]["glassStyle"] = m_glassStyle.toStdString();
    doc["settings"]["autoStart"] = m_autoStart;
    doc["settings"]["clickWallpaperReveal"] = m_clickWallpaperReveal;
    doc["settings"]["doNotDisturb"] = m_doNotDisturb;
    doc["settings"]["islandLastTab"] = m_islandLastTab.toStdString();
    doc["settings"]["trayFilterInitialized"] = true;

    nlohmann::json pinned = nlohmann::json::array();
    for (const auto& app : m_pinnedApps) {
        pinned.push_back({
            {"id", app.id.toStdString()},
            {"name", app.name.toStdString()},
            {"icon", app.icon.toStdString()},
            {"target", app.target.toStdString()},
            {"processMatch", app.processMatch.toStdString()},
        });
    }
    doc["pinnedApps"] = std::move(pinned);

    nlohmann::json hiddenTray = nlohmann::json::array();
    for (const QString& key : m_hiddenTrayApps) {
        hiddenTray.push_back(key.toStdString());
    }
    doc["hiddenTrayApps"] = std::move(hiddenTray);

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        return false;
    }
    const std::string dumped = doc.dump(2);
    out.write(dumped.data(), static_cast<qint64>(dumped.size()));
    return out.commit();
}

void SettingsStore::setDockScale(double scale)
{
    const double clamped = std::clamp(scale, 0.5, 1.6);
    if (qFuzzyCompare(m_dockScale, clamped)) {
        return;
    }
    m_dockScale = clamped;
    save();
    emit settingsChanged();
}

void SettingsStore::setDockMagnification(bool enabled)
{
    if (m_dockMagnification == enabled) {
        return;
    }
    m_dockMagnification = enabled;
    save();
    emit settingsChanged();
}

void SettingsStore::setDockMagAmount(double amount)
{
    const double clamped = std::clamp(amount, 1.0, 2.2);
    if (qFuzzyCompare(m_dockMagAmount, clamped)) {
        return;
    }
    m_dockMagAmount = clamped;
    save();
    emit settingsChanged();
}

void SettingsStore::setDockAutoHide(bool autoHide)
{
    if (m_dockAutoHide == autoHide) {
        return;
    }
    m_dockAutoHide = autoHide;
    save();
    emit settingsChanged();
}

void SettingsStore::setDockHideDelay(double seconds)
{
    const double clamped = std::clamp(seconds, 0.1, 5.0);
    if (qFuzzyCompare(m_dockHideDelay, clamped)) {
        return;
    }
    m_dockHideDelay = clamped;
    save();
    emit settingsChanged();
}

void SettingsStore::setFullscreenAutoHide(bool enabled)
{
    if (m_fullscreenAutoHide == enabled) {
        return;
    }
    m_fullscreenAutoHide = enabled;
    save();
    emit settingsChanged();
}

void SettingsStore::setMaximizeCoversMenubar(bool enabled)
{
    if (m_maximizeCoversMenubar == enabled) {
        return;
    }
    m_maximizeCoversMenubar = enabled;
    save();
    emit settingsChanged();
}

void SettingsStore::setHideWindowsTaskbar(bool hide)
{
    if (m_hideWindowsTaskbar == hide) {
        return;
    }
    m_hideWindowsTaskbar = hide;
    save();
    emit settingsChanged();
}

bool SettingsStore::effectiveDark() const
{
    if (m_themeMode == QLatin1String("light")) {
        return false;
    }
    if (m_themeMode == QLatin1String("auto")) {
        return m_systemDark;
    }
    return true;
}

void SettingsStore::setThemeMode(const QString& mode)
{
    if (m_themeMode == mode) {
        return;
    }
    const bool wasEffective = effectiveDark();
    m_themeMode = mode;
    if (m_themeMode == QLatin1String("auto")) {
        m_systemDark = detectSystemDark();
    }
    save();
    emit settingsChanged();
    if (effectiveDark() != wasEffective) {
        emit effectiveDarkChanged();
    }
}

void SettingsStore::setGlassStyle(const QString& style)
{
    Q_UNUSED(style);
    if (m_glassStyle == QLatin1String("tahoe")) {
        return;
    }
    m_glassStyle = QStringLiteral("tahoe");
    save();
    emit settingsChanged();
}

void SettingsStore::setClickWallpaperReveal(bool enabled)
{
    if (m_clickWallpaperReveal == enabled) {
        return;
    }
    m_clickWallpaperReveal = enabled;
    save();
    emit settingsChanged();
}

void SettingsStore::setAutoStart(bool enabled)
{
    if (m_autoStart == enabled) {
        return;
    }
    m_autoStart = enabled;
#ifdef _WIN32
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                     QSettings::NativeFormat);
    if (enabled) {
        const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        runKey.setValue(QStringLiteral("MacGlass"), QStringLiteral("\"%1\"").arg(exePath));
    } else {
        runKey.remove(QStringLiteral("MacGlass"));
    }
#endif
    save();
    emit settingsChanged();
}

void SettingsStore::setDoNotDisturb(bool enabled)
{
    if (m_doNotDisturb == enabled) {
        return;
    }
    m_doNotDisturb = enabled;
    save();
    emit settingsChanged();
}

void SettingsStore::setIslandLastTab(const QString& tab)
{
    if (tab != QLatin1String("music") && tab != QLatin1String("timer")
        && tab != QLatin1String("calendar") && tab != QLatin1String("weather")
        && tab != QLatin1String("shelf")) {
        return;
    }
    if (m_islandLastTab == tab) {
        return;
    }
    m_islandLastTab = tab;
    save();
    emit settingsChanged();
}

void SettingsStore::openSettings(const QString& page)
{
    emit openSettingsRequested(page);
}

void SettingsStore::openConfigDir() const
{
#ifdef _WIN32
    QDir().mkpath(m_userDataDir);
    const std::wstring wDir = QDir::toNativeSeparators(m_userDataDir).toStdWString();
    ShellExecuteW(nullptr, nullptr, wDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
}

bool SettingsStore::isPinned(const QString& processName, const QString& exePath) const
{
    const QString procLower = processName.toLower();
    const QString pathLower = QDir::cleanPath(exePath).toLower();
    for (const auto& app : m_pinnedApps) {
        if (!app.processMatch.isEmpty() && app.processMatch.toLower() == procLower) {
            return true;
        }
        if (!pathLower.isEmpty() && QDir::cleanPath(app.target).toLower() == pathLower) {
            return true;
        }
    }
    return false;
}

void SettingsStore::pinApp(const PinnedAppItem& item)
{
    if (isPinned(item.processMatch, item.target)) {
        return;
    }
    m_pinnedApps.push_back(item);
    save();
    emit pinnedAppsChanged();
}

void SettingsStore::unpinAppById(const QString& id)
{
    const auto oldSize = m_pinnedApps.size();
    m_pinnedApps.erase(
        std::remove_if(m_pinnedApps.begin(), m_pinnedApps.end(),
                       [&](const PinnedAppItem& item) { return item.id == id; }),
        m_pinnedApps.end());
    if (m_pinnedApps.size() != oldSize) {
        save();
        emit pinnedAppsChanged();
    }
}

void SettingsStore::reorderPinnedApp(int fromIndex, int toIndex)
{
    const int n = static_cast<int>(m_pinnedApps.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex) {
        return;
    }
    PinnedAppItem moved = m_pinnedApps.takeAt(fromIndex);
    m_pinnedApps.insert(toIndex, std::move(moved));
    save();
    emit pinnedAppsChanged();
}

void SettingsStore::resetDefaultPinnedApps()
{
    m_pinnedApps = defaultPinnedApps();
    save();
    emit pinnedAppsChanged();
}

bool SettingsStore::isTrayAppHidden(const QString& key) const
{
    const QString norm = key.trimmed().toLower();
    return !norm.isEmpty() && m_hiddenTrayApps.contains(norm);
}

void SettingsStore::setTrayAppHidden(const QString& key, bool hidden)
{
    const QString norm = key.trimmed().toLower();
    if (norm.isEmpty()) {
        return;
    }
    const bool currentlyHidden = m_hiddenTrayApps.contains(norm);
    if (currentlyHidden == hidden && m_trayFilterInitialized) {
        return;
    }
    m_trayFilterInitialized = true;
    if (hidden) {
        if (!currentlyHidden) {
            m_hiddenTrayApps.push_back(norm);
        }
    } else {
        m_hiddenTrayApps.removeAll(norm);
    }
    save();
    emit hiddenTrayAppsChanged();
}

void SettingsStore::resetDefaultHiddenTrayApps()
{
    m_trayFilterInitialized = true;
    m_hiddenTrayApps = defaultHiddenTrayApps();
    save();
    emit hiddenTrayAppsChanged();
}

} // namespace macglass
