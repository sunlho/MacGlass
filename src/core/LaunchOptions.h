#pragma once

#include <QCoreApplication>
#include <QString>
#include <QStringList>

namespace macglass {

struct LaunchOptions {
    bool afterUpdate = false;
    int lockWaitMs = 15000;
    bool disableBlur = false;
    QString moduleName = QStringLiteral("all");
    QStringList rawArguments;

    static LaunchOptions parse(const QCoreApplication& app);
};

} // namespace macglass
