#include "core/AppConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace macglass {

AppConfig::AppConfig(QObject* parent)
    : QObject(parent)
{
    // 与 Electron 版 app.getPath('appData') 保持完全一致：%APPDATA%\mac-glass-shell (AppData\Roaming)
    QString appData = qEnvironmentVariable("APPDATA");
    if (appData.isEmpty()) {
        appData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    }
    m_userDataDir = QDir(appData).filePath(QStringLiteral("mac-glass-shell"));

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
