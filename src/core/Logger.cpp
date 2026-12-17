#include "core/Logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfoList>
#include <QtLogging>

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#endif

namespace macglass {

namespace {

std::shared_ptr<spdlog::logger> g_logger;
QString g_logDir;
QString g_crashDir;
std::mutex g_cleanupMutex;
std::function<void()> g_emergencyCleanup;
std::atomic_flag g_crashHandled = ATOMIC_FLAG_INIT;

void runEmergencyCleanupOnce()
{
    std::function<void()> fn;
    {
        std::lock_guard<std::mutex> lock(g_cleanupMutex);
        fn = std::move(g_emergencyCleanup);
    }
    if (fn) {
        try {
            fn();
        } catch (...) {
        }
    }
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    std::string loc;
    if (ctx.file && ctx.file[0] != '\0') {
        loc = std::string(" (") + ctx.file + ":" + std::to_string(ctx.line) + ")";
    }
    const std::string text = msg.toUtf8().toStdString() + loc;

    if (g_logger) {
        switch (type) {
        case QtDebugMsg:
            g_logger->debug("[Qt] {}", text);
            break;
        case QtInfoMsg:
            g_logger->info("[Qt] {}", text);
            break;
        case QtWarningMsg:
            g_logger->warn("[Qt] {}", text);
            break;
        case QtCriticalMsg:
            g_logger->error("[Qt] {}", text);
            break;
        case QtFatalMsg:
            g_logger->critical("[Qt FATAL] {}", text);
            g_logger->flush();
            runEmergencyCleanupOnce();
            break;
        }
    }

    if (type == QtFatalMsg) {
        std::abort();
    }
}

#ifdef _WIN32

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(
    HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
    PMINIDUMP_EXCEPTION_INFORMATION,
    PMINIDUMP_USER_STREAM_INFORMATION,
    PMINIDUMP_CALLBACK_INFORMATION);

void pruneOldDumps(const QString& dirPath, int keepCount)
{
    QDir dir(dirPath);
    const QFileInfoList files = dir.entryInfoList(
        {QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    for (int i = keepCount; i < files.size(); ++i) {
        QFile::remove(files.at(i).absoluteFilePath());
    }
}

std::wstring writeMiniDumpFile(EXCEPTION_POINTERS* ep)
{
    if (g_crashDir.isEmpty()) {
        return {};
    }

    HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
    if (!dbghelp) {
        return {};
    }
    auto writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(
        GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    if (!writeDump) {
        FreeLibrary(dbghelp);
        return {};
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t fileName[128]{};
    std::swprintf(fileName, sizeof(fileName) / sizeof(wchar_t),
                  L"MacGlass-%04u%02u%02u-%02u%02u%02u-%lu.dmp",
                  st.wYear, st.wMonth, st.wDay,
                  st.wHour, st.wMinute, st.wSecond,
                  static_cast<unsigned long>(GetCurrentProcessId()));

    std::wstring fullPath = g_crashDir.toStdWString();
    if (!fullPath.empty() && fullPath.back() != L'\\' && fullPath.back() != L'/') {
        fullPath += L'\\';
    }
    fullPath += fileName;

    HANDLE hFile = CreateFileW(
        fullPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ep;
        mei.ClientPointers = FALSE;

        // 仅保留异常上下文、模块列表与线程栈（~200KB）；不启用 MiniDumpWithDataSegs 以避免把上百个 DLL 数据段全部落盘（~50MB）
        const auto dumpType = static_cast<MINIDUMP_TYPE>(
            MiniDumpNormal | MiniDumpWithThreadInfo);
        writeDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
                  dumpType, ep ? &mei : nullptr, nullptr, nullptr);
        CloseHandle(hFile);
    } else {
        fullPath.clear();
    }

    FreeLibrary(dbghelp);
    return fullPath;
}

LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS* ep)
{
    if (g_crashHandled.test_and_set()) {
        return EXCEPTION_EXECUTE_HANDLER;
    }

    // 第一时间恢复 Windows 原生任务栏，避免崩溃后任务栏残留隐藏
    runEmergencyCleanupOnce();

    const unsigned long code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0UL;
    const void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;

    wchar_t modPath[MAX_PATH]{};
    HMODULE hMod = nullptr;
    if (addr && GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(addr), &hMod)) {
        GetModuleFileNameW(hMod, modPath, MAX_PATH);
    }

    const std::wstring dmpPath = writeMiniDumpFile(ep);

    if (g_logger) {
        g_logger->critical(
            "Unhandled SEH exception! code=0x{:08X}, addr=0x{:016X}, module={}, dump={}",
            code,
            reinterpret_cast<std::uintptr_t>(addr),
            QString::fromWCharArray(modPath).toUtf8().toStdString(),
            QString::fromStdWString(dmpPath).toUtf8().toStdString());
        g_logger->flush();
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

#endif // _WIN32

void terminateHandler()
{
    if (!g_crashHandled.test_and_set()) {
        runEmergencyCleanupOnce();
        if (g_logger) {
            try {
                if (auto ep = std::current_exception()) {
                    std::rethrow_exception(ep);
                }
                g_logger->critical("std::terminate called without active exception");
            } catch (const std::exception& e) {
                g_logger->critical("std::terminate caught std::exception: {}", e.what());
            } catch (...) {
                g_logger->critical("std::terminate caught unknown exception");
            }
            g_logger->flush();
        }
    }
    std::abort();
}

} // namespace

void Logger::init(const QString& userDataDir)
{
    g_logDir = QDir(userDataDir).filePath(QStringLiteral("logs"));
    g_crashDir = QDir(userDataDir).filePath(QStringLiteral("crashes"));
    QDir().mkpath(g_logDir);
    QDir().mkpath(g_crashDir);

#ifdef _WIN32
    pruneOldDumps(g_crashDir, 10);
#endif

    try {
        const QString logFile = QDir(g_logDir).filePath(QStringLiteral("macglass.log"));
        std::vector<spdlog::sink_ptr> sinks;
        // 单文件 5MB，保留最近 3 个滚动日志
        sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            QFile::encodeName(logFile).toStdString(), 5 * 1024 * 1024, 3));

        if (!qEnvironmentVariableIsEmpty("QT_FORCE_STDERR_LOGGING")) {
            sinks.push_back(std::make_shared<spdlog::sinks::stderr_color_sink_mt>());
        }

        g_logger = std::make_shared<spdlog::logger>("macglass", sinks.begin(), sinks.end());
        g_logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [t:%t] %v");
        g_logger->set_level(spdlog::level::debug);
        g_logger->flush_on(spdlog::level::warn);
        spdlog::register_logger(g_logger);
        spdlog::set_default_logger(g_logger);
        spdlog::flush_every(std::chrono::seconds(3));

        g_logger->info("================ MacGlass {} starting (pid={}) ================",
                       QCoreApplication::applicationVersion().toUtf8().toStdString(),
                       static_cast<unsigned long>(QCoreApplication::applicationPid()));
        g_logger->info("Log dir: {}, Crash dir: {}",
                       g_logDir.toUtf8().toStdString(),
                       g_crashDir.toUtf8().toStdString());
        g_logger->flush();
    } catch (...) {
        // 日志初始化失败不应阻断主程序启动
    }

    qInstallMessageHandler(qtMessageHandler);
    std::set_terminate(terminateHandler);

#ifdef _WIN32
    SetUnhandledExceptionFilter(unhandledExceptionFilter);
#endif
}

void Logger::setEmergencyCleanup(std::function<void()> callback)
{
    std::lock_guard<std::mutex> lock(g_cleanupMutex);
    g_emergencyCleanup = std::move(callback);
}

void Logger::shutdown()
{
    qInstallMessageHandler(nullptr);
    {
        std::lock_guard<std::mutex> lock(g_cleanupMutex);
        g_emergencyCleanup = nullptr;
    }
    if (g_logger) {
        g_logger->info("MacGlass shutting down cleanly");
        g_logger->flush();
        spdlog::shutdown();
        g_logger.reset();
    }
}

QString Logger::logDir()
{
    return g_logDir;
}

QString Logger::crashDir()
{
    return g_crashDir;
}

} // namespace macglass
