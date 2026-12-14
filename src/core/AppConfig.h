#pragma once

#include <QObject>
#include <QString>

namespace macglass {

class AppConfig : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString userDataDir READ userDataDir CONSTANT)
    Q_PROPERTY(QString bridgeExePath READ bridgeExePath CONSTANT)
    Q_PROPERTY(QString smtcScriptPath READ smtcScriptPath CONSTANT)

public:
    explicit AppConfig(QObject* parent = nullptr);

    QString userDataDir() const;
    QString bridgeExePath() const;
    QString smtcScriptPath() const;

private:
    QString m_userDataDir;
    QString m_bridgeExePath;
    QString m_smtcScriptPath;
};

} // namespace macglass
