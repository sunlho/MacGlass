#include "core/LaunchOptions.h"

#include <QCommandLineOption>
#include <QCommandLineParser>

namespace macglass {

LaunchOptions LaunchOptions::parse(const QCoreApplication& app)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("MacGlass Qt Native Desktop Shell"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption afterUpdateOpt(
        QStringLiteral("mg-after-update"),
        QStringLiteral("Wait up to 15s for the previous instance to exit after an update."));

    const QCommandLineOption waitMsOpt(
        QStringLiteral("wait-ms"),
        QStringLiteral("Custom timeout in ms when waiting for the single-instance lock."),
        QStringLiteral("ms"),
        QStringLiteral("15000"));

    const QCommandLineOption noBlurOpt(
        QStringLiteral("no-blur"),
        QStringLiteral("Disable DWM acrylic blur on shell overlay windows."));

    const QCommandLineOption moduleOpt(
        QStringLiteral("module"),
        QStringLiteral("Run a specific shell module (e.g. all, spotlight, menubar)."),
        QStringLiteral("name"),
        QStringLiteral("all"));

    parser.addOption(afterUpdateOpt);
    parser.addOption(waitMsOpt);
    parser.addOption(noBlurOpt);
    parser.addOption(moduleOpt);

    // 兼容未来未知参数（例如 Electron/系统传入的附加标记），不因未知参数直接崩溃
    parser.setOptionsAfterPositionalArgumentsMode(QCommandLineParser::ParseAsOptions);
    parser.parse(app.arguments());

    if (parser.isSet(QStringLiteral("help"))) {
        parser.showHelp(0);
    }
    if (parser.isSet(QStringLiteral("version"))) {
        parser.showVersion();
    }

    LaunchOptions opts;
    opts.rawArguments = app.arguments();
    opts.afterUpdate = parser.isSet(afterUpdateOpt);
    opts.disableBlur = parser.isSet(noBlurOpt);
    opts.moduleName = parser.value(moduleOpt).trimmed().toLower();
    if (opts.moduleName.isEmpty()) {
        opts.moduleName = QStringLiteral("all");
    }

    bool ok = false;
    const int parsedWait = parser.value(waitMsOpt).toInt(&ok);
    if (ok && parsedWait >= 0) {
        opts.lockWaitMs = parsedWait;
    }

    return opts;
}

} // namespace macglass
