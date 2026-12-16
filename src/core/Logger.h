#pragma once

#include <QString>
#include <functional>

namespace macglass {

class Logger {
public:
    static void init(const QString& userDataDir);
    static void setEmergencyCleanup(std::function<void()> callback);
    static void shutdown();

    static QString logDir();
    static QString crashDir();
};

} // namespace macglass
