#include "core/AppConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace macglass {

namespace {

void copyDirRecursively(const QString& srcPath, const QString& dstPath)
{
    const QDir srcDir(srcPath);
    if (!srcDir.exists()) {
        return;
    }
    QDir().mkpath(dstPath);
    const QFileInfoList entries = srcDir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& entry : entries) {
        const QString target = QDir(dstPath).filePath(entry.fileName());
        if (entry.isDir()) {
            copyDirRecursively(entry.absoluteFilePath(), target);
        } else if (!QFileInfo::exists(target)) {
            QFile::copy(entry.absoluteFilePath(), target);
        }
    }
}

void migrateLegacyUserDataIfNeeded(const QString& appData, const QString& targetDir)
{
    static bool s_checked = false;
    if (s_checked) {
        return;
    }
    s_checked = true;

    if (QDir(targetDir).exists()) {
        return;
    }
    const QString legacyDir = QDir(appData).filePath(QStringLiteral("mac-glass-shell"));
    if (!QDir(legacyDir).exists()) {
        return;
    }

    QDir().mkpath(targetDir);

    // 仅迁移业务数据与用户配置，忽略旧版 Electron/Chromium 缓存目录
    const QStringList subDirs = {
        QStringLiteral("workspace"),
        QStringLiteral("custom-icons"),
        QStringLiteral("clip"),
        QStringLiteral("cursors"),
    };
    for (const QString& sub : subDirs) {
        const QString src = QDir(legacyDir).filePath(sub);
        if (QDir(src).exists()) {
            copyDirRecursively(src, QDir(targetDir).filePath(sub));
        }
    }

    const QStringList dataFiles = {
        QStringLiteral("hub.json"),
        QStringLiteral("taskbar-state.json"),
        QStringLiteral("notif-apps.json"),
        QStringLiteral("notif-native-banners.json"),
        QStringLiteral("seen-apps.json"),
        QStringLiteral("dock-minimized.json"),
        QStringLiteral("tray-left-learned.json"),
        QStringLiteral("tray-win-meta.json"),
        QStringLiteral("learned-min-btns.json"),
    };
    for (const QString& name : dataFiles) {
        const QString src = QDir(legacyDir).filePath(name);
        const QString dst = QDir(targetDir).filePath(name);
        if (QFileInfo::exists(src) && !QFileInfo::exists(dst)) {
            QFile::copy(src, dst);
        }
    }
}

} // namespace

AppConfig::AppConfig(QObject* parent)
    : QObject(parent)
{
    // 用户数据目录统一为 %APPDATA%\MacGlass (AppData\Roaming)，首次启动时自动从旧版 mac-glass-shell 迁移配置
    QString appData = qEnvironmentVariable("APPDATA");
    if (appData.isEmpty()) {
        appData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    }
    m_userDataDir = QDir(appData).filePath(QStringLiteral("MacGlass"));
    migrateLegacyUserDataIfNeeded(appData, m_userDataDir);

    // 优先找可执行文件旁的 services/（打包后路径），其次向上回溯仓库根目录（开发期路径）
    QDir dir(QCoreApplication::applicationDirPath());
    for (int depth = 0; depth < 6; ++depth) {
        if (m_bridgeExePath.isEmpty()) {
            const QString candidate = dir.filePath(QStringLiteral("services/win32-bridge.exe"));
            if (QFileInfo::exists(candidate)) {
                m_bridgeExePath = QDir::cleanPath(candidate);
            }
        }
        if (m_smtcScriptPath.isEmpty()) {
            const QString smtc = dir.filePath(QStringLiteral("services/smtc-reader.ps1"));
            if (QFileInfo::exists(smtc)) {
                m_smtcScriptPath = QDir::cleanPath(smtc);
            }
        }
        if (!m_bridgeExePath.isEmpty() && !m_smtcScriptPath.isEmpty()) {
            break;
        }
        if (!dir.cdUp()) {
            break;
        }
    }
}

QString AppConfig::userDataDir() const
{
    return m_userDataDir;
}

QString AppConfig::bridgeExePath() const
{
    return m_bridgeExePath;
}

QString AppConfig::smtcScriptPath() const
{
    return m_smtcScriptPath;
}

} // namespace macglass
