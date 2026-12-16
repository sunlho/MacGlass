#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <atomic>

namespace macglass {

struct CatalogApp {
    QString id;        // store:<aumid> or lnk:<lower_path>
    QString name;      // 本地化后的显示名
    QString path;      // 启动目标（.lnk / .exe / .url / shell:AppsFolder\<AUMID> / steam://...）
    QString target;    // 实际目标（解析 .lnk 后的 exe 或 url）
    QString args;      // 快捷方式参数
    QString folder;    // 开始菜单相对子目录
    QString source;    // startmenu / store / starturl / desktop / steam / registry
    QString aumid;     // 商店应用 AUMID
    QString kind;      // app / system / utility / hidden
    QString category;  // social / office / media / game / creative / dev / net / tools / system / other
    QString group;     // steam / ai / dev / hw / accessory / msapps / systool / access / other / ""
    QString iconPath;  // 显式图标文件（.ico / Steam librarycache .jpg）
    QString iconFrom;  // 取图标用的程序路径（如 Steam 游戏主 exe）
    QString product;   // PE ProductName（用于折叠同目录附带子入口）
};

class AppCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int count READ count NOTIFY catalogChanged)

public:
    explicit AppCatalog(QString userDataDir = {}, QObject* parent = nullptr);

    const QVector<CatalogApp>& apps() const { return m_apps; }
    bool loading() const { return m_loading; }
    int count() const { return m_apps.size(); }

    // 异步刷新应用清单；minIntervalMs > 0 时距上次扫描不足该间隔则跳过
    Q_INVOKABLE void refreshAsync(qint64 minIntervalMs = 0);

signals:
    void catalogChanged();
    void loadingChanged();

private:
    static QVector<CatalogApp> scanAndBuild();
    static bool catalogEquals(const QVector<CatalogApp>& a, const QVector<CatalogApp>& b);
    QString cacheFilePath() const;
    void loadCache();
    void saveCache() const;

    QString m_userDataDir;
    QVector<CatalogApp> m_apps;
    bool m_loading = false;
    std::atomic_bool m_scanning{false};
    qint64 m_lastScanMs = 0;
};

} // namespace macglass
