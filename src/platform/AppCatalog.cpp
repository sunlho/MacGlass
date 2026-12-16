#include "platform/AppCatalog.h"
#include "core/PerfMonitor.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <QThreadPool>
#include <algorithm>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <propsys.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <winver.h>
#endif

namespace macglass {

namespace {

struct RawApp {
    QString name;
    QString path;
    QString target;
    QString args;
    QString folder;
    QString source;
    QString aumid;
    QString icon;
    QString iconFrom;
    QString product;
};

QString normalizeSlashes(const QString& p)
{
    return QDir::toNativeSeparators(p).trimmed();
}

QString realPathCached(const QString& p, QHash<QString, QString>& cache)
{
    if (p.isEmpty()) {
        return {};
    }
    const bool isFs = (p.size() >= 3 && p.at(1) == QLatin1Char(':') && (p.at(2) == QLatin1Char('\\') || p.at(2) == QLatin1Char('/')))
        || p.startsWith(QLatin1String("\\\\"));
    if (!isFs) {
        return p;
    }
    const auto it = cache.constFind(p);
    if (it != cache.constEnd()) {
        return *it;
    }
    QString r = normalizeSlashes(p);
    const QString canon = QFileInfo(r).canonicalFilePath();
    if (!canon.isEmpty()) {
        r = QDir::toNativeSeparators(canon);
    }
    cache.insert(p, r);
    return r;
}

QString baseNameOf(const QString& p)
{
    if (p.isEmpty()) return {};
    const int idx = std::max(p.lastIndexOf(QLatin1Char('\\')), p.lastIndexOf(QLatin1Char('/')));
    return idx >= 0 ? p.mid(idx + 1) : p;
}

QString dirNameOf(const QString& p)
{
    if (p.isEmpty()) return {};
    QString s = normalizeSlashes(p);
    while (s.size() > 3 && s.endsWith(QLatin1Char('\\'))) {
        s.chop(1);
    }
    const int idx = s.lastIndexOf(QLatin1Char('\\'));
    return idx > 0 ? s.left(idx) : QString();
}

#ifdef _WIN32

QString expandEnv(const QString& in)
{
    if (in.isEmpty() || !in.contains(QLatin1Char('%'))) {
        return in;
    }
    const std::wstring w = in.toStdWString();
    wchar_t buf[MAX_PATH * 4] = {};
    const DWORD n = ExpandEnvironmentStringsW(w.c_str(), buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) {
        return QString::fromWCharArray(buf);
    }
    return in;
}

QString queryRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName)
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey) {
        return {};
    }
    wchar_t buf[2048] = {};
    DWORD type = 0;
    DWORD cb = sizeof(buf);
    QString out;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        out = QString::fromWCharArray(buf).trimmed();
    }
    RegCloseKey(hKey);
    return out;
}

QString readPeProductName(const QString& exePath)
{
    if (exePath.isEmpty() || !exePath.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
        return {};
    }
    const std::wstring w = QDir::toNativeSeparators(exePath).toStdWString();
    DWORD handle = 0;
    const DWORD sz = GetFileVersionInfoSizeW(w.c_str(), &handle);
    if (sz == 0 || sz > 2 * 1024 * 1024) {
        return {};
    }
    QByteArray buf(static_cast<int>(sz), Qt::Uninitialized);
    if (!GetFileVersionInfoW(w.c_str(), 0, sz, buf.data())) {
        return {};
    }
    struct LangCp { WORD lang; WORD cp; };
    LangCp* trans = nullptr;
    UINT transLen = 0;
    QStringList subBlocks;
    if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&trans), &transLen)
        && trans && transLen >= sizeof(LangCp)) {
        subBlocks.push_back(QStringLiteral("\\StringFileInfo\\%1%2\\ProductName")
                                .arg(trans[0].lang, 4, 16, QLatin1Char('0'))
                                .arg(trans[0].cp, 4, 16, QLatin1Char('0')));
    }
    subBlocks.push_back(QStringLiteral("\\StringFileInfo\\040904b0\\ProductName"));
    subBlocks.push_back(QStringLiteral("\\StringFileInfo\\080404b0\\ProductName"));
    for (const QString& sb : subBlocks) {
        wchar_t* val = nullptr;
        UINT len = 0;
        const std::wstring wsb = sb.toStdWString();
        if (VerQueryValueW(buf.data(), wsb.c_str(), reinterpret_cast<void**>(&val), &len) && val && len > 0) {
            const QString s = QString::fromWCharArray(val).trimmed();
            if (!s.isEmpty()) {
                return s;
            }
        }
    }
    return {};
}

bool resolveShortcut(const QString& lnkPath, QString& outTarget, QString& outArgs)
{
    outTarget.clear();
    outArgs.clear();
    static constexpr CLSID kClsidShellLink = {
        0x00021401, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };
    static constexpr IID kIidShellLinkW = {
        0x000214F9, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };
    static constexpr IID kIidPersistFile = {
        0x0000010B, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };

    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(kClsidShellLink, nullptr, CLSCTX_INPROC_SERVER, kIidShellLinkW,
                                reinterpret_cast<void**>(&link))) || !link) {
        return false;
    }
    bool ok = false;
    IPersistFile* pf = nullptr;
    if (SUCCEEDED(link->QueryInterface(kIidPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
        const std::wstring wPath = QDir::toNativeSeparators(lnkPath).toStdWString();
        if (SUCCEEDED(pf->Load(wPath.c_str(), STGM_READ))) {
            wchar_t targetBuf[MAX_PATH * 2] = {};
            wchar_t argsBuf[2048] = {};
            WIN32_FIND_DATAW fd{};
            if (SUCCEEDED(link->GetPath(targetBuf, static_cast<int>(std::size(targetBuf)), &fd, SLGP_RAWPATH))) {
                outTarget = expandEnv(QString::fromWCharArray(targetBuf).trimmed());
            }
            if (SUCCEEDED(link->GetArguments(argsBuf, static_cast<int>(std::size(argsBuf))))) {
                outArgs = QString::fromWCharArray(argsBuf).trimmed();
            }
            ok = true;
        }
        pf->Release();
    }
    link->Release();
    return ok;
}

bool readUrlFile(const QString& filePath, QString& outUrl, QString& outIcon)
{
    outUrl.clear();
    outIcon.clear();
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1String("URL="), Qt::CaseInsensitive)) {
            outUrl = line.mid(4).trimmed();
        } else if (line.startsWith(QLatin1String("IconFile="), Qt::CaseInsensitive)) {
            outIcon = line.mid(9).trimmed();
        }
    }
    if (outUrl.isEmpty()) {
        return false;
    }
    static const QRegularExpression kWebRe(QStringLiteral("^(https?|ftp|mailto):"), QRegularExpression::CaseInsensitiveOption);
    if (kWebRe.match(outUrl).hasMatch()) {
        return false;
    }
    if (!outIcon.isEmpty() && !QFileInfo::exists(outIcon)) {
        outIcon.clear();
    }
    return true;
}

void collectFiles(const QString& dirPath, const QStringList& nameFilters, QStringList& acc, int depth)
{
    QDir dir(dirPath);
    if (!dir.exists()) {
        return;
    }
    const QFileInfoList files = dir.entryInfoList(nameFilters, QDir::Files | QDir::Readable);
    for (const QFileInfo& fi : files) {
        acc.push_back(QDir::toNativeSeparators(fi.absoluteFilePath()));
    }
    if (depth <= 0) {
        return;
    }
    const QFileInfoList subDirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QFileInfo& sub : subDirs) {
        collectFiles(sub.absoluteFilePath(), nameFilters, acc, depth - 1);
    }
}

QString mainExeIn(const QString& dirPath, const QString& appName)
{
    QStringList exes;
    collectFiles(dirPath, {QStringLiteral("*.exe")}, exes, 1);
    QString best;
    qint64 bestScore = -1;
    static const QRegularExpression kNonWord(QStringLiteral("[^A-Za-z0-9\\x{4e00}-\\x{9fa5}]"));
    static const QRegularExpression kSkipPrefix(
        QStringLiteral("^(unins|uninstall|setup|install|update|updater|crash|report|helper|redist|vc_?redist|dxsetup|ue4prereq|launcherhelper|elevate|repair)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSkipAny(
        QStringLiteral("(crash|report|helper|updater|uninst|setup)"),
        QRegularExpression::CaseInsensitiveOption);

    const QString key = QString(appName).remove(kNonWord).toLower();
    QString normRoot = normalizeSlashes(dirPath);
    while (normRoot.endsWith(QLatin1Char('\\'))) normRoot.chop(1);

    for (const QString& e : exes) {
        const QFileInfo fi(e);
        const QString n = fi.completeBaseName().toLower();
        if (kSkipPrefix.match(n).hasMatch() || kSkipAny.match(n).hasMatch()) {
            continue;
        }
        qint64 score = fi.size() / 1024;
        const QString nk = QString(n).remove(kNonWord);
        if (!key.isEmpty() && !nk.isEmpty() && (key.contains(nk) || nk.contains(key))) {
            score += 1000000000LL;
        }
        QString parentDir = normalizeSlashes(fi.absolutePath());
        while (parentDir.endsWith(QLatin1Char('\\'))) parentDir.chop(1);
        if (parentDir.size() == normRoot.size()) {
            score += 1000000LL;
        }
        if (score > bestScore) {
            bestScore = score;
            best = e;
        }
    }
    return best;
}

void scanStartMenu(QVector<RawApp>& out)
{
    QStringList roots;
    const QString progData = qEnvironmentVariable("ProgramData");
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!progData.isEmpty()) {
        roots.push_back(QDir::toNativeSeparators(progData + QStringLiteral("\\Microsoft\\Windows\\Start Menu\\Programs")));
    }
    if (!appData.isEmpty()) {
        roots.push_back(QDir::toNativeSeparators(appData + QStringLiteral("\\Microsoft\\Windows\\Start Menu\\Programs")));
    }

    for (const QString& root : roots) {
        QStringList lnks;
        collectFiles(root, {QStringLiteral("*.lnk")}, lnks, 6);
        for (const QString& f : lnks) {
            QString target;
            QString args;
            resolveShortcut(f, target, args);
            QString rel = f.mid(root.size());
            while (rel.startsWith(QLatin1Char('\\')) || rel.startsWith(QLatin1Char('/'))) {
                rel.remove(0, 1);
            }
            const int sep = rel.lastIndexOf(QLatin1Char('\\'));
            const QString folder = sep > 0 ? rel.left(sep) : QString();

            RawApp item;
            item.name = QFileInfo(f).completeBaseName();
            item.path = f;
            item.target = target;
            item.args = args;
            item.folder = folder;
            item.source = QStringLiteral("startmenu");
            if (!target.isEmpty() && target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
                item.product = readPeProductName(target);
            }
            out.push_back(std::move(item));
        }
    }
}

void scanStoreApps(QVector<RawApp>& out)
{
    static constexpr KNOWNFOLDERID kFolderIdAppsFolder = {
        0x1E87508D, 0x89C2, 0x42F0, {0x8A, 0x7E, 0x64, 0x5A, 0x0F, 0x50, 0xCA, 0x58}
    };
    static constexpr IID kIidShellItem = {
        0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}
    };
    static constexpr IID kIidShellItem2 = {
        0x7E9FB0D3, 0x919F, 0x4307, {0xAB, 0x2E, 0x9B, 0x18, 0x60, 0x31, 0x0C, 0x93}
    };
    static constexpr IID kIidEnumShellItems = {
        0x70629033, 0xE363, 0x4A28, {0xA5, 0x67, 0x0D, 0xB7, 0x80, 0x06, 0xE6, 0xD7}
    };
    static constexpr GUID kBhidEnumItems = {
        0x94F60519, 0x2850, 0x4924, {0xAA, 0x5A, 0xD1, 0x5E, 0x84, 0x86, 0x87, 0x39}
    };
    static constexpr PROPERTYKEY kPkeyAppUserModelId = {
        {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}},
        5
    };

    IShellItem* appsFolder = nullptr;
    if (FAILED(SHGetKnownFolderItem(kFolderIdAppsFolder, KF_FLAG_DEFAULT, nullptr, kIidShellItem,
                                    reinterpret_cast<void**>(&appsFolder))) || !appsFolder) {
        return;
    }

    IEnumShellItems* enumerator = nullptr;
    if (SUCCEEDED(appsFolder->BindToHandler(nullptr, kBhidEnumItems, kIidEnumShellItems,
                                            reinterpret_cast<void**>(&enumerator))) && enumerator) {
        IShellItem* item = nullptr;
        ULONG fetched = 0;
        while (enumerator->Next(1, &item, &fetched) == S_OK && fetched == 1 && item) {
            IShellItem2* item2 = nullptr;
            if (SUCCEEDED(item->QueryInterface(kIidShellItem2, reinterpret_cast<void**>(&item2))) && item2) {
                PWSTR pName = nullptr;
                PWSTR pAumid = nullptr;
                if (SUCCEEDED(item2->GetDisplayName(SIGDN_NORMALDISPLAY, &pName)) && pName) {
                    if (SUCCEEDED(item2->GetString(kPkeyAppUserModelId, &pAumid)) && pAumid) {
                        const QString name = QString::fromWCharArray(pName).trimmed();
                        const QString aumid = QString::fromWCharArray(pAumid).trimmed();
                        if (!name.isEmpty() && !aumid.isEmpty()) {
                            // 排除纯传统路径 AUMID（已由 StartMenu 扫描），保留带 '!' 的 UWP/Store 或已知系统 App
                            RawApp app;
                            app.name = name;
                            app.aumid = aumid;
                            app.path = QStringLiteral("shell:AppsFolder\\") + aumid;
                            app.source = QStringLiteral("store");
                            out.push_back(std::move(app));
                        }
                        CoTaskMemFree(pAumid);
                    }
                    CoTaskMemFree(pName);
                }
                item2->Release();
            }
            item->Release();
            item = nullptr;
        }
        enumerator->Release();
    }
    appsFolder->Release();
}

void scanUrlShortcuts(QVector<RawApp>& out)
{
    QStringList roots;
    const QString progData = qEnvironmentVariable("ProgramData");
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!progData.isEmpty()) {
        roots.push_back(QDir::toNativeSeparators(progData + QStringLiteral("\\Microsoft\\Windows\\Start Menu\\Programs")));
    }
    if (!appData.isEmpty()) {
        roots.push_back(QDir::toNativeSeparators(appData + QStringLiteral("\\Microsoft\\Windows\\Start Menu\\Programs")));
    }
    for (const QString& root : roots) {
        QStringList urls;
        collectFiles(root, {QStringLiteral("*.url")}, urls, 6);
        for (const QString& f : urls) {
            QString url, icon;
            if (!readUrlFile(f, url, icon)) continue;
            QString rel = f.mid(root.size());
            while (rel.startsWith(QLatin1Char('\\'))) rel.remove(0, 1);
            const int sep = rel.lastIndexOf(QLatin1Char('\\'));
            RawApp item;
            item.name = QFileInfo(f).completeBaseName();
            item.path = f;
            item.target = url;
            item.folder = sep > 0 ? rel.left(sep) : QString();
            item.source = QStringLiteral("starturl");
            item.icon = icon;
            out.push_back(std::move(item));
        }
    }
}

void scanDesktopShortcuts(QVector<RawApp>& out)
{
    QStringList roots;
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_DESKTOPDIRECTORY, nullptr, 0, buf))) {
        roots.push_back(QString::fromWCharArray(buf));
    }
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, buf))) {
        roots.push_back(QString::fromWCharArray(buf));
    }
    for (const QString& root : roots) {
        if (root.isEmpty()) continue;
        QStringList files;
        collectFiles(root, {QStringLiteral("*.lnk"), QStringLiteral("*.url")}, files, 0);
        for (const QString& f : files) {
            const QString name = QFileInfo(f).completeBaseName();
            if (f.endsWith(QLatin1String(".url"), Qt::CaseInsensitive)) {
                QString url, icon;
                if (readUrlFile(f, url, icon)) {
                    RawApp item;
                    item.name = name;
                    item.path = f;
                    item.target = url;
                    item.source = QStringLiteral("desktop");
                    item.icon = icon;
                    out.push_back(std::move(item));
                }
                continue;
            }
            QString target, args;
            if (!resolveShortcut(f, target, args)) continue;
            if (!target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) || !QFileInfo::exists(target)) continue;
            RawApp item;
            item.name = name;
            item.path = f;
            item.target = target;
            item.args = args;
            item.source = QStringLiteral("desktop");
            item.product = readPeProductName(target);
            out.push_back(std::move(item));
        }
    }
}

void scanSteamApps(QVector<RawApp>& out)
{
    QStringList cands;
    cands.push_back(queryRegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"));
    cands.push_back(queryRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"));
    cands.push_back(queryRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"));
    QString steam;
    for (QString c : cands) {
        c = normalizeSlashes(c);
        while (c.endsWith(QLatin1Char('\\'))) c.chop(1);
        if (c.size() > 2 && QFileInfo::exists(c + QStringLiteral("\\steamapps\\libraryfolders.vdf"))) {
            steam = c;
            break;
        }
    }
    if (steam.isEmpty()) {
        return;
    }

    QStringList libs = {steam};
    QFile vdf(steam + QStringLiteral("\\steamapps\\libraryfolders.vdf"));
    if (vdf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(vdf.readAll());
        static const QRegularExpression kPathRe(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));
        auto mit = kPathRe.globalMatch(text);
        while (mit.hasNext()) {
            QString p = mit.next().captured(1);
            p.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
            p = normalizeSlashes(p);
            while (p.endsWith(QLatin1Char('\\'))) p.chop(1);
            if (QDir(p).exists()) {
                bool dup = false;
                for (const QString& ex : libs) {
                    if (ex.compare(p, Qt::CaseInsensitive) == 0) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) libs.push_back(p);
            }
        }
    }

    auto acfValue = [](const QString& txt, const QString& key) -> QString {
        const QRegularExpression re(QStringLiteral("\"") + key + QStringLiteral("\"\\s+\"([^\"]*)\""),
                                    QRegularExpression::CaseInsensitiveOption);
        const auto m = re.match(txt);
        return m.hasMatch() ? m.captured(1) : QString();
    };

    static const QRegularExpression kSteamJunk(
        QStringLiteral("redistributable|steamworks|proton|steam linux runtime|dedicated server|sdk\\b|\\bsoundtrack\\b"),
        QRegularExpression::CaseInsensitiveOption);

    QSet<QString> seen;
    for (const QString& lib : libs) {
        const QString appsDir = lib + QStringLiteral("\\steamapps");
        QDir dir(appsDir);
        const QFileInfoList acfs = dir.entryInfoList({QStringLiteral("appmanifest_*.acf")}, QDir::Files);
        for (const QFileInfo& fi : acfs) {
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            const QString txt = QString::fromUtf8(f.readAll());
            const QString appid = acfValue(txt, QStringLiteral("appid"));
            const QString name = acfValue(txt, QStringLiteral("name"));
            const QString installSub = acfValue(txt, QStringLiteral("installdir"));
            if (appid.isEmpty() || name.isEmpty() || seen.contains(appid)) continue;
            seen.insert(appid);
            if (kSteamJunk.match(name).hasMatch()) continue;
            const QString installDir = !installSub.isEmpty()
                ? (appsDir + QStringLiteral("\\common\\") + installSub)
                : QString();
            if (!installDir.isEmpty() && !QDir(installDir).exists()) continue;

            QString icon;
            const QString lc = steam + QStringLiteral("\\appcache\\librarycache\\") + appid + QStringLiteral("_icon.jpg");
            if (QFileInfo::exists(lc)) {
                icon = lc;
            }
            const QString exe = !installDir.isEmpty() ? mainExeIn(installDir, name) : QString();

            RawApp item;
            item.name = name;
            item.path = QStringLiteral("steam://rungameid/") + appid;
            item.target = item.path;
            item.folder = QStringLiteral("Steam");
            item.source = QStringLiteral("steam");
            item.icon = icon;
            item.iconFrom = exe;
            out.push_back(std::move(item));
        }
    }
}

void scanRegistryUninstall(QVector<RawApp>& out)
{
    struct HiveSpec {
        HKEY hive;
        const wchar_t* path;
    };
    const HiveSpec kHives[] = {
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
        {HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
    };
    static const QRegularExpression kReleaseJunk(QStringLiteral("update|hotfix|patch"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kIconIdx(QStringLiteral(",\\s*-?\\d+$"));
    static const QRegularExpression kBadExe(QStringLiteral("^(unins|uninstall|setup|install|update)"), QRegularExpression::CaseInsensitiveOption);

    for (const auto& h : kHives) {
        HKEY root = nullptr;
        if (RegOpenKeyExW(h.hive, h.path, 0, KEY_READ, &root) != ERROR_SUCCESS || !root) {
            continue;
        }
        wchar_t subName[256] = {};
        for (DWORD idx = 0;; ++idx) {
            DWORD subLen = static_cast<DWORD>(std::size(subName));
            if (RegEnumKeyExW(root, idx, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
                break;
            }
            HKEY sub = nullptr;
            if (RegOpenKeyExW(root, subName, 0, KEY_READ, &sub) != ERROR_SUCCESS || !sub) {
                continue;
            }
            auto readStr = [sub](const wchar_t* val) -> QString {
                wchar_t buf[2048] = {};
                DWORD type = 0, cb = sizeof(buf);
                if (RegQueryValueExW(sub, val, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS
                    && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                    return QString::fromWCharArray(buf).trimmed();
                }
                return {};
            };
            auto readDword = [sub](const wchar_t* val, DWORD& outVal) -> bool {
                DWORD type = 0, cb = sizeof(DWORD);
                return RegQueryValueExW(sub, val, nullptr, &type, reinterpret_cast<LPBYTE>(&outVal), &cb) == ERROR_SUCCESS
                    && type == REG_DWORD;
            };
            auto hasValue = [sub](const wchar_t* val) -> bool {
                return RegQueryValueExW(sub, val, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
            };

            const QString name = readStr(L"DisplayName");
            DWORD sysComp = 0;
            const bool isSysComp = readDword(L"SystemComponent", sysComp) && sysComp == 1;
            const bool hasParent = hasValue(L"ParentKeyName");
            const QString relType = readStr(L"ReleaseType");

            if (!name.isEmpty() && !isSysComp && !hasParent && !kReleaseJunk.match(relType).hasMatch()) {
                QString icon = expandEnv(readStr(L"DisplayIcon"));
                icon.remove(kIconIdx);
                icon = icon.trimmed();
                if (icon.startsWith(QLatin1Char('"')) && icon.endsWith(QLatin1Char('"')) && icon.size() >= 2) {
                    icon = icon.mid(1, icon.size() - 2);
                }
                QString loc = expandEnv(readStr(L"InstallLocation"));
                if (loc.startsWith(QLatin1Char('"')) && loc.endsWith(QLatin1Char('"')) && loc.size() >= 2) {
                    loc = loc.mid(1, loc.size() - 2);
                }

                const QString regIco = (icon.endsWith(QLatin1String(".ico"), Qt::CaseInsensitive) && QFileInfo::exists(icon))
                    ? icon : QString();
                QString exe;
                if (icon.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) && QFileInfo::exists(icon)
                    && !kBadExe.match(baseNameOf(icon)).hasMatch()) {
                    exe = icon;
                } else if (loc.size() > 3 && QDir(loc).exists()) {
                    exe = mainExeIn(loc, name);
                }

                if (!exe.isEmpty()) {
                    RawApp item;
                    item.name = name;
                    item.path = exe;
                    item.target = exe;
                    item.source = QStringLiteral("registry");
                    item.icon = regIco;
                    if (regIco.isEmpty() && icon.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)
                        && QFileInfo::exists(icon) && icon.compare(exe, Qt::CaseInsensitive) != 0) {
                        item.iconFrom = icon;
                    }
                    item.product = readPeProductName(exe);
                    out.push_back(std::move(item));
                }
            }
            RegCloseKey(sub);
        }
        RegCloseKey(root);
    }
}

#endif // _WIN32

// ---------- 1:1 复刻 services/app-catalog.js 分类、分组、本地化与去重逻辑 ----------

QString matchKnownCategory(const QString& hay)
{
    struct CatRule {
        const char* cat;
        QRegularExpression re;
    };
    static const QVector<CatRule> kKnown = {
        {"media", QRegularExpression(QStringLiteral("qq音乐|qqmusic|腾讯视频|qqlive|全民k歌|酷狗|网易云"), QRegularExpression::CaseInsensitiveOption)},
        {"net", QRegularExpression(QStringLiteral("qq浏览器|qqbrowser"), QRegularExpression::CaseInsensitiveOption)},
        {"game", QRegularExpression(QStringLiteral("qq游戏|qqgame|腾讯游戏"), QRegularExpression::CaseInsensitiveOption)},
        {"game", QRegularExpression(QStringLiteral("steam|epic games|wegame|battle\\.net|暴雪|origin|ea app|ubisoft|uplay|gog galaxy|xbox|游戏|game|minecraft|原神|genshin|崩坏|星穹|英雄联盟|league of legends|lol\\b|王者|穿越火线|cf\\b|dnf|地下城|永劫|naraka|valorant|无畏契约|三角洲|和平精英|网易uu|uu加速|迅游|雷神加速|奇游|biubiu|tap ?tap|4399|模拟器|emulator|mumu|雷电模拟|bluestacks|夜神|逍遥"), QRegularExpression::CaseInsensitiveOption)},
        {"social", QRegularExpression(QStringLiteral("微信|wechat|weixin|\\bqq\\b|qqnt|\\btim\\b|钉钉|dingtalk|飞书|feishu|lark|企业微信|wxwork|wecom|telegram|discord|whatsapp|slack|skype|\\bline\\b|kakao|signal|teams|zoom|腾讯会议|wemeet|voov|会议|小红书|微博|weibo|soul|陌陌|知乎|豆瓣|messenger"), QRegularExpression::CaseInsensitiveOption)},
        {"office", QRegularExpression(QStringLiteral("word\\b|excel|powerpoint|outlook|onenote|access\\b|publisher|visio|project\\b|wps|office|notion|obsidian|印象笔记|evernote|有道|youdao|为知|wiz|语雀|石墨|腾讯文档|金山文档|xmind|幕布|mindmanager|todo|滴答|ticktick|日历|calendar|邮件|mail|foxmail|thunderbird|pdf|acrobat|福昕|foxit|百度网盘|baidunetdisk|阿里云盘|夸克|quark|onedrive|dropbox|坚果云|nutstore|icloud|typora|marktext|logseq|joplin|zotero|endnote|知云|anki|todesk|向日葵|sunlogin|teamviewer|anydesk|翻译|translat|deepl|欧路|eudic|copy translator|讯飞|iflytek|微软拼音|搜狗输入|sogou|输入法|元宝|豆包|kimi|deepseek|通义|文心|chatgpt|claude|copilot|gemini|perplexity|cherry studio|chatbox"), QRegularExpression::CaseInsensitiveOption)},
        {"media", QRegularExpression(QStringLiteral("抖音|douyin|快手|kuaishou|网易云|cloudmusic|qq音乐|qqmusic|酷狗|kugou|酷我|kuwo|spotify|apple music|itunes|foobar|musicbee|aimp|potplayer|vlc|mpv|kmplayer|恒星|爱奇艺|iqiyi|腾讯视频|qqlive|优酷|youku|芒果|mgtv|哔哩|bilibili|西瓜|虎牙|huya|斗鱼|douyu|快手直播|抖音直播|直播伴侣|全民k歌|k歌|听歌识曲|喜马拉雅|ximalaya|荔枝|蜻蜓|netflix|youtube|迅雷影音|暴风|media player|电影和电视|movies|groove|播放器|player|kodi|plex|jellyfin"), QRegularExpression::CaseInsensitiveOption)},
        {"creative", QRegularExpression(QStringLiteral("photoshop|illustrator|premiere|after effects|lightroom|indesign|audition|animate|media encoder|acrobat pro|bridge\\b|adobe|figma|sketch|axure|墨刀|即时设计|masterGo|蓝湖|剪映|capcut|必剪|快剪辑|爱剪辑|会声会影|davinci|达芬奇|resolve|blender|cinema ?4d|c4d|maya|3ds ?max|zbrush|substance|unreal|unity hub|houdini|keyshot|sketchup|rhino|autocad|solidworks|coreldraw|krita|gimp|inkscape|affinity|procreate|canva|稿定|创客贴|美图|meitu|醒图|obs|streamlabs|camtasia|bandicam|录屏|screen ?recorder|handbrake|格式工厂|format ?factory|clipchamp|paint\\.net|画图 3d|paint 3d"), QRegularExpression::CaseInsensitiveOption)},
        {"dev", QRegularExpression(QStringLiteral("visual studio|vs ?code|code\\b|cursor|windsurf|trae|antigravity|zed\\b|sublime|notepad\\+\\+|vim|emacs|intellij|idea|pycharm|webstorm|goland|clion|rider|phpstorm|datagrip|rubymine|android studio|jetbrains|toolbox|git\\b|github|gitkraken|sourcetree|fork\\b|docker|podman|postman|apifox|insomnia|hoppscotch|navicat|dbeaver|mysql|workbench|redis|mongodb|compass|pgadmin|sql server|ssms|heidisql|terminal|终端|windows terminal|powershell 7|pwsh|wsl|ubuntu|debian|kali|git bash|xshell|xftp|finalshell|mobaxterm|putty|winscp|termius|tabby|warp|node\\.?js|python|idle\\b|anaconda|jupyter|conda|r studio|rstudio|matlab|java|jdk|eclipse|netbeans|qt creator|arduino|keil|stm32|esp-idf|platformio|wireshark|fiddler|charles|burp|ida\\b|x64dbg|ollama|lm studio|claude code|codex|hbuilder|微信开发者工具|devtools|unity\\b|godot|cmake|msys|cygwin|mingw|virtualbox|vmware|hyper-v manager"), QRegularExpression::CaseInsensitiveOption)},
        {"net", QRegularExpression(QStringLiteral("chrome|edge|firefox|opera|brave|vivaldi|safari|360浏览器|360se|360chrome|qq浏览器|qqbrowser|搜狗浏览器|uc浏览器|夸克浏览器|arc\\b|浏览器|browser|clash|v2ray|shadowsocks|ssr\\b|trojan|nekoray|hiddify|sing-box|mihomo|verge|stash|surge|proxifier|wireguard|openvpn|vpn|加速器|迅雷|thunder|idm|internet download|motrix|qbittorrent|bitcomet|utorrent|aria2|filezilla|ftp|远程|rustdesk|parsec"), QRegularExpression::CaseInsensitiveOption)},
        {"tools", QRegularExpression(QStringLiteral("7-?zip|winrar|rar\\b|bandizip|360压缩|好压|haozip|everything|listary|wox|powertoys|snipaste|pixpin|sharex|faststone|picpick|ditto|quicker|autohotkey|utools|火绒|huorong|360安全|360杀毒|腾讯电脑管家|电脑管家|金山毒霸|卡巴斯基|kaspersky|avast|eset|malwarebytes|ccleaner|dism|geek|revo|iobit|驱动|driver|nvidia|geforce|amd software|radeon|intel|logitech|logi|razer|雷蛇|罗技|corsair|steelseries|msi\\b|微星|armoury|奥创|lenovo|联想|vantage|legion|华硕|asus|dell|戴尔|hp\\b|惠普|huawei|华为|honor|荣耀|xiaomi|小米|鲁大师|cpu-?z|gpu-?z|hwinfo|aida|crystaldisk|diskgenius|分区|傲梅|aomei|easeus|易我|rufus|ventoy|ultraiso|微pe|wepe|备份|ghost|timer|闹钟|截图|screenshot|clipboard|剪贴板|link duo|clip ?sync|translucenttb|startallback|explorerpatcher|rainmeter|wallpaper engine|lively|trafficmonitor|f\\.lux|twinkle tray|monitorian|sharpkeys|keyboard|鼠标|mouse|bluetooth|蓝牙|打印|printer|扫描|scanner|macglass|wps 图片|honeyview|imageglass|看图|2345"), QRegularExpression::CaseInsensitiveOption)},
    };
    for (const auto& rule : kKnown) {
        if (rule.re.match(hay).hasMatch()) {
            return QString::fromLatin1(rule.cat);
        }
    }
    return {};
}

struct ClassifyResult {
    QString kind;
    QString category;
};

ClassifyResult classifyApp(const RawApp& item)
{
    static const QRegularExpression kHiddenName(QStringLiteral(
        "uninstall|卸载|readme|read me|release notes|changelog|更新日志|documentation|\\bdocs?\\b|"
        "帮助|\\bhelp\\b|manual|手册|使用说明|说明书|license|许可|eula|website|官网|官方网站|home ?page|"
        "web site|\\bsample|示例|\\bfaq\\b|feedback|反馈|safe mode|安全模式|debuggable package|application verifier|"
        "native tools|cross tools|command prompt for|developer command prompt|developer powershell|tools for (desktop|uwp)|"
        "module docs|\\brepair\\b|修复工具|环境修复|诊断工具|crash ?report|bug ?report|更新程序|\\bupdater\\b|"
        "what's new|install additional tools|安装其他工具|新功能|入门|getting started|tutorial|教程|register|注册|activation|激活|migration|迁移助手|"
        "\\(safe|reset settings|重置|online|在线文档|support center|技术支持"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kDocExt(QStringLiteral("\\.(chm|pdf|html?|txt|url|md|rtf|docx?|xps|hlp|ini|log|xml|json)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHiddenAumid(QStringLiteral(
        "(BrokerPlugin|ShellExperienceHost|StartMenuExperienceHost|ContentDeliveryManager|SecureAssessmentBrowser|CloudExperienceHost|"
        "ParentalControls|Win32WebViewHost|AsyncTextService|CredDialogHost|LockApp|PeopleExperienceHost|PinningConfirmationDialog|"
        "OOBENetwork|NarratorQuickStart|XboxGameCallableUI|CapturePicker|AccountsControl|BioEnrollment|ECApp|Apprep|AssignedAccessLockApp|"
        "CallingShellApp|FileExplorer\\.App|MicrosoftEdgeDevToolsClient|PrintDialog|WebExperience|Client\\.CBS|Client\\.Core|SpeechRuntime|"
        "MixedReality|GetHelp|Getstarted|WindowsFeedbackHub|Microsoft\\.Windows\\.DevHome|DesktopAppInstaller|WindowsAppRuntime|"
        "VCLibs|NET\\.Native|UI\\.Xaml|Services\\.Store|Microsoft\\.Advertising)"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kGuidName(QStringLiteral("^\\{?[0-9a-f-]{20,}\\}?$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kShellAppRe(QStringLiteral("shell:appsfolder\\\\([^\\s\"]+)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDevShellExe(QStringLiteral("^(cmd|powershell|pwsh)\\.exe$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDevShellArgs(QStringLiteral("vsdevcmd|vcvars|launch-vsdevshell|enter-vsdevshell|devshell"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSdkFolder(QStringLiteral("(^|\\\\)(windows kits|microsoft sdks|windows sdk|debugging tools)(\\\\|$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSdkTarget(QStringLiteral("\\\\(windows kits|microsoft sdks)\\\\"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kVsToolsFolder(QStringLiteral("visual studio[^\\\\]*\\\\visual studio tools"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kJunkExe(QStringLiteral("^(unins\\d*|uninstall|setup|install|update|updater|crashreporter|bugreport|repair)\\.exe$"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kSystemApps(QStringLiteral(
        "^(回收站|recycle bin|计算器|calculator|设置|settings|照片|photos|相机|camera|时钟|clock|闹钟和时钟|alarms|天气|weather|"
        "地图|maps|日历|calendar|邮件|mail|画图|paint|记事本|notepad|截图工具|snipping tool|截图和草图|任务管理器|task manager|"
        "文件资源管理器|file explorer|此电脑|命令提示符|command prompt|运行|run|microsoft store|应用商店|windows 终端|terminal|"
        "录音机|sound recorder|voice recorder|便笺|sticky notes|microsoft to do|to do|提示|tips|获取帮助|电影和电视|movies & tv|"
        "媒体播放器|media player|xbox|手机连接|phone link|你的手机|your phone|copilot|小组件|widgets|剪贴板|cortana|onedrive|outlook|"
        "microsoft edge|edge|开发人员主页|dev home|clipchamp|microsoft teams|teams|windows 安全中心|windows security|快速助手|quick assist|"
        "讲述人|narrator|放大镜|magnifier|画图 3d|paint 3d|3d 查看器|3d viewer|混合现实门户|game bar|游戏栏|windows 备份|windows backup|"
        "windows tools|windows 工具|控制面板|control panel)$"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kSysKnownPromote(QStringLiteral("edge|outlook|teams|onedrive|clipchamp|terminal|终端|xbox|copilot|to do"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kUtilityFolder(QStringLiteral(
        "^(administrative tools|windows tools|windows administrative tools|windows 工具|管理工具|windows 管理工具|accessibility|辅助功能|"
        "windows 轻松使用|ease of access|system tools|系统工具|windows powershell|accessories\\\\system tools|附件\\\\系统工具|"
        "windows accessories\\\\accessibility)(\\\\|$)"), QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kUtilityName(QStringLiteral(
        "computer management|计算机管理|event viewer|事件查看器|disk cleanup|磁盘清理|dfrgui|defragment|碎片整理|services|^服务$|"
        "component services|组件服务|performance monitor|性能监视器|resource monitor|资源监视器|system information|系统信息|"
        "system configuration|系统配置|registry editor|注册表编辑器|task scheduler|任务计划程序|iscsi|odbc|print management|打印管理|"
        "recoverydrive|recovery drive|恢复驱动器|memory diagnostic|内存诊断|steps recorder|步骤记录器|character map|字符映射表|"
        "local security policy|本地安全策略|firewall with advanced|高级安全|windows media player legacy|windows media player 旧版|"
        "powershell ise|windows powershell|magnifier|放大镜|narrator|讲述人|on-screen keyboard|屏幕键盘|speech recognition|语音识别|"
        "math input|数学输入|xps viewer|fax and scan|传真和扫描|remote desktop connection|远程桌面连接|quick assist|快速助手|"
        "windows fax|wordpad|写字板|internet explorer|system restore|系统还原|hyper-v|windows backup|备份|control panel|控制面板|"
        "dxdiag|msinfo|msconfig|windows memory|disk management|磁盘管理|device manager|设备管理器|windows security|windows 安全|windows defender"),
        QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression kUserArgs(QStringLiteral("[a-z]:\\\\(?!windows\\\\)[^\"]*\\.(bat|cmd|ps1|exe|js|py)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWinTarget(QStringLiteral("^[a-z]:\\\\(windows|program files( \\(x86\\))?\\\\windows [^\\\\]+)\\\\"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSysStoreAumid(QStringLiteral("^(Microsoft\\.|MicrosoftWindows\\.|windows\\.|MicrosoftCorporationII\\.|Clipchamp\\.)"), QRegularExpression::CaseInsensitiveOption);

    const QString name = item.name.trimmed();
    const QString target = item.target;
    const QString args = item.args;
    const QString folder = item.folder;

    QString shellApp;
    if (baseNameOf(target).compare(QLatin1String("explorer.exe"), Qt::CaseInsensitive) == 0) {
        const auto m = kShellAppRe.match(args);
        if (m.hasMatch()) shellApp = m.captured(1);
    }
    const QString aumid = !item.aumid.isEmpty() ? item.aumid : shellApp;
    const QString exe = shellApp.isEmpty() ? baseNameOf(target).toLower() : QString();
    const QString hay = name + QLatin1Char(' ') + exe + QLatin1Char(' ') + aumid;

    if (name.isEmpty() || kGuidName.match(name).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (kHiddenName.match(name).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (!target.isEmpty() && kDocExt.match(target).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (kDevShellExe.match(exe).hasMatch() && kDevShellArgs.match(args).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (kSdkFolder.match(folder).hasMatch() || kSdkTarget.match(target).hasMatch() || kVsToolsFolder.match(folder).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (!aumid.isEmpty() && kHiddenAumid.match(aumid).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};
    if (kJunkExe.match(exe).hasMatch()) return {QStringLiteral("hidden"), QStringLiteral("other")};

    if (kSystemApps.match(name).hasMatch()) {
        const QString known = matchKnownCategory(hay);
        if (!known.isEmpty() && kSysKnownPromote.match(name).hasMatch()) {
            return {QStringLiteral("system"), known};
        }
        return {QStringLiteral("system"), QStringLiteral("system")};
    }

    const bool userArgs = kUserArgs.match(args).hasMatch();
    const bool isWinTarget = shellApp.isEmpty() && !userArgs && kWinTarget.match(target).hasMatch();
    if (kUtilityFolder.match(folder).hasMatch()
        || target.endsWith(QLatin1String(".msc"), Qt::CaseInsensitive)
        || exe == QLatin1String("mmc.exe")
        || (kUtilityName.match(name).hasMatch() && (isWinTarget || target.isEmpty() || !aumid.isEmpty()))) {
        return {QStringLiteral("utility"), QStringLiteral("system")};
    }

    const QString known = matchKnownCategory(hay);
    const bool isSystemStore = !aumid.isEmpty() && kSysStoreAumid.match(aumid).hasMatch();
    if (!known.isEmpty()) {
        return {(isWinTarget || isSystemStore) ? QStringLiteral("system") : QStringLiteral("app"), known};
    }

    if (isWinTarget) return {QStringLiteral("utility"), QStringLiteral("system")};
    if (isSystemStore) return {QStringLiteral("system"), QStringLiteral("system")};
    return {QStringLiteral("app"), QStringLiteral("other")};
}

QString groupOfApp(const CatalogApp& entry, const RawApp& raw)
{
    if (entry.kind == QLatin1String("hidden")) {
        return {};
    }
    static const QRegularExpression kDevFolder(QStringLiteral(
        "^(python|anaconda|miniconda|miniforge|git\\b|node\\.?js|nodejs|java\\b|jdk|oracle jdk|eclipse adoptium|temurin|mysql|mariadb|postgresql|mongodb|redis|msys2|cygwin|mingw|ruby|perl|strawberry perl|go programming|golang|rust|cmake|llvm|r\\b|r for windows|wsl|windows subsystem|android sdk|qt\\b|php|xampp|wampserver|phpstudy|nvm)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDevName(QStringLiteral(
        "^(idle\\b|python\\s*\\d|python$|python \\(|pip\\b|jupyter|anaconda (prompt|powershell|navigator)|spyder|git (bash|cmd|gui)|git$|node\\.?js|npm\\b|nvm\\b|ubuntu|debian|kali linux|opensuse|oracle linux|alma linux|fedora|arch\\b|wsl\\b|mysql .*(command line|shell|client|installer|notifier)|mysql shell|mysql workbench|mariadb|psql|sql shell|pgadmin|stack builder|redis|mongo(db)? ?(shell|compass)?|mongosh|powershell 7|pwsh|msys2|mingw|ucrt64|clang64|clangarm64|cygwin|cmake|jshell|java\\b|jconsole|javaw|ruby|irb\\b|perl\\b|go\\b|rustup|cargo\\b|r \\d|rgui|rterm|php\\b|xampp|phpstudy)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHwName(QStringLiteral(
        "(nvidia|geforce|realtek|intel.*(graphics|command center|optane|rapid storage|arc control|driver|unison|connectivity)|intel®|amd (software|radeon|ryzen)|radeon|dolby|\\bdts\\b|waves maxxaudio|synaptics|elan smart|thunderbolt|驱动|driver|音频控制台|audio console|hd audio|smart sound|killer (control|intelligence)|armoury|奥创|myasus|glidex|lenovo (vantage|now|pc manager)|联想(电脑管家|应用商店)|legion|dell (update|command|supportassist|power manager|digital delivery|optimizer)|alienware|hp (support|smart|command|pc hardware|audio)|omen gaming hub|huawei pc manager|华为电脑管家|荣耀电脑管家|小米电脑管家|msi center|dragon center|gigabyte|aorus|asrock|g hub|lghub|razer synapse|corsair icue|steelseries gg|雷蛇|罗技|ghub|显卡|声卡|网卡|触控板|touchpad|fingerprint|指纹)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAiApp(QStringLiteral(
        "(claude|chatgpt|openai|\\bcodex\\b|workbuddy|codebuddy|cursor|windsurf|\\btrae\\b|\\bkiro\\b|antigravity|豆包(?!输入法)|doubao(?!ime)|\\bkimi\\b|月之暗面|元宝|通义|\\bqwen|千问|文心|deepseek|智谱|chatglm|清言|秘塔|天工 ?ai|星火|copilot|gemini|perplexity|ollama|lm ?studio|cherry ?studio|chatbox|gpt4all|anythingllm|comfyui|stable ?diffusion|即梦|可灵|海螺 ?ai|minimax|\\bcoze\\b|扣子|\\bdify\\b|lobechat|nextchat|ai ?助手)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAiFolder(QStringLiteral("(人工智能|\\bai\\b|aigc|大模型)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDevApp(QStringLiteral(
        "(visual studio|vs ?code|\\bcode\\b|cursor|windsurf|antigravity|trae|kiro|zed\\b|sublime|notepad\\+\\+|atom\\b|arduino|platformio|android studio|intellij|pycharm|webstorm|phpstorm|goland|clion|rider|datagrip|rustrover|jetbrains|eclipse|netbeans|xcode|unity hub|godot|unreal|postman|insomnia|apifox|docker|podman|winscp|putty|xshell|xftp|mobaxterm|termius|tabby|filezilla|navicat|dbeaver|heidisql|github desktop|sourcetree|gitkraken|fork\\b|tortoise(git|svn)|windows terminal|windows software development kit|\\bsdk\\b|hbuilder|微信开发者工具|开发者工具)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHwExtra(QStringLiteral("(controller$|control center|切屏|显示器|monitor (control|switch)|insta360|webcam|摄像头|打印机|printer|scanner|扫描仪|蓝牙|bluetooth|键盘|鼠标|耳机|固件|firmware|bios)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHelper(QStringLiteral("(卸载|uninstall|配置工具|设置工具|修复工具|repair|updater|update tool|更新程序|升级程序|crash|reporter|external$|插件管理|readme|帮助文档|使用手册|manual|license|诊断工具|日志|helper$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kUninstExe(QStringLiteral("\\\\(uninst|unins\\d*|uninstall)[^\\\\]*\\.exe$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kImeRe(QStringLiteral("输入法|ime\\b"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWinDev(QStringLiteral("software development kit|powershell ise"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWinAccess(QStringLiteral("(narrator|讲述人|magnif|放大镜|on-screen keyboard|屏幕键盘|voice ?access|语音访问|live ?captions|实时辅助字幕|character map|字符映射|steps recorder|步骤记录器|辅助功能|accessibility|ease of access)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWinMsApps(QStringLiteral("(edge|store|商店|outlook|onedrive|to ?do|clipchamp|copilot|资讯|news|power automate|xbox|game ?bar|solitaire|teams|\\bword\\b|excel|powerpoint|onenote|skype|bing|地图|\\bmaps\\b|photos|照片|电影和电视|movies|groove|手机连接|phone link|快速助手|quick assist|获取帮助|get help|提示|tips|family|家庭|dev home|开发人员主页)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWinAccessory(QStringLiteral("(记事本|notepad|画图|paint|计算器|calculator|截图|snipping|录音机|sound recorder|voice recorder|便笺|sticky|媒体播放器|media player|时钟|clock|闹钟|相机|camera|天气|weather|remote desktop|远程桌面|此电脑|this pc|回收站|recycle|file explorer|文件资源管理器|设置|settings|写字板|wordpad|日历|calendar|邮件|mail|人脉|people|照片)"), QRegularExpression::CaseInsensitiveOption);

    const QString& name = entry.name;
    const QString top = raw.folder.section(QLatin1Char('\\'), 0, 0);
    const QString& target = raw.target;

    if (entry.kind == QLatin1String("app") && (kHelper.match(name).hasMatch() || kUninstExe.match(target).hasMatch())) {
        return QStringLiteral("other");
    }
    if (kHwName.match(name).hasMatch() || kHwName.match(top).hasMatch() || kHwExtra.match(name).hasMatch()
        || (!raw.aumid.isEmpty() && kHwName.match(raw.aumid).hasMatch())) {
        return QStringLiteral("hw");
    }
    if (entry.kind == QLatin1String("app")) {
        if (raw.source == QLatin1String("steam") || target.startsWith(QLatin1String("steam://"), Qt::CaseInsensitive)
            || target.contains(QLatin1String("\\steamapps\\common\\"), Qt::CaseInsensitive)) {
            return QStringLiteral("steam");
        }
        if (kAiApp.match(name).hasMatch() || (!top.isEmpty() && kAiFolder.match(top).hasMatch() && !kImeRe.match(name).hasMatch())) {
            return QStringLiteral("ai");
        }
        if (kDevName.match(name).hasMatch() || kDevApp.match(name).hasMatch()
            || entry.category == QLatin1String("dev") || (!top.isEmpty() && kDevFolder.match(top).hasMatch())) {
            return QStringLiteral("dev");
        }
        return {};
    }

    if (kWinDev.match(name).hasMatch()) return QStringLiteral("dev");
    if (kWinAccess.match(name).hasMatch()) return QStringLiteral("access");
    if (kWinMsApps.match(name).hasMatch()) return QStringLiteral("msapps");
    if (kWinAccessory.match(name).hasMatch()) return QStringLiteral("accessory");
    return QStringLiteral("systool");
}

QString localizeWinName(const CatalogApp& entry)
{
    if (entry.kind != QLatin1String("system") && entry.kind != QLatin1String("utility")) {
        return entry.name;
    }
    static const QHash<QString, QString> kWinZh = {
        {QStringLiteral("control panel"), QStringLiteral("控制面板")},
        {QStringLiteral("task manager"), QStringLiteral("任务管理器")},
        {QStringLiteral("command prompt"), QStringLiteral("命令提示符")},
        {QStringLiteral("run"), QStringLiteral("运行")},
        {QStringLiteral("registry editor"), QStringLiteral("注册表编辑器")},
        {QStringLiteral("event viewer"), QStringLiteral("事件查看器")},
        {QStringLiteral("file explorer"), QStringLiteral("文件资源管理器")},
        {QStringLiteral("remote desktop connection"), QStringLiteral("远程桌面连接")},
        {QStringLiteral("narrator"), QStringLiteral("讲述人")},
        {QStringLiteral("magnify"), QStringLiteral("放大镜")},
        {QStringLiteral("on-screen keyboard"), QStringLiteral("屏幕键盘")},
        {QStringLiteral("character map"), QStringLiteral("字符映射表")},
        {QStringLiteral("steps recorder"), QStringLiteral("步骤记录器")},
        {QStringLiteral("disk cleanup"), QStringLiteral("磁盘清理")},
        {QStringLiteral("services"), QStringLiteral("服务")},
        {QStringLiteral("system configuration"), QStringLiteral("系统配置")},
        {QStringLiteral("system information"), QStringLiteral("系统信息")},
        {QStringLiteral("task scheduler"), QStringLiteral("任务计划程序")},
        {QStringLiteral("performance monitor"), QStringLiteral("性能监视器")},
        {QStringLiteral("resource monitor"), QStringLiteral("资源监视器")},
        {QStringLiteral("computer management"), QStringLiteral("计算机管理")},
        {QStringLiteral("dfrgui"), QStringLiteral("碎片整理和优化驱动器")},
        {QStringLiteral("memory diagnostics tool"), QStringLiteral("Windows 内存诊断")},
        {QStringLiteral("print management"), QStringLiteral("打印管理")},
        {QStringLiteral("recoverydrive"), QStringLiteral("恢复驱动器")},
        {QStringLiteral("windows defender firewall with advanced security"), QStringLiteral("高级安全 Windows Defender 防火墙")},
        {QStringLiteral("component services"), QStringLiteral("组件服务")},
        {QStringLiteral("administrative tools"), QStringLiteral("Windows 工具")},
        {QStringLiteral("iscsi initiator"), QStringLiteral("iSCSI 发起程序")},
        {QStringLiteral("odbc data sources (32-bit)"), QStringLiteral("ODBC 数据源 (32 位)")},
        {QStringLiteral("odbc data sources (64-bit)"), QStringLiteral("ODBC 数据源 (64 位)")},
        {QStringLiteral("security configuration management"), QStringLiteral("安全配置管理")},
        {QStringLiteral("livecaptions"), QStringLiteral("实时辅助字幕")},
        {QStringLiteral("voiceaccess"), QStringLiteral("语音访问")},
        {QStringLiteral("windows media player legacy"), QStringLiteral("Windows Media Player（旧版）")},
        {QStringLiteral("solitaire & casual games"), QStringLiteral("纸牌和休闲游戏")},
        {QStringLiteral("game bar"), QStringLiteral("游戏栏")},
        {QStringLiteral("microsoft store"), QStringLiteral("Microsoft Store")},
        {QStringLiteral("windows powershell"), QStringLiteral("Windows PowerShell")},
    };
    const auto it = kWinZh.constFind(entry.name.toLower());
    return it != kWinZh.constEnd() ? *it : entry.name;
}

QString cleanRegName(QString n)
{
    static const QRegularExpression kArchParen(QStringLiteral("\\s*[\\(（]\\s*(x64|x86|64[- ]?bit|32[- ]?bit|64 位|32 位|amd64|arm64)\\s*[\\)）]"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kVerParen(QStringLiteral("\\s*[\\(（]\\s*v?\\d+(\\.\\d+){1,4}\\s*[\\)）]"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kVerTail(QStringLiteral("\\s+v?\\d+(\\.\\d+){1,4}([\\s-].*)?$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kArchTail(QStringLiteral("\\s+(x64|x86|64-bit|32-bit)$"), QRegularExpression::CaseInsensitiveOption);
    n.remove(kArchParen);
    n.remove(kVerParen);
    n.remove(kVerTail);
    n.remove(kArchTail);
    return n.trimmed();
}

void foldSubEntries(QVector<CatalogApp>& list, QHash<QString, QString>& realCache)
{
    static const QRegularExpression kAppArgs(QStringLiteral("(--app-id|--app=|-applaunch|--profile-directory|steam://|--launch-app|shell:appsfolder)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kNormStrip(QStringLiteral("[\\s·・_\\-（）()]"));
    auto norm = [](const QString& s) { return s.toLower().remove(kNormStrip); };

    QHash<QString, QVector<int>> byExe;
    for (int i = 0; i < list.size(); ++i) {
        if (list[i].kind == QLatin1String("app") && list[i].target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
            const QString k = realPathCached(list[i].target, realCache).toLower();
            byExe[k].push_back(i);
        }
    }
    for (const auto& group : byExe) {
        if (group.size() < 2) continue;
        int mainIdx = -1;
        for (int idx : group) {
            if (list[idx].args.isEmpty()) { mainIdx = idx; break; }
        }
        if (mainIdx < 0) {
            for (int idx : group) {
                if (!list[idx].product.isEmpty() && norm(list[idx].name).contains(norm(list[idx].product))) {
                    mainIdx = idx;
                    break;
                }
            }
        }
        if (mainIdx < 0) mainIdx = group.first();
        for (int idx : group) {
            if (idx != mainIdx && !list[idx].args.isEmpty() && !kAppArgs.match(list[idx].args).hasMatch()) {
                list[idx].kind = QStringLiteral("hidden");
            }
        }
    }

    QHash<QString, QVector<int>> byDir;
    for (int i = 0; i < list.size(); ++i) {
        if (list[i].kind == QLatin1String("app") && !list[i].product.isEmpty()
            && list[i].target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
            const QString d = dirNameOf(realPathCached(list[i].target, realCache)).toLower();
            if (!d.isEmpty()) byDir[d].push_back(i);
        }
    }
    for (const auto& group : byDir) {
        if (group.size() < 2) continue;
        auto isMain = [&](int idx) {
            const QString np = norm(list[idx].product);
            const QString nn = norm(list[idx].name);
            return np.size() >= 2 && (nn.contains(np) || np.contains(nn));
        };
        int mainIdx = -1;
        for (int idx : group) {
            if (isMain(idx)) { mainIdx = idx; break; }
        }
        if (mainIdx < 0) continue;
        const QString mainProd = norm(list[mainIdx].product);
        for (int idx : group) {
            if (idx != mainIdx && !isMain(idx) && norm(list[idx].product) == mainProd) {
                list[idx].kind = QStringLiteral("hidden");
            }
        }
    }
}

} // namespace

AppCatalog::AppCatalog(QString userDataDir, QObject* parent)
    : QObject(parent)
    , m_userDataDir(std::move(userDataDir))
{
    loadCache();
}

QString AppCatalog::cacheFilePath() const
{
    if (m_userDataDir.isEmpty()) return {};
    return QDir(m_userDataDir).filePath(QStringLiteral("workspace/app-catalog-cache.json"));
}

bool AppCatalog::catalogEquals(const QVector<CatalogApp>& a, const QVector<CatalogApp>& b)
{
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (x.id != y.id || x.name != y.name || x.path != y.path || x.target != y.target
            || x.kind != y.kind || x.category != y.category || x.group != y.group
            || x.iconPath != y.iconPath || x.iconFrom != y.iconFrom) {
            return false;
        }
    }
    return true;
}

void AppCatalog::loadCache()
{
    const QString path = cacheFilePath();
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
    const QByteArray raw = f.readAll();
    f.close();

    try {
        const auto doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (!doc.is_object() || !doc.contains("apps") || !doc["apps"].is_array()) return;
        QVector<CatalogApp> loaded;
        loaded.reserve(static_cast<int>(doc["apps"].size()));
        for (const auto& it : doc["apps"]) {
            if (!it.is_object()) continue;
            CatalogApp a;
            a.id = QString::fromStdString(it.value("id", std::string()));
            a.name = QString::fromStdString(it.value("name", std::string()));
            a.path = QString::fromStdString(it.value("path", std::string()));
            a.target = QString::fromStdString(it.value("target", std::string()));
            a.args = QString::fromStdString(it.value("args", std::string()));
            a.folder = QString::fromStdString(it.value("folder", std::string()));
            a.source = QString::fromStdString(it.value("source", std::string()));
            a.aumid = QString::fromStdString(it.value("aumid", std::string()));
            a.kind = QString::fromStdString(it.value("kind", std::string("app")));
            a.category = QString::fromStdString(it.value("category", std::string("other")));
            a.group = QString::fromStdString(it.value("group", std::string()));
            a.iconPath = QString::fromStdString(it.value("iconPath", std::string()));
            a.iconFrom = QString::fromStdString(it.value("iconFrom", std::string()));
            a.product = QString::fromStdString(it.value("product", std::string()));
            if (!a.name.isEmpty()) {
                loaded.push_back(std::move(a));
            }
        }
        if (!loaded.isEmpty()) {
            m_apps = std::move(loaded);
        }
    } catch (...) {
    }
}

void AppCatalog::saveCache() const
{
    const QString path = cacheFilePath();
    if (path.isEmpty()) return;
    QDir().mkpath(QFileInfo(path).absolutePath());

    nlohmann::json arr = nlohmann::json::array();
    for (const auto& a : m_apps) {
        nlohmann::json o = {
            {"id", a.id.toStdString()},
            {"name", a.name.toStdString()},
            {"path", a.path.toStdString()},
            {"target", a.target.toStdString()},
            {"kind", a.kind.toStdString()},
            {"category", a.category.toStdString()},
        };
        if (!a.args.isEmpty()) o["args"] = a.args.toStdString();
        if (!a.folder.isEmpty()) o["folder"] = a.folder.toStdString();
        if (!a.source.isEmpty()) o["source"] = a.source.toStdString();
        if (!a.aumid.isEmpty()) o["aumid"] = a.aumid.toStdString();
        if (!a.group.isEmpty()) o["group"] = a.group.toStdString();
        if (!a.iconPath.isEmpty()) o["iconPath"] = a.iconPath.toStdString();
        if (!a.iconFrom.isEmpty()) o["iconFrom"] = a.iconFrom.toStdString();
        if (!a.product.isEmpty()) o["product"] = a.product.toStdString();
        arr.push_back(std::move(o));
    }
    nlohmann::json doc = {
        {"version", 1},
        {"apps", std::move(arr)},
    };
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    const std::string dumped = doc.dump();
    out.write(dumped.data(), static_cast<qint64>(dumped.size()));
    out.commit();
}

void AppCatalog::refreshAsync(qint64 minIntervalMs)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (minIntervalMs > 0 && m_lastScanMs > 0 && (now - m_lastScanMs) < minIntervalMs && !m_apps.isEmpty()) {
        return;
    }
    if (m_scanning.exchange(true)) {
        return;
    }
    // 已有缓存时后台静默更新，不显示“正在读取应用…”
    if (m_apps.isEmpty()) {
        m_loading = true;
        emit loadingChanged();
    }

    QThreadPool::globalInstance()->start([this]() {
        QVector<CatalogApp> result = scanAndBuild();
        QMetaObject::invokeMethod(this, [this, res = std::move(result)]() mutable {
            const bool changed = !catalogEquals(m_apps, res);
            m_lastScanMs = QDateTime::currentMSecsSinceEpoch();
            const bool wasLoading = m_loading;
            m_loading = false;
            m_scanning.store(false);
            if (wasLoading) {
                emit loadingChanged();
            }
            if (changed) {
                m_apps = std::move(res);
                saveCache();
                emit catalogChanged();
            }
        }, Qt::QueuedConnection);
    });
}

QVector<CatalogApp> AppCatalog::scanAndBuild()
{
    MG_PERF_SCOPE_EX("catalog.scanAndBuild", 200.0, QString());
    QVector<RawApp> rawList;
#ifdef _WIN32
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(hr);
    scanStartMenu(rawList);
    scanStoreApps(rawList);
    scanUrlShortcuts(rawList);
    scanDesktopShortcuts(rawList);
    scanSteamApps(rawList);
    scanRegistryUninstall(rawList);
    if (needUninit) {
        CoUninitialize();
    }
#endif

    static const QRegularExpression kExtraJunk(QStringLiteral(
        "(software development kit|runtime|redistributable|运行库|运行时|驱动|driver|\\bsdk\\b|framework|webview|physx|directx|"
        "visual c\\+\\+|vc\\+\\+|anti-?cheat|反作弊|组件|component|plug-?in|插件|tools for|support assist|installer$|安装程序|安装器|"
        "更新程序|update|hotfix|补丁|bootstrapper|prerequisite|编译器|build tools|生成工具|corefonts|fonts?$|openssh|"
        "microsoft edge webview|windows app runtime)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kInstallerPath(QStringLiteral(
        "\\\\(package cache|installer|downloaded installations)\\\\|(setup|install|installer|bootstrapper)[^\\\\]*\\.exe$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kLaunchSub(QStringLiteral("^(\\w*launcher|bin(32|64)?|x(64|86)|app|current|client|program)$"), QRegularExpression::CaseInsensitiveOption);

    QHash<QString, QString> realCache;
    auto dirOf = [&](const QString& t) -> QString {
        return dirNameOf(realPathCached(t, realCache)).toLower();
    };
    auto shallow = [](const QString& d) -> bool {
        return d.split(QLatin1Char('\\'), Qt::SkipEmptyParts).size() < 3;
    };

    QSet<QString> knownDirs;
    auto addKnown = [&](const QString& t) {
        const QString d = dirOf(t);
        if (d.isEmpty()) return;
        knownDirs.insert(d);
        const QString up = dirNameOf(d);
        if (kLaunchSub.match(baseNameOf(d)).hasMatch() && !shallow(up)) {
            knownDirs.insert(up);
        }
    };
    auto coveredDir = [&](const QString& d) -> bool {
        if (d.isEmpty() || shallow(d)) return false;
        for (const QString& k : knownDirs) {
            if (k == d || d.startsWith(k + QLatin1Char('\\')) || k.startsWith(d + QLatin1Char('\\'))) {
                return true;
            }
        }
        return false;
    };

    QVector<CatalogApp> out;
    QHash<QString, int> byName;
    QHash<QString, int> byTarget;

    for (RawApp item : rawList) {
        const bool extra = (item.source == QLatin1String("registry") || item.source == QLatin1String("desktop"));
        if (extra) {
            if (item.source == QLatin1String("registry")) {
                item.name = cleanRegName(item.name);
            }
            if (kExtraJunk.match(item.name).hasMatch()) continue;
            if (kInstallerPath.match(item.target).hasMatch()) continue;
            if (item.target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) && coveredDir(dirOf(item.target))) continue;
        }

        const ClassifyResult c = classifyApp(item);
        const QString name = item.name.trimmed();
        CatalogApp entry;
        entry.id = !item.aumid.isEmpty()
            ? (QStringLiteral("store:") + item.aumid)
            : (QStringLiteral("lnk:") + item.path.toLower());
        entry.name = name;
        entry.path = item.path;
        entry.target = item.target;
        entry.args = item.args;
        entry.folder = item.folder;
        entry.source = item.source.isEmpty() ? QStringLiteral("startmenu") : item.source;
        entry.aumid = item.aumid;
        entry.kind = c.kind;
        entry.category = c.category.isEmpty() ? QStringLiteral("other") : c.category;
        if (item.source == QLatin1String("steam") && entry.kind == QLatin1String("app") && entry.category == QLatin1String("other")) {
            entry.category = QStringLiteral("game");
        }
        entry.iconPath = item.icon;
        entry.iconFrom = item.iconFrom;
        entry.product = item.product;

        if (!extra && entry.kind != QLatin1String("hidden") && entry.target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
            addKnown(entry.target);
        }
        entry.group = groupOfApp(entry, item);
        entry.name = localizeWinName(entry);

        const QString nk = entry.name.toLower();
        const auto prevIt = byName.constFind(nk);
        if (prevIt != byName.constEnd()) {
            const int prevIdx = *prevIt;
            if (out[prevIdx].kind == QLatin1String("hidden") && entry.kind != QLatin1String("hidden")) {
                out[prevIdx] = entry;
                if (!entry.target.isEmpty()) {
                    const QString tkUp = realPathCached(entry.target, realCache).toLower() + QLatin1Char('|') + entry.args.toLower();
                    byTarget.insert(tkUp, prevIdx);
                }
            }
            continue;
        }

        const QString tk = !entry.target.isEmpty()
            ? (realPathCached(entry.target, realCache).toLower() + QLatin1Char('|') + entry.args.toLower())
            : QString();
        if (!tk.isEmpty() && byTarget.contains(tk) && entry.kind != QLatin1String("hidden")) {
            continue;
        }

        const int newIdx = out.size();
        if (!tk.isEmpty()) byTarget.insert(tk, newIdx);
        byName.insert(nk, newIdx);
        out.push_back(std::move(entry));
    }

    foldSubEntries(out, realCache);

    // 过滤 hidden，按 kind + zh-CN 排序
    QVector<CatalogApp> visible;
    visible.reserve(out.size());
    for (CatalogApp& e : out) {
        if (e.kind != QLatin1String("hidden")) {
            visible.push_back(std::move(e));
        }
    }

    QCollator collator(QLocale(QLocale::Chinese, QLocale::China));
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    auto kindRank = [](const QString& k) {
        if (k == QLatin1String("app")) return 0;
        if (k == QLatin1String("system")) return 1;
        if (k == QLatin1String("utility")) return 2;
        return 3;
    };
    std::sort(visible.begin(), visible.end(), [&](const CatalogApp& a, const CatalogApp& b) {
        const int rk = kindRank(a.kind) - kindRank(b.kind);
        if (rk != 0) return rk < 0;
        return collator.compare(a.name, b.name) < 0;
    });

    // 一组只有一个的就别收了（文件夹里孤零零一个反而难找）
    QHash<QString, int> grpCount;
    for (const auto& e : visible) {
        if (!e.group.isEmpty()) {
            grpCount[e.group] += 1;
        }
    }
    for (auto& e : visible) {
        if (!e.group.isEmpty() && grpCount.value(e.group) < 2) {
            e.group.clear();
        }
    }

    return visible;
}

} // namespace macglass
