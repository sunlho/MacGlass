#include "modules/launchpad/LaunchpadController.h"

#include <QBuffer>
#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#endif

#include "core/PerfMonitor.h"
#include "platform/AppIconProvider.h"
#include "platform/PinyinSearch.h"

namespace macglass {

namespace {

void launchTargetAsync(const QString& target, bool reveal = false)
{
    const QString trimmed = target.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    QThreadPool::globalInstance()->start([trimmed, reveal]() {
#ifdef _WIN32
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const bool needUninit = SUCCEEDED(hr);
        if (reveal) {
            const QString nativePath = QDir::toNativeSeparators(trimmed);
            const std::wstring params = QStringLiteral("/select,\"%1\"").arg(nativePath).toStdWString();
            ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            const bool isUri = trimmed.contains(QLatin1String("://"))
                || trimmed.startsWith(QLatin1String("shell:"), Qt::CaseInsensitive)
                || trimmed.startsWith(QLatin1String("ms-settings:"), Qt::CaseInsensitive);
            const std::wstring wTarget = isUri
                ? trimmed.toStdWString()
                : QDir::toNativeSeparators(trimmed).toStdWString();
            HINSTANCE res = ShellExecuteW(nullptr, L"open", wTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<intptr_t>(res) <= 32) {
                ShellExecuteW(nullptr, nullptr, wTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }
        if (needUninit) {
            CoUninitialize();
        }
#endif
    });
}

QByteArray encodePngBytes(const QImage& img)
{
    if (img.isNull()) return {};
    QByteArray bytes;
    QBuffer buf(&bytes);
    if (buf.open(QIODevice::WriteOnly)) {
        img.save(&buf, "PNG");
    }
    return bytes;
}

} // namespace

LaunchpadController::LaunchpadController(LaunchpadStore* store, SettingsStore* settings,
                                         WindowManager* windowManager, QObject* parent)
    : QObject(parent)
    , m_store(store)
    , m_settings(settings)
    , m_windowManager(windowManager)
{
    if (m_settings) {
        connect(m_settings, &SettingsStore::pinnedAppsChanged, this, &LaunchpadController::rebuildGrid);
    }
    loadFromStore();
    rebuildGrid();
}

int LaunchpadController::totalAppCount() const
{
    int n = 0;
    for (const auto& r : m_records) {
        if (!r.isFolder) ++n;
    }
    return n;
}

bool LaunchpadController::isSupportedAppPath(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("exe")
        || ext == QLatin1String("lnk")
        || ext == QLatin1String("url")
        || ext == QLatin1String("bat")
        || ext == QLatin1String("cmd");
}

bool LaunchpadController::isPathRevealable(const QString& path)
{
    if (path.size() < 3) return false;
    if (path.startsWith(QLatin1String("\\\\"))) return true;
    return path.at(0).isLetter() && path.at(1) == QLatin1Char(':')
        && (path.at(2) == QLatin1Char('\\') || path.at(2) == QLatin1Char('/'));
}

QString LaunchpadController::resolveShortcutTarget(const QString& lnkPath)
{
#ifdef _WIN32
    if (!lnkPath.endsWith(QLatin1String(".lnk"), Qt::CaseInsensitive)) {
        return {};
    }
    static constexpr CLSID kClsidShellLink = {
        0x00021401, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };
    static constexpr IID kIidShellLinkW = {
        0x000214F9, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };
    static constexpr IID kIidPersistFile = {
        0x0000010B, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
    };
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(hr);
    QString out;
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidShellLink, nullptr, CLSCTX_INPROC_SERVER, kIidShellLinkW,
                                   reinterpret_cast<void**>(&link))) && link) {
        IPersistFile* pf = nullptr;
        if (SUCCEEDED(link->QueryInterface(kIidPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
            const std::wstring wPath = QDir::toNativeSeparators(lnkPath).toStdWString();
            if (SUCCEEDED(pf->Load(wPath.c_str(), STGM_READ))) {
                wchar_t buf[MAX_PATH * 2] = {};
                WIN32_FIND_DATAW fd{};
                if (SUCCEEDED(link->GetPath(buf, static_cast<int>(std::size(buf)), &fd, SLGP_RAWPATH))) {
                    out = QString::fromWCharArray(buf).trimmed();
                }
            }
            pf->Release();
        }
        link->Release();
    }
    if (needUninit) {
        CoUninitialize();
    }
    return out;
#else
    Q_UNUSED(lnkPath);
    return {};
#endif
}

void LaunchpadController::loadFromStore()
{
    if (!m_store) return;
    m_records = m_store->loadAll();
}

void LaunchpadController::setSearchQuery(const QString& query)
{
    if (m_searchQuery == query) return;
    m_searchQuery = query;
    emit searchQueryChanged();
    rebuildGrid();
}

void LaunchpadController::open()
{
    if (!m_isOpen) {
        m_isOpen = true;
        emit isOpenChanged();
    }
    emit openRequested();
}

void LaunchpadController::close()
{
    if (!m_isOpen) return;
    emit closeRequested();
}

void LaunchpadController::toggle()
{
    if (m_isOpen) close();
    else open();
}

void LaunchpadController::notifyClosed()
{
    if (m_isOpen) {
        m_isOpen = false;
        emit isOpenChanged();
    }
}

bool LaunchpadController::hasPathAlready(const QString& path) const
{
    const QString norm = QDir::toNativeSeparators(path).toLower();
    for (const auto& r : m_records) {
        if (!r.isFolder && QDir::toNativeSeparators(r.path).toLower() == norm) {
            return true;
        }
    }
    return false;
}

void LaunchpadController::pickAndAddApps(QWindow* ownerWindow)
{
#ifdef _WIN32
    if (m_pickingFiles) return;
    m_pickingFiles = true;
    emit pickingFilesChanged();

    HWND ownerHwnd = ownerWindow ? reinterpret_cast<HWND>(ownerWindow->winId()) : nullptr;
    if (ownerHwnd) {
        // 弹出系统文件选择框前先临时取消启动台置顶，确保文件选择框 100% 在最前面不被盖住
        SetWindowPos(ownerHwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    QPointer<LaunchpadController> self(this);
    QPointer<QWindow> ownerGuard(ownerWindow);
    QThreadPool::globalInstance()->start([self, ownerGuard]() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const bool needUninit = SUCCEEDED(hr);

        std::vector<wchar_t> buf(32768, 0);
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = L"应用程序与快捷方式 (*.exe;*.lnk;*.url)\0*.exe;*.lnk;*.url\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile = buf.data();
        ofn.nMaxFile = static_cast<DWORD>(buf.size());
        ofn.lpstrTitle = L"选择要添加到启动台的应用";
        ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NODEREFERENCELINKS | OFN_NOCHANGEDIR;

        QStringList picked;
        if (GetOpenFileNameW(&ofn)) {
            const wchar_t* p = buf.data();
            const QString first = QString::fromWCharArray(p);
            p += first.size() + 1;
            if (*p == L'\0') {
                picked.push_back(first);
            } else {
                while (*p != L'\0') {
                    const QString file = QString::fromWCharArray(p);
                    picked.push_back(QDir(first).filePath(file));
                    p += file.size() + 1;
                }
            }
        }

        if (needUninit) {
            CoUninitialize();
        }

        QMetaObject::invokeMethod(self, [self, ownerGuard, picked]() {
            if (!self) return;
            if (ownerGuard) {
                HWND h = reinterpret_cast<HWND>(ownerGuard->winId());
                if (h) {
                    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                }
            }
            self->m_pickingFiles = false;
            emit self->pickingFilesChanged();
            if (!picked.isEmpty()) {
                const QString msg = self->addAppsFromPaths(picked);
                if (!msg.isEmpty()) {
                    emit self->toastMessage(msg);
                }
            }
        }, Qt::QueuedConnection);
    });
#else
    Q_UNUSED(ownerWindow);
#endif
}

QString LaunchpadController::addDroppedUrls(const QStringList& rawUrls)
{
    QStringList localPaths;
    for (const QString& raw : rawUrls) {
        QString p = raw;
        const QUrl url(raw);
        if (url.isLocalFile()) {
            p = url.toLocalFile();
        }
        p = QDir::toNativeSeparators(p.trimmed());
        if (!p.isEmpty()) {
            localPaths.push_back(p);
        }
    }
    return addAppsFromPaths(localPaths);
}

QString LaunchpadController::addAppsFromPaths(const QStringList& localPaths)
{
    if (!m_store || localPaths.isEmpty()) {
        return {};
    }

    QVector<LaunchpadRecord> toAdd;
    int maxOrder = 0;
    for (const auto& r : m_records) {
        if (r.parentId.isEmpty() && r.sortOrder >= maxOrder) {
            maxOrder = r.sortOrder + 1;
        }
    }

    int skippedDup = 0;
    int skippedInvalid = 0;
    for (const QString& rawPath : localPaths) {
        const QString nativePath = QDir::toNativeSeparators(rawPath.trimmed());
        const QFileInfo fi(nativePath);
        if (!fi.exists() || !fi.isFile() || !isSupportedAppPath(nativePath)) {
            ++skippedInvalid;
            continue;
        }
        if (hasPathAlready(nativePath)) {
            ++skippedDup;
            continue;
        }
        LaunchpadRecord rec;
        rec.id = QStringLiteral("a:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        rec.isFolder = false;
        rec.name = fi.completeBaseName();
        rec.path = nativePath;
        rec.parentId.clear();
        rec.sortOrder = maxOrder++;
        toAdd.push_back(std::move(rec));
    }

    if (toAdd.isEmpty()) {
        if (skippedDup > 0) return QStringLiteral("应用已在启动台中");
        if (skippedInvalid > 0) return QStringLiteral("仅支持添加 .exe / .lnk / .url 应用或快捷方式");
        return {};
    }

    // 立即插入记录并在界面显示，图标与快捷方式目标在后台线程池提取后写入 SQLite BLOB
    for (const auto& rec : toAdd) {
        m_store->upsertItem(rec);
        m_records.push_back(rec);
    }
    rebuildGrid();

    QPointer<LaunchpadController> self(this);
    QThreadPool::globalInstance()->start([self, items = toAdd]() {
        struct IconResult {
            QString id;
            QString target;
            QByteArray png;
        };
        QVector<IconResult> results;
        results.reserve(items.size());
        for (const auto& rec : items) {
            const QString target = resolveShortcutTarget(rec.path);
            const QImage iconImg = AppIconProvider::extractLaunchpadIcon(rec.path, 160);
            results.push_back({rec.id, target, encodePngBytes(iconImg)});
        }
        QMetaObject::invokeMethod(self, [self, results = std::move(results)]() {
            if (!self || !self->m_store) return;
            bool anyUpdated = false;
            for (const auto& res : results) {
                for (auto& r : self->m_records) {
                    if (r.id != res.id) continue;
                    if (!res.target.isEmpty()) r.target = res.target;
                    if (!res.png.isEmpty()) r.iconPng = res.png;
                    self->m_store->upsertItem(r);
                    anyUpdated = true;
                    break;
                }
            }
            if (anyUpdated) {
                self->rebuildGrid();
            }
        }, Qt::QueuedConnection);
    });

    if (toAdd.size() == 1) {
        return QStringLiteral("已添加「%1」到启动台").arg(toAdd.first().name);
    }
    return QStringLiteral("已添加 %1 个应用到启动台").arg(toAdd.size());
}

void LaunchpadController::removeApp(const QString& id)
{
    if (id.isEmpty()) return;
    QVector<ResolvedEntry> entries = buildTopLevelEntries();
    bool changed = false;
    for (int i = 0; i < entries.size(); ++i) {
        auto& e = entries[i];
        if (!e.isFolder && e.rec.id == id) {
            entries.removeAt(i);
            changed = true;
            break;
        }
        if (e.isFolder) {
            for (int j = 0; j < e.folderApps.size(); ++j) {
                if (e.folderApps[j].id == id) {
                    e.folderApps.removeAt(j);
                    // 文件夹只剩 <=1 个应用时自动解散
                    if (e.folderApps.size() <= 1) {
                        const QVector<LaunchpadRecord> remain = e.folderApps;
                        entries.removeAt(i);
                        int off = 0;
                        for (auto rem : remain) {
                            rem.parentId.clear();
                            ResolvedEntry re;
                            re.isFolder = false;
                            re.rec = std::move(rem);
                            entries.insert(i + off, std::move(re));
                            ++off;
                        }
                    }
                    changed = true;
                    break;
                }
            }
            if (changed) break;
        }
    }
    if (changed) {
        if (m_store) m_store->evictIconImage(id);
        persistEntries(entries);
    }
}

void LaunchpadController::launchApp(const QString& path)
{
    close();
    if (!path.isEmpty()) {
        launchTargetAsync(path, false);
    }
}

void LaunchpadController::revealInExplorer(const QString& path)
{
    close();
    if (!path.isEmpty()) {
        launchTargetAsync(path, true);
    }
}

QString LaunchpadController::pinnedIdFor(const QString& name, const QString& path, const QString& target) const
{
    if (!m_settings) return {};
    const QString t1 = path.toLower();
    const QString t2 = target.toLower();
    const QString n = name.trimmed().toLower();
    for (const auto& p : m_settings->pinnedApps()) {
        const QString pt = p.target.toLower();
        if ((!t1.isEmpty() && pt == t1) || (!t2.isEmpty() && pt == t2)
            || (!n.isEmpty() && p.name.trimmed().toLower() == n)) {
            return p.id;
        }
    }
    return {};
}

QString LaunchpadController::togglePinToDock(const QString& name, const QString& path, const QString& target)
{
    if (!m_settings) return {};
    const QString existingId = pinnedIdFor(name, path, target);
    if (!existingId.isEmpty()) {
        m_settings->unpinAppById(existingId);
        return QStringLiteral("已从程序坞移除「%1」").arg(name);
    }
    PinnedAppItem item;
    item.id = QStringLiteral("lp-%1").arg(QDateTime::currentMSecsSinceEpoch());
    item.name = name;
    item.target = !target.isEmpty() && target.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) ? target : path;
    item.processMatch = !target.isEmpty()
        ? QFileInfo(target).completeBaseName().toLower()
        : name.toLower();
    m_settings->pinApp(item);
    return QStringLiteral("已将「%1」添加到程序坞").arg(name);
}

QVector<LaunchpadController::ResolvedEntry> LaunchpadController::buildTopLevelEntries() const
{
    QHash<QString, QVector<LaunchpadRecord>> childrenByFolder;
    QVector<LaunchpadRecord> topLevel;

    for (const auto& r : m_records) {
        if (r.parentId.isEmpty()) {
            topLevel.push_back(r);
        } else {
            childrenByFolder[r.parentId].push_back(r);
        }
    }

    auto byOrder = [](const LaunchpadRecord& a, const LaunchpadRecord& b) {
        return a.sortOrder < b.sortOrder;
    };
    std::sort(topLevel.begin(), topLevel.end(), byOrder);

    QVector<ResolvedEntry> out;
    out.reserve(topLevel.size());
    for (const auto& r : topLevel) {
        ResolvedEntry e;
        e.isFolder = r.isFolder;
        e.rec = r;
        if (r.isFolder) {
            auto apps = childrenByFolder.value(r.id);
            std::sort(apps.begin(), apps.end(), byOrder);
            if (apps.isEmpty()) continue;
            e.folderApps = std::move(apps);
        }
        out.push_back(std::move(e));
    }
    return out;
}

void LaunchpadController::persistEntries(const QVector<ResolvedEntry>& entries)
{
    QVector<LaunchpadRecord> flat;
    int topOrder = 0;
    for (const auto& e : entries) {
        if (e.isFolder) {
            if (e.folderApps.isEmpty()) continue;
            LaunchpadRecord fRec = e.rec;
            fRec.isFolder = true;
            fRec.parentId.clear();
            fRec.sortOrder = topOrder++;
            flat.push_back(fRec);

            int childOrder = 0;
            for (LaunchpadRecord c : e.folderApps) {
                c.isFolder = false;
                c.parentId = fRec.id;
                c.sortOrder = childOrder++;
                flat.push_back(std::move(c));
            }
        } else {
            LaunchpadRecord aRec = e.rec;
            aRec.isFolder = false;
            aRec.parentId.clear();
            aRec.sortOrder = topOrder++;
            flat.push_back(std::move(aRec));
        }
    }
    m_records = std::move(flat);
    if (m_store) {
        m_store->replaceOrderAndParents(m_records);
    }
    rebuildGrid();
}

void LaunchpadController::moveGridItem(int fromIndex, int toIndex)
{
    if (!canEdit()) return;
    QVector<ResolvedEntry> entries = buildTopLevelEntries();
    if (fromIndex < 0 || fromIndex >= entries.size()) return;
    toIndex = std::clamp(toIndex, 0, static_cast<int>(entries.size()) - 1);
    if (fromIndex == toIndex) return;
    ResolvedEntry moved = entries.takeAt(fromIndex);
    entries.insert(toIndex, std::move(moved));
    persistEntries(entries);
}

void LaunchpadController::mergeGridItems(int dragIndex, int targetIndex)
{
    if (!canEdit()) return;
    QVector<ResolvedEntry> entries = buildTopLevelEntries();
    if (dragIndex < 0 || dragIndex >= entries.size()
        || targetIndex < 0 || targetIndex >= entries.size()
        || dragIndex == targetIndex) {
        return;
    }
    if (entries[dragIndex].isFolder) return;

    const LaunchpadRecord dragged = entries[dragIndex].rec;
    if (entries[targetIndex].isFolder) {
        entries[targetIndex].folderApps.push_back(dragged);
        entries.removeAt(dragIndex);
    } else {
        const LaunchpadRecord targetApp = entries[targetIndex].rec;
        ResolvedEntry folder;
        folder.isFolder = true;
        folder.rec.id = QStringLiteral("f:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        folder.rec.isFolder = true;
        folder.rec.name = QStringLiteral("文件夹");
        folder.folderApps = {targetApp, dragged};
        entries[targetIndex] = std::move(folder);
        entries.removeAt(dragIndex);
    }
    persistEntries(entries);
}

void LaunchpadController::moveFolderItem(const QString& folderId, int fromIndex, int toIndex)
{
    if (!canEdit()) return;
    QVector<ResolvedEntry> entries = buildTopLevelEntries();
    for (auto& e : entries) {
        if (e.isFolder && e.rec.id == folderId) {
            if (fromIndex < 0 || fromIndex >= e.folderApps.size()) return;
            toIndex = std::clamp(toIndex, 0, static_cast<int>(e.folderApps.size()) - 1);
            if (fromIndex == toIndex) return;
            LaunchpadRecord moved = e.folderApps.takeAt(fromIndex);
            e.folderApps.insert(toIndex, std::move(moved));
            persistEntries(entries);
            return;
        }
    }
}

bool LaunchpadController::dragOutOfFolder(const QString& folderId, int appIndex, int insertAtGridIndex)
{
    if (!canEdit()) return false;
    QVector<ResolvedEntry> entries = buildTopLevelEntries();
    for (int i = 0; i < entries.size(); ++i) {
        auto& e = entries[i];
        if (!e.isFolder || e.rec.id != folderId) continue;
        if (appIndex < 0 || appIndex >= e.folderApps.size()) return false;

        LaunchpadRecord dragged = e.folderApps.takeAt(appIndex);
        dragged.parentId.clear();
        int insertAt = (insertAtGridIndex >= 0 && insertAtGridIndex <= entries.size())
            ? insertAtGridIndex
            : (i + 1);

        if (e.folderApps.size() <= 1) {
            const QVector<LaunchpadRecord> remain = e.folderApps;
            entries.removeAt(i);
            int off = 0;
            for (auto rem : remain) {
                rem.parentId.clear();
                ResolvedEntry re;
                re.isFolder = false;
                re.rec = std::move(rem);
                entries.insert(i + off, std::move(re));
                ++off;
            }
            if (insertAtGridIndex < 0) {
                insertAt = i + off;
            }
        }

        ResolvedEntry draggedEntry;
        draggedEntry.isFolder = false;
        draggedEntry.rec = std::move(dragged);
        insertAt = std::clamp(insertAt, 0, static_cast<int>(entries.size()));
        entries.insert(insertAt, std::move(draggedEntry));
        persistEntries(entries);
        return true;
    }
    return false;
}

void LaunchpadController::renameFolder(const QString& folderId, const QString& newName)
{
    if (!canEdit()) return;
    const QString trimmed = newName.trimmed().left(40);
    if (trimmed.isEmpty()) return;
    for (auto& r : m_records) {
        if (r.isFolder && r.id == folderId) {
            if (r.name == trimmed) return;
            r.name = trimmed;
            if (m_store) m_store->renameItem(folderId, trimmed);
            rebuildGrid();
            return;
        }
    }
}

QVariantMap LaunchpadController::appRecordToMap(const LaunchpadRecord& rec) const
{
    const QString revealPath = !rec.path.isEmpty() ? rec.path : rec.target;
    QVariantMap m;
    m.insert(QStringLiteral("isFolder"), false);
    m.insert(QStringLiteral("id"), rec.id);
    m.insert(QStringLiteral("name"), rec.name);
    m.insert(QStringLiteral("path"), rec.path);
    m.insert(QStringLiteral("target"), rec.target);
    m.insert(QStringLiteral("iconUrl"), !rec.iconPng.isEmpty()
        ? (QStringLiteral("image://lpicon/") + rec.id)
        : QString());
    m.insert(QStringLiteral("initial"), rec.name.trimmed().isEmpty() ? QStringLiteral("?") : rec.name.trimmed().left(1).toUpper());
    m.insert(QStringLiteral("isPinned"), !pinnedIdFor(rec.name, rec.path, rec.target).isEmpty());
    m.insert(QStringLiteral("canReveal"), isPathRevealable(revealPath));
    return m;
}

QVariantMap LaunchpadController::entryToMap(const ResolvedEntry& entry) const
{
    if (!entry.isFolder) {
        return appRecordToMap(entry.rec);
    }
    QVariantList appsList;
    appsList.reserve(entry.folderApps.size());
    for (const auto& a : entry.folderApps) {
        appsList.push_back(appRecordToMap(a));
    }
    QVariantMap m;
    m.insert(QStringLiteral("isFolder"), true);
    m.insert(QStringLiteral("id"), entry.rec.id);
    m.insert(QStringLiteral("name"), entry.rec.name);
    m.insert(QStringLiteral("apps"), appsList);
    return m;
}

void LaunchpadController::rebuildGrid()
{
    MG_PERF_SCOPE("lp.rebuildGrid");
    QVariantList result;
    const QString q = m_searchQuery.trimmed();

    if (!q.isEmpty()) {
        struct Scored {
            const LaunchpadRecord* rec;
            int score;
        };
        QVector<Scored> scored;
        for (const auto& r : m_records) {
            if (r.isFolder) continue;
            const int sName = PinyinSearch::score(r.name, q);
            const QString base = QFileInfo(r.path).completeBaseName();
            const int sProc = static_cast<int>(std::round(PinyinSearch::score(base, q) * 0.7));
            const int best = std::max(sName, sProc);
            if (best > 0) {
                scored.push_back({&r, best});
            }
        }
        QCollator collator(QLocale(QLocale::Chinese, QLocale::China));
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(scored.begin(), scored.end(), [&](const Scored& a, const Scored& b) {
            if (a.score != b.score) return a.score > b.score;
            return collator.compare(a.rec->name, b.rec->name) < 0;
        });
        result.reserve(scored.size());
        for (const auto& s : scored) {
            result.push_back(appRecordToMap(*s.rec));
        }
    } else {
        const QVector<ResolvedEntry> entries = buildTopLevelEntries();
        result.reserve(entries.size());
        for (const auto& e : entries) {
            result.push_back(entryToMap(e));
        }
    }

    m_gridEntries = std::move(result);
    emit gridEntriesChanged();
}

} // namespace macglass
