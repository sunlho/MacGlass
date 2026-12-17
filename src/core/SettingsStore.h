#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

namespace macglass {

struct PinnedAppItem {
    QString id;
    QString name;
    QString icon;
    QString target;
    QString processMatch;
};

class SettingsStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(double dockScale READ dockScale WRITE setDockScale NOTIFY settingsChanged)
    Q_PROPERTY(bool dockMagnification READ dockMagnification WRITE setDockMagnification NOTIFY settingsChanged)
    Q_PROPERTY(double dockMagAmount READ dockMagAmount WRITE setDockMagAmount NOTIFY settingsChanged)
    Q_PROPERTY(bool dockAutoHide READ dockAutoHide WRITE setDockAutoHide NOTIFY settingsChanged)
    Q_PROPERTY(double dockHideDelay READ dockHideDelay WRITE setDockHideDelay NOTIFY settingsChanged)
    Q_PROPERTY(bool fullscreenAutoHide READ fullscreenAutoHide WRITE setFullscreenAutoHide NOTIFY settingsChanged)
    Q_PROPERTY(bool maximizeCoversMenubar READ maximizeCoversMenubar WRITE setMaximizeCoversMenubar NOTIFY settingsChanged)
    Q_PROPERTY(bool hideWindowsTaskbar READ hideWindowsTaskbar WRITE setHideWindowsTaskbar NOTIFY settingsChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY settingsChanged)
    Q_PROPERTY(bool effectiveDark READ effectiveDark NOTIFY effectiveDarkChanged)
    Q_PROPERTY(QString glassStyle READ glassStyle WRITE setGlassStyle NOTIFY settingsChanged)
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY settingsChanged)
    Q_PROPERTY(bool clickWallpaperReveal READ clickWallpaperReveal WRITE setClickWallpaperReveal NOTIFY settingsChanged)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY settingsChanged)
    Q_PROPERTY(QString islandLastTab READ islandLastTab WRITE setIslandLastTab NOTIFY settingsChanged)
    Q_PROPERTY(QStringList hiddenTrayApps READ hiddenTrayApps NOTIFY hiddenTrayAppsChanged)
    Q_PROPERTY(QString configDir READ configDir CONSTANT)

public:
    explicit SettingsStore(QString userDataDir, QObject* parent = nullptr);

    void load();
    bool save() const;

    double dockScale() const { return m_dockScale; }
    bool dockMagnification() const { return m_dockMagnification; }
    double dockMagAmount() const { return m_dockMagAmount; }
    bool dockAutoHide() const { return m_dockAutoHide; }
    double dockHideDelay() const { return m_dockHideDelay; }
    bool fullscreenAutoHide() const { return m_fullscreenAutoHide; }
    bool maximizeCoversMenubar() const { return m_maximizeCoversMenubar; }
    bool hideWindowsTaskbar() const { return m_hideWindowsTaskbar; }
    QString themeMode() const { return m_themeMode; }
    bool effectiveDark() const;
    QString glassStyle() const { return m_glassStyle; }
    bool autoStart() const { return m_autoStart; }
    bool clickWallpaperReveal() const { return m_clickWallpaperReveal; }
    bool doNotDisturb() const { return m_doNotDisturb; }
    QString islandLastTab() const { return m_islandLastTab; }
    QString configDir() const { return m_userDataDir; }

    void setDockScale(double scale);
    void setDockMagnification(bool enabled);
    void setDockMagAmount(double amount);
    void setDockAutoHide(bool autoHide);
    void setDockHideDelay(double seconds);
    void setFullscreenAutoHide(bool enabled);
    void setMaximizeCoversMenubar(bool enabled);
    void setHideWindowsTaskbar(bool hide);
    void setThemeMode(const QString& mode);
    void setGlassStyle(const QString& style);
    void setAutoStart(bool enabled);
    void setClickWallpaperReveal(bool enabled);
    void setDoNotDisturb(bool enabled);
    void setIslandLastTab(const QString& tab);

    Q_INVOKABLE void openSettings(const QString& page = QString());
    Q_INVOKABLE void openConfigDir() const;

    QStringList hiddenTrayApps() const { return m_hiddenTrayApps; }
    Q_INVOKABLE bool isTrayAppHidden(const QString& key) const;
    Q_INVOKABLE void setTrayAppHidden(const QString& key, bool hidden);
    Q_INVOKABLE void resetDefaultHiddenTrayApps();

    const QVector<PinnedAppItem>& pinnedApps() const { return m_pinnedApps; }
    bool isPinned(const QString& processName, const QString& exePath) const;
    void pinApp(const PinnedAppItem& item);
    void unpinAppById(const QString& id);
    void reorderPinnedApp(int fromIndex, int toIndex);
    void resetDefaultPinnedApps();

signals:
    void settingsChanged();
    void effectiveDarkChanged();
    void pinnedAppsChanged();
    void hiddenTrayAppsChanged();
    void openSettingsRequested(const QString& page);

private:
    static QVector<PinnedAppItem> defaultPinnedApps();
    static QStringList defaultHiddenTrayApps();
    QString stateFilePath() const;

    QString m_userDataDir;
    double m_dockScale = 1.0;
    bool m_dockMagnification = true;
    double m_dockMagAmount = 1.65;
    bool m_dockAutoHide = false;
    double m_dockHideDelay = 1.0;
    bool m_fullscreenAutoHide = true;
    bool m_maximizeCoversMenubar = false;
    bool m_hideWindowsTaskbar = true;
    QString m_themeMode = QStringLiteral("dark");
    bool m_systemDark = true;
    QString m_glassStyle = QStringLiteral("tahoe");
    bool m_autoStart = false;
    bool m_clickWallpaperReveal = true;
    bool m_doNotDisturb = false;
    QString m_islandLastTab = QStringLiteral("music");
    QVector<PinnedAppItem> m_pinnedApps;
    QStringList m_hiddenTrayApps;
    bool m_trayFilterInitialized = false;
};

} // namespace macglass
