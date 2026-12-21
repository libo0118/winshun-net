#include "net/NetController.h"

#include "mihomo/SystemProxy.h"
#include "mihomo/YamlMerger.h"
#include "net/Protocol.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QUuid>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace net {
namespace {

// Binary-compatible layout of Win10 1809+ PROCESS_MEMORY_COUNTERS_EX2 so it compiles
// cleanly regardless of installed Windows SDK version while reading true Task Manager
// PrivateWorkingSetSize via kernel32!K32GetProcessMemoryInfo.
struct PROCESS_MEMORY_COUNTERS_EX2_COMPAT {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivateUsage;
    SIZE_T PrivateWorkingSetSize;
    ULONG64 SharedCommitUsage;
};

quint64 processPrivateWorkingSetBytes(HANDLE hProcess)
{
    if (!hProcess) {
        return 0;
    }
    PROCESS_MEMORY_COUNTERS_EX2_COMPAT pmc2{};
    pmc2.cb = sizeof(pmc2);
    if (::K32GetProcessMemoryInfo(
            hProcess,
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc2),
            sizeof(pmc2))) {
        if (pmc2.PrivateWorkingSetSize > 0) {
            return static_cast<quint64>(pmc2.PrivateWorkingSetSize);
        }
        if (pmc2.PrivateUsage > 0) {
            return static_cast<quint64>(pmc2.PrivateUsage);
        }
        if (pmc2.WorkingSetSize > 0) {
            return static_cast<quint64>(pmc2.WorkingSetSize);
        }
    }
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (::K32GetProcessMemoryInfo(
            hProcess,
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
            sizeof(pmc))) {
        if (pmc.PrivateUsage > 0) {
            return static_cast<quint64>(pmc.PrivateUsage);
        }
        return static_cast<quint64>(pmc.WorkingSetSize);
    }
    return 0;
}

quint64 pidPrivateWorkingSetBytes(quint32 pid)
{
    if (pid == 0) {
        return 0;
    }
    HANDLE hProc = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!hProc) {
        return 0;
    }
    const quint64 bytes = processPrivateWorkingSetBytes(hProc);
    ::CloseHandle(hProc);
    return bytes;
}

bool isProcessElevated()
{
    HANDLE token = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const BOOL ok = ::GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    ::CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

bool isWindowsPlatform()
{
    return QGuiApplication::platformName().compare(QLatin1String("windows"), Qt::CaseInsensitive) == 0;
}

void applyDwmWindowTheme(QQuickWindow* window, bool dark, bool rounded)
{
    if (!window || !isWindowsPlatform()) {
        return;
    }
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    static HMODULE dwmMod = ::LoadLibraryW(L"dwmapi.dll");
    using DwmSetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static auto fn = dwmMod
        ? reinterpret_cast<DwmSetAttrFn>(::GetProcAddress(dwmMod, "DwmSetWindowAttribute"))
        : nullptr;
    if (!fn) {
        return;
    }
    const BOOL useDark = dark ? TRUE : FALSE;
    fn(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &useDark, sizeof(useDark));
    fn(hwnd, 19 /* legacy dark mode */, &useDark, sizeof(useDark));
    const DWORD cornerPref = rounded ? 2u /* DWMWCP_ROUND */ : 1u /* DWMWCP_DONOTROUND */;
    fn(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerPref, sizeof(cornerPref));
}

QString generateRandomSecret()
{
    static constexpr const char kAlphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    QString out;
    out.reserve(24);
    for (int i = 0; i < 24; ++i) {
        const quint32 idx = QRandomGenerator::global()->bounded(36u);
        out.append(QLatin1Char(kAlphabet[idx]));
    }
    return out;
}

bool readJsonFile(const QString& path, QJsonDocument* outDoc)
{
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        return false;
    }
    if (outDoc) {
        *outDoc = doc;
    }
    return true;
}

bool writeJsonFile(const QString& path, const QJsonDocument& doc)
{
    QDir().mkpath(QFileInfo(path).dir().absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(doc.toJson(QJsonDocument::Indented));
    return f.commit();
}

QString resolvePluginDir()
{
    std::vector<wchar_t> buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            break;
        }
        if (len < buf.size() - 1) {
            const QString exePath = QString::fromWCharArray(buf.data(), static_cast<int>(len));
            return QFileInfo(exePath).dir().absolutePath();
        }
        if (buf.size() >= 32768) {
            break;
        }
        buf.resize(buf.size() * 2, L'\0');
    }
    return QCoreApplication::applicationDirPath();
}

} // namespace

NetController::NetController(
    Protocol* protocol,
    QString dataDir,
    bool standaloneMode,
    bool deferInitialWindow,
    QObject* parent)
    : QObject(parent)
    , m_protocol(protocol)
    , m_pluginDir(resolvePluginDir())
    , m_dataDir(QDir::cleanPath(std::move(dataDir)))
    , m_standaloneMode(standaloneMode)
    , m_captureAuditMode(deferInitialWindow)
    , m_isElevated(isProcessElevated())
    , m_hardwareAccelerated(
          qEnvironmentVariable("QT_QUICK_BACKEND").compare(QLatin1String("software"), Qt::CaseInsensitive) != 0
          && qEnvironmentVariable("QT_QPA_PLATFORM").compare(QLatin1String("offscreen"), Qt::CaseInsensitive) != 0)
    , m_controllerSecret(generateRandomSecret())
{
    QDir().mkpath(m_dataDir);
    QDir().mkpath(profilesDirPath());
    QDir().mkpath(runtimeWorkDirPath());

    m_theme = new UnifiedTheme(this);
    m_profileModel = new mh::ProfileListModel(this);
    m_proxyGroupModel = new mh::ProxyGroupListModel(this);
    m_proxyNodeModel = new mh::ProxyNodeListModel(this);
    m_connectionModel = new mh::ConnectionListModel(this);
    m_logModel = new mh::LogListModel(this);
    m_networkModel = new et::NetworkListModel(this);
    m_peerModel = new et::PeerListModel(this);
    m_eventModel = new et::EventListModel(this);

    m_meshWorker = std::make_unique<EasyTierWorkerClient>(m_pluginDir);
    m_netWatcher = std::make_unique<mh::NetworkChangeWatcher>();

    m_proxyProcess.setLogCallback([this](const QString& level, const QString& line) {
        QMetaObject::invokeMethod(this, [this, level, line]() {
            appendLogLine(level, QStringLiteral("mihomo"), line);
        }, Qt::QueuedConnection);
    });

    locateCoreBinary();
    loadAllState();

    // Timers (m_pollTimer is strictly stopped when window is hidden!)
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(2000);
    connect(m_pollTimer, &QTimer::timeout, this, [this]() {
        pollTelemetryAsync(false);
    });

    // Lightweight background sync when both local TUN and EasyTier mesh run together while window is hidden
    m_bgMeshSyncTimer = new QTimer(this);
    m_bgMeshSyncTimer->setInterval(15000);
    connect(m_bgMeshSyncTimer, &QTimer::timeout, this, [this]() {
        if (!m_shuttingDown && m_sceneSettings.autoSyncMeshRoutes
            && m_proxyCoreRunning && m_meshWorkerRunning) {
            pollTelemetryAsync(true);
        }
    });

    m_sceneDebounceTimer = new QTimer(this);
    m_sceneDebounceTimer->setSingleShot(true);
    connect(m_sceneDebounceTimer, &QTimer::timeout, this, [this]() {
        evaluateSceneAsync(true, true);
    });

    m_scenePeriodicTimer = new QTimer(this);
    m_scenePeriodicTimer->setInterval(60000);
    connect(m_scenePeriodicTimer, &QTimer::timeout, this, [this]() {
        if (!m_shuttingDown && m_sceneSettings.enabled) {
            evaluateSceneAsync(true, false);
        }
    });

    m_uiReleaseTimer = new QTimer(this);
    m_uiReleaseTimer->setSingleShot(true);
    m_uiReleaseTimer->setInterval(1500);
    connect(m_uiReleaseTimer, &QTimer::timeout, this, [this]() {
        releaseWindowResources();
    });

    connect(m_theme, &UnifiedTheme::changed, this, [this]() {
        if (m_window) {
            applyDwmWindowTheme(m_window.data(), m_theme->dark(), m_theme->rounded());
        }
    });

    if (m_protocol) {
        connect(m_protocol, &Protocol::requested, this,
            [this](const QJsonValue& id, const QString& method, const QJsonObject& params) {
                handleMessage(id, method, params, true);
            });
        connect(m_protocol, &Protocol::notified, this,
            [this](const QString& method, const QJsonObject& params) {
                handleMessage(QJsonValue{}, method, params, false);
            });
        connect(m_protocol, &Protocol::closed, this, [this]() {
            beginShutdown();
            QCoreApplication::quit();
        });
    }

    startWorker();
    startShowTriggerWatch();

    if (m_standaloneMode) {
        m_initialized = true;
        if (!m_captureAuditMode) {
            syncNetworkWatcherState();
            showWindow();
        }
        if (m_sceneSettings.enabled) {
            QTimer::singleShot(150, this, [this]() {
                evaluateSceneAsync(false, true);
            });
        }
    }
}

NetController::~NetController()
{
    beginShutdown();
}

void NetController::setActiveTab(int tabIndex)
{
    const int clamped = std::clamp(tabIndex, 0, 5);
    if (m_activeTab == clamped) {
        return;
    }
    m_activeTab = clamped;
    emit activeTabChanged();
    if (clamped == 0 || clamped == 1 || clamped == 2 || clamped == 4) {
        pollTelemetryAsync(clamped == 1);
    }
}

void NetController::setToolsSubpage(const QString& subpage)
{
    if (m_toolsSubpage == subpage) {
        return;
    }
    m_toolsSubpage = subpage;
    emit toolsSubpageChanged();
    if (subpage == QLatin1String("migration")) {
        detectLegacyPluginsNow(true);
    }
}

void NetController::setMeshSubtab(int subtab)
{
    const int clamped = std::clamp(subtab, 0, 2);
    if (m_meshSubtab == clamped) {
        return;
    }
    m_meshSubtab = clamped;
    emit meshSubtabChanged();
}

void NetController::openPage(int tab, const QString& subpage)
{
    const int clamped = std::clamp(tab, 0, 5);
    const bool tabChanged = (m_activeTab != clamped);
    m_activeTab = clamped;
    if (clamped == 5) {
        if (m_toolsSubpage != subpage) {
            m_toolsSubpage = subpage;
            emit toolsSubpageChanged();
        }
        if (subpage == QLatin1String("migration")) {
            detectLegacyPluginsNow(true);
        }
    }
    if (tabChanged) {
        emit activeTabChanged();
    }
    emit navigateTabRequested(clamped);
    if (clamped == 0 || clamped == 1 || clamped == 2 || clamped == 4) {
        pollTelemetryAsync(clamped == 1);
    }
}

void NetController::copyText(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
        setStatus(QStringLiteral("已复制到剪贴板"), false);
    }
}

void NetController::openDataDir()
{
    QDir().mkpath(m_dataDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_dataDir));
}

void NetController::refreshNow()
{
    pollTelemetryAsync(true);
    if (m_activeTab == 0) {
        testConnectivity();
    }
}

void NetController::flushDnsCache()
{
    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        const bool ok = mh::flushWindowsDnsCache();
        QMetaObject::invokeMethod(this, [self, ok]() {
            if (self) {
                self->setStatus(
                    ok ? QStringLiteral("已刷新 Windows DNS 缓存") : QStringLiteral("刷新 DNS 缓存失败"),
                    !ok);
            }
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::setDialogOpen(bool open)
{
    if (m_dialogOpen == open) {
        return;
    }
    m_dialogOpen = open;
    emit dialogOpenChanged();
}

QVariantList NetController::anchorProbeResults() const
{
    QVariantList out;
    out.reserve(m_lastNetEnv.probes.size());
    for (const mh::SideRouterProbeResult& p : m_lastNetEnv.probes) {
        out.append(p.toVariantMap());
    }
    return out;
}

void NetController::startWorker()
{
    m_workerStop.store(false, std::memory_order_release);
    m_workerThread = std::thread([this]() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(m_workerMutex);
                m_workerCv.wait(lock, [this]() {
                    return m_workerStop.load(std::memory_order_acquire) || !m_workerQueue.empty();
                });
                if (m_workerStop.load(std::memory_order_acquire) && m_workerQueue.empty()) {
                    break;
                }
                task = std::move(m_workerQueue.front());
                m_workerQueue.pop_front();
            }
            if (task) {
                task();
            }
        }
    });
}

void NetController::stopWorker()
{
    {
        std::lock_guard<std::mutex> lock(m_workerMutex);
        m_workerStop.store(true, std::memory_order_release);
        m_workerQueue.clear();
    }
    m_workerCv.notify_all();
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void NetController::enqueueTask(std::function<void()> task, bool trackBusy)
{
    if (m_shuttingDown || m_workerStop.load(std::memory_order_acquire)) {
        return;
    }
    if (trackBusy) {
        beginTask();
    }
    const QPointer<NetController> self(this);
    {
        std::lock_guard<std::mutex> lock(m_workerMutex);
        m_workerQueue.push_back([this, self, task = std::move(task), trackBusy]() mutable {
            if (task) {
                task();
            }
            if (trackBusy) {
                QMetaObject::invokeMethod(this, [self]() {
                    if (self) {
                        self->endTask();
                    }
                }, Qt::QueuedConnection);
            }
        });
    }
    m_workerCv.notify_one();
}

void NetController::beginTask()
{
    const bool wasBusy = (m_pendingTasks > 0);
    ++m_pendingTasks;
    if (!wasBusy) {
        emit busyChanged();
    }
}

void NetController::endTask()
{
    if (m_pendingTasks > 0) {
        --m_pendingTasks;
        if (m_pendingTasks == 0) {
            emit busyChanged();
        }
    }
}

void NetController::beginShutdown()
{
    if (m_shutdownDone) {
        return;
    }
    m_shutdownDone = true;
    m_shuttingDown = true;
    emit shuttingDownChanged();

    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    if (m_bgMeshSyncTimer) {
        m_bgMeshSyncTimer->stop();
    }
    if (m_sceneDebounceTimer) {
        m_sceneDebounceTimer->stop();
    }
    if (m_scenePeriodicTimer) {
        m_scenePeriodicTimer->stop();
    }
    if (m_uiReleaseTimer) {
        m_uiReleaseTimer->stop();
    }
    stopShowTriggerWatch();

    if (m_netWatcher) {
        m_netWatcher->stop();
    }

    stopWorker();

    if (m_proxyProcess.isRunning()) {
        m_proxyProcess.stop();
    }
    if (m_sysProxyOwnedByPlugin) {
        mh::clearSystemProxy();
        m_sysProxyOwnedByPlugin = false;
    }
    if (m_meshWorker) {
        m_meshWorker->stopWorker();
    }

    releaseWindowResources();
}

bool NetController::ensureWindow()
{
    if (m_window) {
        return true;
    }
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_engine->rootContext()->setContextProperty(QStringLiteral("controller"), this);
    m_engine->rootContext()->setContextProperty(QStringLiteral("theme"), m_theme);
    m_engine->load(QUrl(QStringLiteral("qrc:/net/qml/MainWindow.qml")));

    if (m_engine->rootObjects().isEmpty()) {
        m_engine.reset();
        return false;
    }
    m_window = qobject_cast<QQuickWindow*>(m_engine->rootObjects().first());
    if (!m_window) {
        m_engine.reset();
        return false;
    }

    applyDwmWindowTheme(m_window.data(), m_theme->dark(), m_theme->rounded());
    connect(m_window.data(), &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible && m_pollTimer && m_pollTimer->isActive()) {
            m_pollTimer->stop();
        }
        if (m_bgMeshSyncTimer) {
            if (!visible && m_sceneSettings.autoSyncMeshRoutes && m_proxyCoreRunning && m_meshWorkerRunning) {
                if (!m_bgMeshSyncTimer->isActive()) {
                    m_bgMeshSyncTimer->start();
                }
            } else if (m_bgMeshSyncTimer->isActive()) {
                m_bgMeshSyncTimer->stop();
            }
        }
    });
    return true;
}

void NetController::releaseWindowResources()
{
    if (m_dialogOpen) {
        return;
    }
    if (m_window && m_window->isVisible()) {
        return;
    }
    if (m_engine) {
        m_engine->collectGarbage();
        m_engine->clearComponentCache();
    }
    m_window.clear();
    m_engine.reset();

    const QPointer<NetController> self(this);
    QTimer::singleShot(250, this, [self]() {
        if (!self || self->m_shuttingDown) {
            return;
        }
        if (self->m_window && self->m_window->isVisible()) {
            return;
        }
        ::SetProcessWorkingSetSizeEx(
            ::GetCurrentProcess(),
            static_cast<SIZE_T>(-1),
            static_cast<SIZE_T>(-1),
            0);
    });
}

void NetController::showWindow()
{
    if (m_shuttingDown) {
        return;
    }
    if (m_uiReleaseTimer) {
        m_uiReleaseTimer->stop();
    }
    if (!ensureWindow()) {
        setStatus(QStringLiteral("加载主界面失败"), true);
        return;
    }
    m_window->show();
    if (isWindowsPlatform()) {
        m_window->raise();
        m_window->requestActivate();
        applyDwmWindowTheme(m_window.data(), m_theme->dark(), m_theme->rounded());
    }
    if (m_pollTimer && !m_pollTimer->isActive()) {
        m_pollTimer->start();
    }
    if (m_bgMeshSyncTimer && m_bgMeshSyncTimer->isActive()) {
        m_bgMeshSyncTimer->stop();
    }
    pollTelemetryAsync(true);
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (m_googleDelayMs < 0 || m_githubDelayMs < 0 || (nowMs - m_lastConnectivityTestMs) > 60000) {
        testConnectivity();
    }
    const QPointer<NetController> self(this);
    QTimer::singleShot(900, this, [self]() {
        if (self && !self->m_shuttingDown && self->m_window && self->m_window->isVisible()) {
            self->pollTelemetryAsync(false);
        }
    });
}

void NetController::startPageCaptureAudit(const QString& outDir)
{
    const QString targetDir = QDir::cleanPath(outDir.trimmed());
    if (targetDir.isEmpty()) {
        return;
    }
    m_captureAuditMode = true;
    QDir().mkpath(targetDir);

    // Apply light theme BEFORE creating QQuickWindow so the very first frame renders in light mode
    // with zero initial dark->light flash or theme transition artifacts.
    if (m_theme) {
        m_theme->updateFromAppearance(QStringLiteral("zh"), QStringLiteral("light"), QJsonObject{});
    }

    if (!ensureWindow()) {
        std::fprintf(stderr, "[net][audit] Failed to initialize QQuickWindow for --capture-pages.\n");
        std::fflush(stderr);
        QTimer::singleShot(0, this, []() { QCoreApplication::exit(1); });
        return;
    }

    m_window->resize(1080, 720);
    showWindow();
    m_window->resize(1080, 720);

    struct CaptureStep {
        QString fileName;
        int tab;
        int meshSubtab;
        QString toolsSubpage;
        bool dark;
    };

    auto steps = std::make_shared<QList<CaptureStep>>(QList<CaptureStep>{
        {QStringLiteral("01_dashboard_light.png"),     0, 0, QString(),                   false},
        {QStringLiteral("02_proxies_light.png"),       1, 0, QString(),                   false},
        {QStringLiteral("03_mesh_standby_light.png"),  2, 0, QString(),                   false},
        {QStringLiteral("04_mesh_config_light.png"),   2, 1, QString(),                   false},
        {QStringLiteral("05_mesh_toml_light.png"),     2, 2, QString(),                   false},
        {QStringLiteral("06_profiles_light.png"),      3, 0, QString(),                   false},
        {QStringLiteral("07_connections_light.png"),   4, 0, QString(),                   false},
        {QStringLiteral("08_tools_root_light.png"),    5, 0, QString(),                   false},
        {QStringLiteral("09_tools_scene_light.png"),   5, 0, QStringLiteral("scene"),     false},
        {QStringLiteral("10_tools_network_light.png"), 5, 0, QStringLiteral("network"),   false},
        {QStringLiteral("11_tools_remote_light.png"),  5, 0, QStringLiteral("remote"),    false},
        {QStringLiteral("12_tools_migration_light.png"), 5, 0, QStringLiteral("migration"), false},
        {QStringLiteral("13_tools_logs_light.png"),    5, 0, QStringLiteral("logs"),      false},
        {QStringLiteral("14_dashboard_dark.png"),      0, 0, QString(),                   true},
        {QStringLiteral("15_mesh_standby_dark.png"),   2, 0, QString(),                   true},
    });

    struct AuditState {
        QString outDir;
        QJsonArray pages;
        int index = 0;
        int savedCount = 0;
        bool currentDark = false;
    };
    auto state = std::make_shared<AuditState>();
    state->outDir = targetDir;

    auto runStep = std::make_shared<std::function<void()>>();
    const QPointer<NetController> self(this);

    *runStep = [self, steps, state, runStep]() {
        if (!self || self->m_shuttingDown) {
            *runStep = nullptr;
            return;
        }
        if (state->index >= steps->size()) {
            const QJsonObject report{
                {QStringLiteral("version"), self->appVersion()},
                {QStringLiteral("timestamp"), QDateTime::currentDateTime().toString(Qt::ISODate)},
                {QStringLiteral("platform"), QGuiApplication::platformName()},
                {QStringLiteral("hardwareAccelerated"), self->m_hardwareAccelerated},
                {QStringLiteral("windowSize"), QStringLiteral("1080x720")},
                {QStringLiteral("savedCount"), state->savedCount},
                {QStringLiteral("totalCount"), static_cast<int>(steps->size())},
                {QStringLiteral("pages"), state->pages},
            };
            const QString reportPath = QDir(state->outDir).filePath(QStringLiteral("capture_report.json"));
            writeJsonFile(reportPath, QJsonDocument(report));
            std::fprintf(
                stderr,
                "[net][audit] Completed %d/%d page captures -> %s\n",
                state->savedCount,
                static_cast<int>(steps->size()),
                reportPath.toUtf8().constData());
            std::fflush(stderr);
            const int exitCode = (state->savedCount == steps->size()) ? 0 : 1;
            *runStep = nullptr;
            // Safety watchdog so detached connectivity probe threads or Qt teardown
            // can never hang headless capture scripts.
            std::thread([exitCode]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                std::_Exit(exitCode);
            }).detach();
            QTimer::singleShot(1500, QCoreApplication::instance(), [exitCode]() {
                std::_Exit(exitCode);
            });
            self->beginShutdown();
            if (exitCode == 0) {
                QCoreApplication::quit();
            } else {
                QCoreApplication::exit(exitCode);
            }
            return;
        }

        const CaptureStep& step = steps->at(state->index);
        const bool themeChanged = (step.dark != state->currentDark);
        if (themeChanged && self->m_theme) {
            self->m_theme->updateFromAppearance(
                QStringLiteral("zh"),
                step.dark ? QStringLiteral("dark") : QStringLiteral("light"),
                QJsonObject{});
            state->currentDark = step.dark;
        }

        QElapsedTimer switchTimer;
        switchTimer.start();
        self->openPage(step.tab, step.toolsSubpage);
        if (step.tab == 2) {
            self->setMeshSubtab(step.meshSubtab);
        }
        if (self->m_window) {
            if (self->m_window->width() != 1080 || self->m_window->height() != 720) {
                self->m_window->resize(1080, 720);
            }
            self->m_window->requestUpdate();
        }
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        const qint64 switchMs = switchTimer.elapsed();

        const int settleMs = (state->index == 0) ? 1200 : ((themeChanged || step.dark) ? 500 : 420);
        QTimer::singleShot(settleMs, self.data(), [self, steps, state, runStep, step, switchMs]() {
            if (!self || self->m_shuttingDown) {
                return;
            }
            QImage img;
            if (self->m_window) {
                img = self->m_window->grabWindow();
            }
            const QString filePath = QDir(state->outDir).filePath(step.fileName);
            const bool saved = !img.isNull() && img.save(filePath, "PNG");
            if (saved) {
                ++state->savedCount;
            }
            const quint64 memBytes = processPrivateWorkingSetBytes(::GetCurrentProcess());
            const double memMb = std::round(
                (static_cast<double>(memBytes > 0 ? memBytes : mh::currentProcessWorkingSetBytes()) / (1024.0 * 1024.0)) * 10.0) / 10.0;

            state->pages.append(QJsonObject{
                {QStringLiteral("file"), step.fileName},
                {QStringLiteral("tab"), step.tab},
                {QStringLiteral("meshSubtab"), step.meshSubtab},
                {QStringLiteral("toolsSubpage"), step.toolsSubpage},
                {QStringLiteral("dark"), step.dark},
                {QStringLiteral("saved"), saved},
                {QStringLiteral("width"), img.width()},
                {QStringLiteral("height"), img.height()},
                {QStringLiteral("switchMs"), switchMs},
                {QStringLiteral("privateWorkingSetMb"), memMb},
            });
            std::fprintf(
                stderr,
                "[net][audit] %s saved=%d (%dx%d) switch=%lldms mem=%.1fMB\n",
                step.fileName.toUtf8().constData(),
                saved ? 1 : 0,
                img.width(),
                img.height(),
                static_cast<long long>(switchMs),
                memMb);
            std::fflush(stderr);

            ++state->index;
            QTimer::singleShot(60, self.data(), [runStep]() { (*runStep)(); });
        });
    };

    // Wait briefly for initial scene probe, live telemetry, and connectivity latency to populate
    QTimer::singleShot(1800, this, [runStep]() { (*runStep)(); });
}

void NetController::hideWindow()
{
    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    if (m_bgMeshSyncTimer && m_sceneSettings.autoSyncMeshRoutes && m_proxyCoreRunning && m_meshWorkerRunning) {
        if (!m_bgMeshSyncTimer->isActive()) {
            m_bgMeshSyncTimer->start();
        }
    }
    if (m_window) {
        m_window->hide();
    }
    if (!m_standaloneMode && m_uiReleaseTimer) {
        m_uiReleaseTimer->start();
    }
}

void NetController::startShowTriggerWatch()
{
    m_triggerWatcher = new QFileSystemWatcher(this);
    m_triggerWatcher->addPath(m_dataDir);
    connect(m_triggerWatcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        consumeShowTrigger();
    });
    consumeShowTrigger();
}

void NetController::stopShowTriggerWatch()
{
    if (m_triggerWatcher) {
        m_triggerWatcher->deleteLater();
        m_triggerWatcher = nullptr;
    }
}

void NetController::consumeShowTrigger()
{
    const QString triggerPath = QDir(m_dataDir).filePath(QStringLiteral("open.trigger"));
    if (!QFileInfo::exists(triggerPath)) {
        return;
    }
    QFile::remove(triggerPath);
    showWindow();
}

void NetController::locateCoreBinary()
{
    const QString candidate = QDir(m_pluginDir).filePath(QStringLiteral("mihomo.exe"));
    m_proxyProcess.setExecutablePath(candidate);
}

QString NetController::profilesDirPath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("profiles"));
}

QString NetController::runtimeWorkDirPath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("runtime"));
}

QString NetController::activeProfileFilePath() const
{
    for (const mh::ProfileEntry& p : m_profiles) {
        if (p.id == m_selectedProfileId && !p.fileName.isEmpty()) {
            return QDir(profilesDirPath()).filePath(p.fileName);
        }
    }
    if (!m_profiles.isEmpty() && !m_profiles.first().fileName.isEmpty()) {
        return QDir(profilesDirPath()).filePath(m_profiles.first().fileName);
    }
    return {};
}

void NetController::loadAllState()
{
    // 1. General settings
    {
        QJsonDocument doc;
        if (readJsonFile(QDir(m_dataDir).filePath(QStringLiteral("settings.json")), &doc) && doc.isObject()) {
            const QJsonObject obj = doc.object();
            m_autoStartSaved = obj.value(QStringLiteral("autoStartSaved")).toBool(true);
            m_selectedProfileId = obj.value(QStringLiteral("selectedProfileId")).toString();
            m_selectedInstanceId = obj.value(QStringLiteral("selectedInstanceId")).toString();
            m_proxySourceMode = obj.value(QStringLiteral("proxySourceMode")).toString(QStringLiteral("auto"));
            m_remoteMode = obj.value(QStringLiteral("remoteMode")).toBool(false);
        }
    }

    // 2. Unified Scene Settings
    {
        QJsonDocument doc;
        if (readJsonFile(QDir(m_dataDir).filePath(QStringLiteral("scene.json")), &doc) && doc.isObject()) {
            m_sceneSettings = UnifiedSceneSettings::fromJson(doc.object());
        } else {
            m_sceneSettings = UnifiedSceneSettings::defaults();
        }
    }

    // 3. Proxy settings (adaptive.json)
    {
        QJsonDocument doc;
        if (readJsonFile(QDir(m_dataDir).filePath(QStringLiteral("adaptive.json")), &doc) && doc.isObject()) {
            m_proxySettings = mh::AdaptiveSettings::fromJson(doc.object());
        } else {
            m_proxySettings = mh::AdaptiveSettings::defaults();
        }
    }

    // 4. Mihomo profiles
    {
        QJsonDocument doc;
        if (readJsonFile(QDir(m_dataDir).filePath(QStringLiteral("profiles.json")), &doc)) {
            if (doc.isArray()) {
                m_profiles = mh::profilesFromJsonArray(doc.array());
            } else if (doc.isObject()) {
                m_profiles = mh::profilesFromJsonArray(doc.object().value(QStringLiteral("profiles")).toArray());
            }
        }
        if (m_selectedProfileId.isEmpty() && !m_profiles.isEmpty()) {
            m_selectedProfileId = m_profiles.first().id;
        }
        if (m_profileModel) {
            m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
        }
        reloadLocalProfilePreview();
    }

    // 5. EasyTier networks
    {
        QJsonDocument doc;
        if (readJsonFile(QDir(m_dataDir).filePath(QStringLiteral("networks.json")), &doc)) {
            if (doc.isArray()) {
                m_networks = et::profilesFromJsonArray(doc.array());
            } else if (doc.isObject()) {
                m_networks = et::profilesFromJsonArray(doc.object().value(QStringLiteral("networks")).toArray());
            }
        }
        if (m_selectedInstanceId.isEmpty() && !m_networks.isEmpty()) {
            m_selectedInstanceId = m_networks.first().instanceId;
        }
        rebuildNetworkModel();
        syncSelectedMeshModels();
    }

    // 6. EasyTier remote config
    {
        QJsonDocument doc;
        const QString primary = QDir(m_dataDir).filePath(QStringLiteral("remote-config.json"));
        const QString compat = QDir(m_dataDir).filePath(QStringLiteral("remote.json"));
        if (readJsonFile(QFileInfo::exists(primary) ? primary : compat, &doc) && doc.isObject()) {
            m_remoteConfig = et::RemoteConfigServerSettings::fromJson(doc.object());
            if (m_remoteConfig.enabled) {
                m_remoteMode = true;
            }
        }
        ensureRemoteMachineId();
    }

    // 7. Compute initial dynamic mesh CIDRs from configured profiles & remote config server
    m_dynamicMeshCidrs = SceneEngine::extractDynamicMeshCidrs(
        m_networks, m_meshRuntimes, m_remoteConfig, m_observedMeshOuterCidrs);

    // 8. Passive legacy plugin files check (no process scan on startup)
    m_legacyDetection = MigrationHelper::detect(m_dataDir, false);
}

void NetController::saveGeneralSettings() const
{
    const QJsonObject obj{
        {QStringLiteral("autoStartSaved"), m_autoStartSaved},
        {QStringLiteral("selectedProfileId"), m_selectedProfileId},
        {QStringLiteral("selectedInstanceId"), m_selectedInstanceId},
        {QStringLiteral("proxySourceMode"), m_proxySourceMode},
        {QStringLiteral("remoteMode"), m_remoteMode},
    };
    writeJsonFile(QDir(m_dataDir).filePath(QStringLiteral("settings.json")), QJsonDocument(obj));
}

void NetController::saveSceneSettingsToDisk() const
{
    writeJsonFile(
        QDir(m_dataDir).filePath(QStringLiteral("scene.json")),
        QJsonDocument(m_sceneSettings.toJson()));
}

void NetController::saveProxySettingsToDisk() const
{
    writeJsonFile(
        QDir(m_dataDir).filePath(QStringLiteral("adaptive.json")),
        QJsonDocument(m_proxySettings.toJson()));
}

void NetController::saveProfilesToDisk() const
{
    writeJsonFile(
        QDir(m_dataDir).filePath(QStringLiteral("profiles.json")),
        QJsonDocument(mh::profilesToJsonArray(m_profiles)));
}

void NetController::saveNetworksToDisk() const
{
    writeJsonFile(
        QDir(m_dataDir).filePath(QStringLiteral("networks.json")),
        QJsonDocument(et::profilesToJsonArray(m_networks)));
}

void NetController::saveRemoteConfigToDisk() const
{
    const QJsonDocument doc(m_remoteConfig.toJson());
    writeJsonFile(QDir(m_dataDir).filePath(QStringLiteral("remote-config.json")), doc);
    writeJsonFile(QDir(m_dataDir).filePath(QStringLiteral("remote.json")), doc);
}

void NetController::ensureRemoteMachineId()
{
    if (m_remoteConfig.machineId.trimmed().isEmpty()) {
        m_remoteConfig.machineId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    if (m_remoteConfig.hostname.trimmed().isEmpty()) {
        m_remoteConfig.hostname = QSysInfo::machineHostName();
    }
}

void NetController::setStatus(const QString& message, bool isError)
{
    m_statusMessage = message;
    m_statusError = isError;
    emit statusChanged();
    appendLogLine(isError ? QStringLiteral("error") : QStringLiteral("info"), QStringLiteral("app"), message);
}

void NetController::appendLogLine(const QString& level, const QString& source, const QString& message)
{
    if (!m_logModel || message.trimmed().isEmpty()) {
        return;
    }
    mh::LogEntry e;
    e.timeText = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    e.level = level;
    e.source = source;
    e.message = message;
    m_logModel->appendLog(e);
}

void NetController::syncNetworkWatcherState()
{
    if (!m_netWatcher) {
        return;
    }
    if (m_sceneSettings.enabled && !m_shuttingDown) {
        if (!m_netWatcher->isRunning()) {
            m_netWatcher->start([this]() {
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (now - m_lastSelfNetMutationMs < 3000) {
                    return;
                }
                QMetaObject::invokeMethod(this, [this]() {
                    scheduleSceneCheck(m_sceneSettings.debounceMs);
                }, Qt::QueuedConnection);
            });
        }
        if (m_scenePeriodicTimer && !m_scenePeriodicTimer->isActive()) {
            m_scenePeriodicTimer->start();
        }
    } else {
        m_netWatcher->stop();
        if (m_scenePeriodicTimer) {
            m_scenePeriodicTimer->stop();
        }
    }
}

void NetController::scheduleSceneCheck(int delayMs)
{
    if (m_shuttingDown || !m_sceneDebounceTimer) {
        return;
    }
    m_sceneDebounceTimer->start(std::clamp(delayMs, 200, 15000));
}

void NetController::evaluateSceneAsync(bool notifyOnChange, bool forceProbe, bool includeWifiSsid)
{
    if (m_shuttingDown) {
        return;
    }
    if (m_sceneEvalInFlight.exchange(true, std::memory_order_acq_rel)) {
        return;
    }

    m_sceneProbing = true;
    emit sceneChanged();

    const UnifiedSceneSettings cfg = m_sceneSettings;
    const bool auditOnly = m_captureAuditMode;
    const QPointer<NetController> self(this);

    enqueueTask([this, self, cfg, notifyOnChange, forceProbe, includeWifiSsid, auditOnly]() {
        const mh::AdaptiveSettings probeCfg = SceneEngine::toProbeAdaptiveSettings(cfg);
        const mh::NetworkEnvironmentSnapshot env = mh::captureNetworkEnvironment(probeCfg, forceProbe, includeWifiSsid);
        const QList<bool> extraHits = SceneEngine::probeExtraTargets(cfg, env);
        const SceneDecision nextDecision = SceneEngine::evaluate(cfg, env, env.probes, extraHits);

        if (!auditOnly) {
            applySceneDecisionOnWorker(nextDecision, notifyOnChange);
        }

        QMetaObject::invokeMethod(this, [self, env, nextDecision]() {
            if (!self) {
                return;
            }
            self->m_lastNetEnv = env;
            self->m_sceneDecision = nextDecision;
            self->m_meshStandby = nextDecision.meshShouldStandby;
            self->m_sceneProbing = false;
            self->m_sceneEvalInFlight.store(false, std::memory_order_release);
            self->rebuildDisplayedProxies();
            emit self->sceneChanged();
            // Pre-fetch gateway/local proxies once after scene settles
            QTimer::singleShot(300, self.data(), [self]() {
                if (self && !self->m_shuttingDown) {
                    self->pollTelemetryAsync(true);
                    if (self->m_window && self->m_window->isVisible()) {
                        self->testConnectivity();
                    }
                }
            });
            // When mesh is active alongside local TUN, run staggered route-sync polls
            // (+5s & +15s) and keep the lightweight 15s background sync timer active
            // while hidden so any STUN/peer WAN IP observed in Meta TUN is immediately excluded.
            if (!nextDecision.meshShouldStandby && self->m_sceneSettings.autoSyncMeshRoutes) {
                QTimer::singleShot(5000, self.data(), [self]() {
                    if (self && !self->m_shuttingDown && !self->m_meshStandby) {
                        self->pollTelemetryAsync(true);
                    }
                });
                QTimer::singleShot(15000, self.data(), [self]() {
                    if (self && !self->m_shuttingDown && !self->m_meshStandby) {
                        self->pollTelemetryAsync(true);
                    }
                });
            }
            if (self->m_bgMeshSyncTimer) {
                const bool needBgSync = !nextDecision.meshShouldStandby
                    && self->m_sceneSettings.autoSyncMeshRoutes
                    && self->m_proxyCoreRunning
                    && (!self->m_window || !self->m_window->isVisible());
                if (needBgSync && !self->m_bgMeshSyncTimer->isActive()) {
                    self->m_bgMeshSyncTimer->start();
                } else if (!needBgSync && self->m_bgMeshSyncTimer->isActive()) {
                    self->m_bgMeshSyncTimer->stop();
                }
            }
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::applySceneDecisionOnWorker(const SceneDecision& decision, bool notifyUser)
{
    const QStringList cidrs = m_sceneSettings.autoSyncMeshRoutes ? m_dynamicMeshCidrs : QStringList{};
    const mh::AdaptiveSettings proxyCfg = m_proxySettings;
    const QString profilePath = activeProfileFilePath();

    // 1. Apply Proxy side
    QString proxyErr;
    const bool proxyOk = applyProxyPlanOnWorker(decision, proxyCfg, cidrs, profilePath, false, &proxyErr);
    if (!proxyOk && !proxyErr.isEmpty()) {
        QMetaObject::invokeMethod(this, [this, proxyErr]() {
            setStatus(proxyErr, true);
        }, Qt::QueuedConnection);
    }

    // 2. Apply Mesh side (zero-MB standby on trusted home/office LAN!)
    if (decision.meshShouldStandby) {
        stopMeshForStandbyOnWorker(notifyUser);
    } else if (decision.meshShouldRun && m_autoStartSaved) {
        bool anyDesired = m_remoteMode && !m_remoteConfig.serverUrl.trimmed().isEmpty();
        if (!anyDesired) {
            for (const et::NetworkProfile& p : m_networks) {
                if (p.desiredEnabled) {
                    anyDesired = true;
                    break;
                }
            }
        }
        if (anyDesired) {
            startMeshInstancesOnWorker();
        }
    }

    if (notifyUser && m_protocol && !decision.sceneLabel.isEmpty()) {
        const QString msg = QStringLiteral("场景切换：%1（代理 %2 / 组网 %3）")
            .arg(decision.sceneLabel, decision.proxyTier,
                decision.meshShouldStandby ? QStringLiteral("待机") : QStringLiteral("运行"));
        QMetaObject::invokeMethod(this, [this, msg]() {
            if (m_protocol) {
                m_protocol->notifyUser(msg);
            }
        }, Qt::QueuedConnection);
    }
}

void NetController::syncDynamicMeshRoutesIfChanged(bool allowReload)
{
    const QStringList nextCidrs = SceneEngine::extractDynamicMeshCidrs(
        m_networks, m_meshRuntimes, m_remoteConfig, m_observedMeshOuterCidrs);
    if (nextCidrs == m_dynamicMeshCidrs) {
        return;
    }
    m_dynamicMeshCidrs = nextCidrs;
    emit sceneChanged();

    if (allowReload && m_sceneSettings.autoSyncMeshRoutes && m_proxyCoreRunning
        && m_dynamicMeshCidrs != m_appliedDynamicMeshCidrs) {
        m_appliedDynamicMeshCidrs = m_dynamicMeshCidrs;
        const SceneDecision decision = m_sceneDecision;
        const mh::AdaptiveSettings proxyCfg = m_proxySettings;
        const QString profilePath = activeProfileFilePath();
        enqueueTask([this, decision, proxyCfg, nextCidrs, profilePath]() {
            QString err;
            applyProxyPlanOnWorker(decision, proxyCfg, nextCidrs, profilePath, true, &err);
        }, false);
    }
}

void NetController::pollTelemetryAsync(bool forceProxyRefresh)
{
    if (m_shuttingDown) {
        return;
    }
    if (m_pollInFlight.exchange(true, std::memory_order_acq_rel)) {
        m_pollQueued.store(true, std::memory_order_release);
        return;
    }

    const int tab = m_activeTab;
    const bool windowVisible = m_window && m_window->isVisible();
    const bool localCoreRunning = m_proxyCoreRunning;
    const QString runtimeKind = m_activeRuntimeKind;
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QString effectiveSrc = m_effectiveProxySource;
    const int tick = ++m_pollCounter;

    const bool needInitialProxies = (effectiveSrc == QLatin1String("gateway") && m_gatewayProxyGroups.isEmpty())
        || (effectiveSrc == QLatin1String("local_live") && m_localLiveProxyGroups.isEmpty());
    const bool wantProxies = forceProxyRefresh || needInitialProxies || ((tab == 0 || tab == 1) && (tick % 5 == 0));
    const bool wantConns = windowVisible && (tab == 0 || tab == 4);
    const bool wantMeshRouteSync = !windowVisible && m_sceneSettings.autoSyncMeshRoutes
        && localCoreRunning && m_meshWorker && m_meshWorker->isWorkerRunning()
        && (forceProxyRefresh || (tick % 10 == 0));
    const bool wantMesh = (windowVisible && (tab == 0 || tab == 2 || tab == 5)) || wantMeshRouteSync;

    const QPointer<NetController> self(this);

    enqueueTask([this, self, localCoreRunning, runtimeKind, gw, effectiveSrc, wantProxies, wantConns, wantMesh]() {
        // 1. Memory telemetry (PrivateWorkingSetSize matches Windows Task Manager)
        const quint64 uiBytes = processPrivateWorkingSetBytes(::GetCurrentProcess());
        const double uiMb = static_cast<double>(uiBytes > 0 ? uiBytes : mh::currentProcessWorkingSetBytes()) / (1024.0 * 1024.0);
        double proxyMb = 0.0;
        if (m_proxyProcess.isRunning()) {
            const quint64 priv = pidPrivateWorkingSetBytes(m_proxyProcess.processId());
            const quint64 bytes = (priv > 0) ? priv : m_proxyProcess.workingSetBytes();
            proxyMb = static_cast<double>(bytes) / (1024.0 * 1024.0);
        }

        // 2. Proxy API polling (non-blocking: /proxies -> /connections -> /configs)
        bool fetchedGwProxies = false;
        mh::ProxySnapshotResult gwProxiesRes;
        bool fetchedLocalProxies = false;
        mh::ProxySnapshotResult localProxiesRes;
        bool fetchedConns = false;
        mh::ConnectionsSnapshotResult connsRes;
        QString connsSourceKey;
        QString remoteModeStr;

        const bool useLocalApi = localCoreRunning && (runtimeKind == QLatin1String("l3_full"));

        if (wantProxies) {
            if (useLocalApi) {
                localProxiesRes = m_proxyApi.getProxies();
                fetchedLocalProxies = true;
            }
            if (gw.valid && (!useLocalApi || effectiveSrc == QLatin1String("gateway"))) {
                mh::MihomoApiClient sideApi;
                sideApi.configure(gw.host, gw.apiPort, gw.secret);
                gwProxiesRes = sideApi.getProxies();
                fetchedGwProxies = true;
            }
        }

        if (wantConns || (wantMesh && localCoreRunning && m_sceneSettings.autoSyncMeshRoutes)) {
            if (localCoreRunning) {
                connsRes = m_proxyApi.getConnections();
                fetchedConns = true;
                connsSourceKey = QStringLiteral("local");
                if (wantConns) {
                    QString m;
                    if (m_proxyApi.getMode(&m)) {
                        remoteModeStr = m;
                    }
                }
            } else if (gw.valid && wantConns) {
                mh::MihomoApiClient sideApi;
                sideApi.configure(gw.host, gw.apiPort, gw.secret);
                connsRes = sideApi.getConnections();
                fetchedConns = true;
                connsSourceKey = QStringLiteral("gw:%1:%2").arg(gw.host).arg(gw.apiPort);
                QString m;
                if (sideApi.getMode(&m)) {
                    remoteModeStr = m;
                }
            }
        }

        // 3. Mesh worker telemetry (only when worker is already running — never lazy-start on poll!)
        bool meshRunning = false;
        qint64 meshPid = 0;
        double meshMb = 0.0;
        bool meshFfi = false;
        QString meshErr;
        bool meshRemoteConn = false;
        QMap<QString, et::NetworkRuntimeInfo> meshRuntimes;
        bool fetchedMesh = false;

        if (m_meshWorker) {
            meshRunning = m_meshWorker->isWorkerRunning();
            meshPid = m_meshWorker->workerPid();
            meshMb = m_meshWorker->workerMemoryMb();
            if (meshRunning && meshPid > 0) {
                const quint64 meshPriv = pidPrivateWorkingSetBytes(static_cast<quint32>(meshPid));
                if (meshPriv > 0) {
                    meshMb = static_cast<double>(meshPriv) / (1024.0 * 1024.0);
                }
            }
            meshFfi = m_meshWorker->ffiLoaded();
            meshErr = m_meshWorker->loadError();
            if (meshRunning && wantMesh) {
                const QMap<QString, QString> jsonMap = m_meshWorker->collectNetworkInfosJson();
                for (auto it = jsonMap.constBegin(); it != jsonMap.constEnd(); ++it) {
                    meshRuntimes.insert(it.key(), et::parseRunningInfoJson(it.key(), it.value()));
                }
                meshRemoteConn = m_meshWorker->isConfigServerConnected();
                fetchedMesh = true;
            }
        }

        QMetaObject::invokeMethod(this, [self, uiMb, proxyMb,
            fetchedGwProxies, gwProxiesRes, gw,
            fetchedLocalProxies, localProxiesRes,
            fetchedConns, wantConns, connsRes, connsSourceKey, remoteModeStr,
            fetchedMesh, meshRuntimes, meshRunning, meshPid, meshMb, meshFfi, meshErr, meshRemoteConn]() {
            if (!self) {
                return;
            }

            self->m_uiMemoryMb = uiMb;
            self->m_proxyMemoryMb = proxyMb;
            if (!fetchedMesh) {
                self->m_meshMemoryMb = meshMb;
                self->m_meshWorkerRunning = meshRunning;
                self->m_meshWorkerPid = meshPid;
            }

            bool proxiesUpdated = false;
            if (fetchedLocalProxies && localProxiesRes.ok) {
                self->m_localLiveProxyGroups = localProxiesRes.groups;
                self->m_proxyControlUnauthorized = false;
                self->m_proxyApiError.clear();
                proxiesUpdated = true;
            }
            if (fetchedGwProxies) {
                if (gwProxiesRes.ok) {
                    self->m_gatewayProxyGroups = gwProxiesRes.groups;
                    self->m_proxyControlUnauthorized = false;
                    self->m_proxyApiError.clear();
                    proxiesUpdated = true;
                } else if (gwProxiesRes.statusCode == 401 || gwProxiesRes.statusCode == 403) {
                    self->m_proxyControlUnauthorized = true;
                    self->m_proxyApiError = QStringLiteral("旁路由 %1:%2 API 需要密钥 (HTTP %3)，请前往「工具 -> 场景与锚点」填写 API Secret")
                        .arg(gw.host).arg(gw.apiPort).arg(gwProxiesRes.statusCode);
                    proxiesUpdated = true;
                } else if (!gwProxiesRes.error.isEmpty()) {
                    self->m_proxyControlUnauthorized = false;
                    self->m_proxyApiError = QStringLiteral("旁路由 %1:%2 连接失败: %3")
                        .arg(gw.host).arg(gw.apiPort).arg(gwProxiesRes.error);
                    proxiesUpdated = true;
                }
            }
            if (proxiesUpdated) {
                self->rebuildDisplayedProxies();
            }

            bool observedOuterUpdated = false;
            if (fetchedConns && connsRes.ok) {
                if (!connsRes.observedMeshOuterIps.isEmpty() && connsSourceKey == QLatin1String("local")) {
                    QStringList mergedOuter = self->m_observedMeshOuterCidrs;
                    mergedOuter.append(connsRes.observedMeshOuterIps);
                    const QStringList normalized = SceneEngine::normalizeOuterIpv4Cidrs(mergedOuter, 32);
                    if (normalized != self->m_observedMeshOuterCidrs) {
                        self->m_observedMeshOuterCidrs = normalized;
                        observedOuterUpdated = true;
                    }
                }
                if (wantConns) {
                    self->m_allConnections = connsRes.connections;
                    self->rebuildFilteredConnections();
                    self->m_totalUpBytes = connsRes.totalUploadBytes;
                    self->m_totalDownBytes = connsRes.totalDownloadBytes;

                    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
                    if (self->m_prevSampleEpochMs > 0
                        && self->m_prevSampleSourceKey == connsSourceKey
                        && (nowMs - self->m_prevSampleEpochMs) >= 200
                        && connsRes.totalUploadBytes >= self->m_prevSampleUpTotal
                        && connsRes.totalDownloadBytes >= self->m_prevSampleDownTotal) {
                        const double dt = static_cast<double>(nowMs - self->m_prevSampleEpochMs) / 1000.0;
                        self->m_lastUpSpeed = static_cast<quint64>(
                            static_cast<double>(connsRes.totalUploadBytes - self->m_prevSampleUpTotal) / dt);
                        self->m_lastDownSpeed = static_cast<quint64>(
                            static_cast<double>(connsRes.totalDownloadBytes - self->m_prevSampleDownTotal) / dt);
                    } else {
                        self->m_lastUpSpeed = 0;
                        self->m_lastDownSpeed = 0;
                    }
                    self->m_prevSampleUpTotal = connsRes.totalUploadBytes;
                    self->m_prevSampleDownTotal = connsRes.totalDownloadBytes;
                    self->m_prevSampleEpochMs = nowMs;
                    self->m_prevSampleSourceKey = connsSourceKey;

                    self->m_upHistory.append(static_cast<double>(self->m_lastUpSpeed));
                    self->m_downHistory.append(static_cast<double>(self->m_lastDownSpeed));
                    while (self->m_upHistory.size() > 30) {
                        self->m_upHistory.removeFirst();
                    }
                    while (self->m_downHistory.size() > 30) {
                        self->m_downHistory.removeFirst();
                    }
                    emit self->connectionsChanged();
                }
            }

            if (!remoteModeStr.isEmpty() && self->m_proxySettings.proxyMode != remoteModeStr) {
                self->m_proxySettings.proxyMode = remoteModeStr;
                emit self->proxyRuntimeChanged();
            }

            if (fetchedMesh) {
                self->applyMeshRuntimeSnapshot(
                    meshRuntimes, meshRunning, meshPid, meshMb, meshFfi, meshErr, meshRemoteConn);
            } else {
                if (observedOuterUpdated) {
                    self->syncDynamicMeshRoutesIfChanged(true);
                }
                emit self->telemetryChanged();
            }

            self->m_pollInFlight.store(false, std::memory_order_release);
            if (self->m_pollQueued.exchange(false, std::memory_order_acq_rel)) {
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::saveSceneSettings(const QVariantMap& cfg)
{
    m_sceneSettings = UnifiedSceneSettings::fromVariantMap(cfg);
    saveSceneSettingsToDisk();
    syncNetworkWatcherState();
    emit sceneChanged();
    setStatus(QStringLiteral("已保存统一智能场景配置"), false);
    if (m_sceneSettings.enabled) {
        triggerSceneCheckNow(true);
    }
}

void NetController::setSceneOverride(const QString& mode)
{
    const QString norm = mode.trimmed().toLower();
    if (norm != QLatin1String("auto") && norm != QLatin1String("proxy_only")
        && norm != QLatin1String("mesh_only") && norm != QLatin1String("standby")) {
        return;
    }
    m_sceneSettings.globalOverride = norm;
    saveSceneSettingsToDisk();
    emit sceneChanged();
    triggerSceneCheckNow(true);
}

void NetController::setAutoSyncMeshRoutes(bool enabled)
{
    if (m_sceneSettings.autoSyncMeshRoutes == enabled) {
        return;
    }
    m_sceneSettings.autoSyncMeshRoutes = enabled;
    saveSceneSettingsToDisk();
    emit sceneChanged();
    setStatus(enabled ? QStringLiteral("已开启 EasyTier 路由防冲突自动同步") : QStringLiteral("已关闭路由自动同步"), false);
    if (enabled && m_proxyCoreRunning) {
        restartProxyCore();
    }
}

void NetController::triggerSceneCheckNow(bool forceProbe)
{
    const bool includeWifiSsid = forceProbe
        && m_window && m_window->isVisible()
        && m_activeTab == 5
        && m_toolsSubpage == QLatin1String("scene");
    evaluateSceneAsync(false, forceProbe, includeWifiSsid);
}

void NetController::addTrustedGatewayMac(const QString& mac)
{
    const QString norm = et::normalizeMacAddress(mac);
    if (norm.isEmpty()) {
        return;
    }
    if (!m_sceneSettings.trustedGatewayMacs.contains(norm, Qt::CaseInsensitive)) {
        m_sceneSettings.trustedGatewayMacs.append(norm);
        saveSceneSettingsToDisk();
        emit sceneChanged();
        setStatus(QStringLiteral("已添加信任网关 MAC: %1").arg(norm), false);
        triggerSceneCheckNow(true);
    }
}

void NetController::addTrustedSsid(const QString& ssid)
{
    const QString clean = ssid.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    if (!m_sceneSettings.trustedSsids.contains(clean, Qt::CaseInsensitive)) {
        m_sceneSettings.trustedSsids.append(clean);
        saveSceneSettingsToDisk();
        emit sceneChanged();
        setStatus(QStringLiteral("已添加信任 Wi-Fi: %1").arg(clean), false);
        triggerSceneCheckNow(true);
    }
}

void NetController::detectLegacyPluginsNow(bool checkProcesses)
{
    const QString dir = m_dataDir;
    const QPointer<NetController> self(this);
    enqueueTask([this, self, dir, checkProcesses]() {
        const LegacyDataDetection det = MigrationHelper::detect(dir, checkProcesses);
        QMetaObject::invokeMethod(this, [self, det]() {
            if (!self) {
                return;
            }
            self->m_legacyDetection = det;
            emit self->legacyChanged();
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::importLegacyPluginData(bool overwriteExisting)
{
    const QString dir = m_dataDir;
    const QPointer<NetController> self(this);
    enqueueTask([this, self, dir, overwriteExisting]() {
        const MigrationReport report = MigrationHelper::migrate(dir, overwriteExisting);
        const LegacyDataDetection det = MigrationHelper::detect(dir, true);
        QMetaObject::invokeMethod(this, [self, report, det]() {
            if (!self) {
                return;
            }
            self->m_legacyDetection = det;
            self->loadAllState();
            emit self->legacyChanged();
            emit self->sceneChanged();
            emit self->profilesChanged();
            emit self->proxySettingsChanged();
            emit self->meshListChanged();
            emit self->meshSelectionChanged();
            emit self->remoteStateChanged();
            emit self->legacyMigrationCompleted(report.toVariantMap());
            self->setStatus(report.summary.isEmpty() ? QStringLiteral("旧版数据导入完成") : report.summary, !report.ok);
            if (report.ok && report.anythingMigrated) {
                self->triggerSceneCheckNow(true);
            }
        }, Qt::QueuedConnection);
    });
}

// ---------------------------------------------------------------------------
// WinShun JSON-RPC Protocol Handlers
// ---------------------------------------------------------------------------

void NetController::handleMessage(const QJsonValue& id, const QString& method, const QJsonObject& params, bool hasId)
{
    if (method == QLatin1String("initialize")) {
        handleInitialize(id, params, hasId);
    } else if (method == QLatin1String("query")) {
        handleQuery(id, params, hasId);
    } else if (method == QLatin1String("action")) {
        handleAction(id, params, hasId);
    } else if (method == QLatin1String("trayMenu")) {
        handleTrayMenu(id, hasId);
    } else if (method == QLatin1String("menu")) {
        handleMenu(params);
    } else if (method == QLatin1String("showSettings")) {
        showWindow();
        if (hasId && m_protocol) {
            m_protocol->respond(id, QJsonObject{});
        }
    } else if (method == QLatin1String("settingsChanged")) {
        handleSettingsChanged(params);
    } else if (method == QLatin1String("appearance")) {
        handleAppearance(params);
    } else if (method == QLatin1String("cancel")) {
        if (hasId && m_protocol) {
            m_protocol->respond(id, QJsonObject{});
        }
    } else if (method == QLatin1String("shutdown")) {
        handleShutdown(id, hasId);
    } else if (hasId && m_protocol) {
        m_protocol->respondError(id, -32601, QStringLiteral("Unknown method: %1").arg(method));
    }
}

void NetController::handleInitialize(const QJsonValue& id, const QJsonObject& params, bool hasId)
{
    const QString locale = params.value(QStringLiteral("locale")).toString();
    const QString themeName = params.value(QStringLiteral("theme")).toString();
    const QJsonObject appearance = params.value(QStringLiteral("appearance")).toObject();
    m_theme->updateFromAppearance(locale, themeName, appearance);

    const QJsonObject hostSettings = params.value(QStringLiteral("settings")).toObject();
    if (hostSettings.contains(QStringLiteral("autoStartSaved"))) {
        m_autoStartSaved = hostSettings.value(QStringLiteral("autoStartSaved")).toBool(m_autoStartSaved);
    }
    if (hostSettings.contains(QStringLiteral("autoStartAdaptive"))) {
        m_sceneSettings.enabled = hostSettings.value(QStringLiteral("autoStartAdaptive")).toBool(m_sceneSettings.enabled);
    }
    if (hostSettings.contains(QStringLiteral("autoSyncMeshRoutes"))) {
        m_sceneSettings.autoSyncMeshRoutes = hostSettings.value(QStringLiteral("autoSyncMeshRoutes")).toBool(m_sceneSettings.autoSyncMeshRoutes);
    }

    m_initialized = true;

    if (hasId && m_protocol) {
        m_protocol->respond(id, QJsonObject{
            {QStringLiteral("protocol"), 1},
            {QStringLiteral("ok"), true},
            {QStringLiteral("version"), appVersion()},
            {QStringLiteral("capabilities"), QJsonObject{
                {QStringLiteral("trayMenu"), true},
                {QStringLiteral("settings"), true},
            }},
        });
    }

    // Non-blocking background version query & scene evaluation
    const QPointer<NetController> self(this);
    if (m_proxyProcess.executableExists()) {
        enqueueTask([this, self]() {
            const QString ver = m_proxyProcess.queryCoreVersion();
            if (!ver.isEmpty()) {
                QMetaObject::invokeMethod(this, [self, ver]() {
                    if (self) {
                        self->m_proxyCoreVersion = ver;
                        emit self->proxyRuntimeChanged();
                    }
                }, Qt::QueuedConnection);
            }
        }, false);
    }

    syncNetworkWatcherState();
    if (m_sceneSettings.enabled) {
        QTimer::singleShot(250, this, [this]() {
            if (!m_shuttingDown) {
                evaluateSceneAsync(false, true);
            }
        });
    }
}

QJsonArray NetController::buildQueryItems(const QString& command, const QString& text, int limit) const
{
    QJsonArray items;
    const QString q = text.trimmed().toLower();
    const QString cmd = command.trimmed().toLower();
    const int cap = std::clamp(limit > 0 ? limit : 12, 1, 30);

    auto pushItem = [&](const QString& id, const QString& title, const QString& subtitle, const QString& actionId) {
        if (items.size() >= cap) {
            return;
        }
        if (!q.isEmpty() && !title.toLower().contains(q) && !subtitle.toLower().contains(q) && !id.toLower().contains(q)) {
            return;
        }
        QJsonArray actions;
        actions.append(QJsonObject{
            {QStringLiteral("id"), actionId},
            {QStringLiteral("title"), QStringLiteral("执行")},
            {QStringLiteral("default"), true},
        });
        actions.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("open-panel")},
            {QStringLiteral("title"), QStringLiteral("打开面板")},
        });
        items.append(QJsonObject{
            {QStringLiteral("id"), id},
            {QStringLiteral("title"), title},
            {QStringLiteral("subtitle"), subtitle},
            {QStringLiteral("actions"), actions},
        });
    };

    const QString summarySubtitle = QStringLiteral("场景: %1 · 代理: %2 · 组网: %3/%4 运行")
        .arg(sceneLabel(), proxyTierLabel())
        .arg(meshRunningCount()).arg(meshTotalCount());

    if (cmd == QLatin1String("px") || cmd == QLatin1String("proxy") || cmd == QLatin1String("mihomo")) {
        pushItem(QStringLiteral("px-open"),
            QStringLiteral("智能代理 · %1 (%2)").arg(proxyTierLabel(), activeProxyNode()),
            summarySubtitle,
            QStringLiteral("open-proxies"));
        pushItem(QStringLiteral("px-mode-rule"),
            QStringLiteral("代理模式: 规则 Rule%1").arg(proxyOutboundMode() == QLatin1String("rule") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("按分流规则路由流量"),
            QStringLiteral("mode:rule"));
        pushItem(QStringLiteral("px-mode-global"),
            QStringLiteral("代理模式: 全局 Global%1").arg(proxyOutboundMode() == QLatin1String("global") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("全部流量走代理出口"),
            QStringLiteral("mode:global"));
        pushItem(QStringLiteral("px-mode-direct"),
            QStringLiteral("代理模式: 直连 Direct%1").arg(proxyOutboundMode() == QLatin1String("direct") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("全部流量直连"),
            QStringLiteral("mode:direct"));
        for (const mh::ProxyGroupInfo& g : m_proxyGroups) {
            pushItem(QStringLiteral("px-grp-") + g.name,
                QStringLiteral("代理组: %1 -> %2").arg(g.name, g.current),
                QStringLiteral("%1 · %2 个节点").arg(g.type).arg(g.nodes.size()),
                QStringLiteral("open-group:") + g.name);
        }
    } else if (cmd == QLatin1String("et") || cmd == QLatin1String("easytier") || cmd == QLatin1String("mesh")) {
        pushItem(QStringLiteral("et-open"),
            QStringLiteral("异地组网 · %1/%2 运行中").arg(meshRunningCount()).arg(meshTotalCount()),
            m_meshStandby ? QStringLiteral("当前内网场景自动待机（内存 0 MB）") : summarySubtitle,
            QStringLiteral("open-mesh"));
        for (const et::NetworkProfile& p : m_networks) {
            const bool running = isNetworkRunning(p);
            pushItem(QStringLiteral("et-inst-") + p.instanceId,
                QStringLiteral("%1 (%2)").arg(p.instanceName, running ? QStringLiteral("运行中") : QStringLiteral("已停止")),
                QStringLiteral("网络: %1 · 点击%2").arg(p.networkName, running ? QStringLiteral("停止") : QStringLiteral("启动")),
                (running ? QStringLiteral("mesh-stop:") : QStringLiteral("mesh-start:")) + p.instanceId);
        }
        pushItem(QStringLiteral("et-start-all"), QStringLiteral("启动全部组网实例"), QStringLiteral("拉起 EasyTierWorker 子进程"), QStringLiteral("mesh-start-all"));
        pushItem(QStringLiteral("et-stop-all"), QStringLiteral("停止全部组网并释放内存"), QStringLiteral("退出 EasyTierWorker 子进程（0 MB）"), QStringLiteral("mesh-stop-all"));
    } else {
        pushItem(QStringLiteral("net-dashboard"),
            QStringLiteral("Win顺 智能网络 · %1").arg(sceneLabel()),
            summarySubtitle,
            QStringLiteral("open-panel"));
        pushItem(QStringLiteral("net-override-auto"),
            QStringLiteral("场景策略: 全自动协同%1").arg(sceneOverride() == QLatin1String("auto") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("按物理网段与锚点自动编排代理与组网"),
            QStringLiteral("override:auto"));
        pushItem(QStringLiteral("net-override-proxy"),
            QStringLiteral("场景策略: 强制仅代理%1").arg(sceneOverride() == QLatin1String("proxy_only") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("强制本机 Mihomo 运行，组网待机"),
            QStringLiteral("override:proxy_only"));
        pushItem(QStringLiteral("net-override-mesh"),
            QStringLiteral("场景策略: 强制仅组网%1").arg(sceneOverride() == QLatin1String("mesh_only") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("强制 EasyTier 运行，代理待机"),
            QStringLiteral("override:mesh_only"));
        pushItem(QStringLiteral("net-override-standby"),
            QStringLiteral("场景策略: 双引擎待机%1").arg(sceneOverride() == QLatin1String("standby") ? QStringLiteral(" ✓") : QString()),
            QStringLiteral("双子进程退出，核心内存归 0 MB"),
            QStringLiteral("override:standby"));
        pushItem(QStringLiteral("net-recheck"),
            QStringLiteral("立即重测网络场景"),
            QStringLiteral("探测物理网卡与家/公司旁路由锚点"),
            QStringLiteral("recheck-scene"));
        pushItem(QStringLiteral("net-dns"),
            QStringLiteral("刷新 Windows DNS 缓存"),
            QStringLiteral("清理 Fake-IP / 系统解析残留"),
            QStringLiteral("flush-dns"));
    }

    return items;
}

void NetController::handleQuery(const QJsonValue& id, const QJsonObject& params, bool hasId)
{
    const QString command = params.value(QStringLiteral("command")).toString();
    const QString text = params.value(QStringLiteral("text")).toString();
    const int limit = params.value(QStringLiteral("limit")).toInt(12);
    const QJsonArray items = buildQueryItems(command, text, limit);
    if (hasId && m_protocol) {
        m_protocol->respond(id, QJsonObject{{QStringLiteral("items"), items}});
    }
}

void NetController::handleAction(const QJsonValue& id, const QJsonObject& params, bool hasId)
{
    const QString actionId = params.value(QStringLiteral("actionId")).toString(
        params.value(QStringLiteral("action")).toString());
    const QString itemId = params.value(QStringLiteral("itemId")).toString();

    if (actionId == QLatin1String("open-panel") || actionId == QLatin1String("default")) {
        if (itemId.startsWith(QLatin1String("px-"))) {
            openPage(1);
        } else if (itemId.startsWith(QLatin1String("et-"))) {
            openPage(2);
        } else {
            openPage(0);
        }
        showWindow();
    } else if (actionId == QLatin1String("open-proxies")) {
        openPage(1);
        showWindow();
    } else if (actionId == QLatin1String("open-mesh")) {
        openPage(2);
        showWindow();
    } else if (actionId.startsWith(QLatin1String("open-group:"))) {
        const QString grp = actionId.mid(11);
        selectProxyGroup(grp);
        openPage(1);
        showWindow();
    } else if (actionId.startsWith(QLatin1String("mode:"))) {
        setProxyOutboundMode(actionId.mid(5));
    } else if (actionId.startsWith(QLatin1String("override:"))) {
        setSceneOverride(actionId.mid(9));
    } else if (actionId.startsWith(QLatin1String("mesh-start:"))) {
        toggleNetwork(actionId.mid(11), true);
    } else if (actionId.startsWith(QLatin1String("mesh-stop:"))) {
        toggleNetwork(actionId.mid(10), false);
    } else if (actionId == QLatin1String("mesh-start-all")) {
        startAllNetworks();
    } else if (actionId == QLatin1String("mesh-stop-all")) {
        stopAllNetworks();
    } else if (actionId == QLatin1String("recheck-scene")) {
        triggerSceneCheckNow(true);
    } else if (actionId == QLatin1String("flush-dns")) {
        flushDnsCache();
    } else {
        showWindow();
    }

    if (hasId && m_protocol) {
        m_protocol->respond(id, QJsonObject{{QStringLiteral("ok"), true}});
    }
}

void NetController::handleTrayMenu(const QJsonValue& id, bool hasId)
{
    QJsonArray items;
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("hdr-status")},
        {QStringLiteral("label"), QStringLiteral("场景: %1 · 代理 %2 · 组网 %3/%4")
            .arg(sceneLabel(), proxyTierLabel()).arg(meshRunningCount()).arg(meshTotalCount())},
        {QStringLiteral("enabled"), false},
    });
    items.append(QJsonObject{{QStringLiteral("separator"), true}});

    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("mode:rule")},
        {QStringLiteral("label"), QStringLiteral("代理模式: 规则 (Rule)")},
        {QStringLiteral("checked"), proxyOutboundMode() == QLatin1String("rule")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("mode:global")},
        {QStringLiteral("label"), QStringLiteral("代理模式: 全局 (Global)")},
        {QStringLiteral("checked"), proxyOutboundMode() == QLatin1String("global")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("mode:direct")},
        {QStringLiteral("label"), QStringLiteral("代理模式: 直连 (Direct)")},
        {QStringLiteral("checked"), proxyOutboundMode() == QLatin1String("direct")},
    });
    items.append(QJsonObject{{QStringLiteral("separator"), true}});

    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("override:auto")},
        {QStringLiteral("label"), QStringLiteral("场景: 全自动协同")},
        {QStringLiteral("checked"), sceneOverride() == QLatin1String("auto")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("override:proxy_only")},
        {QStringLiteral("label"), QStringLiteral("场景: 仅代理")},
        {QStringLiteral("checked"), sceneOverride() == QLatin1String("proxy_only")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("override:mesh_only")},
        {QStringLiteral("label"), QStringLiteral("场景: 仅组网")},
        {QStringLiteral("checked"), sceneOverride() == QLatin1String("mesh_only")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("override:standby")},
        {QStringLiteral("label"), QStringLiteral("场景: 双引擎待机 (0 MB)")},
        {QStringLiteral("checked"), sceneOverride() == QLatin1String("standby")},
    });
    items.append(QJsonObject{{QStringLiteral("separator"), true}});

    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("recheck-scene")},
        {QStringLiteral("label"), QStringLiteral("立即重测网络场景")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("flush-dns")},
        {QStringLiteral("label"), QStringLiteral("刷新 DNS 缓存")},
    });
    items.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("open-panel")},
        {QStringLiteral("label"), QStringLiteral("打开 Win顺 智能网络面板")},
    });

    if (hasId && m_protocol) {
        m_protocol->respond(id, QJsonObject{{QStringLiteral("items"), items}});
    }
}

void NetController::handleMenu(const QJsonObject& params)
{
    const QString menuId = params.value(QStringLiteral("id")).toString();
    if (menuId == QLatin1String("open-panel")) {
        showWindow();
    } else if (menuId.startsWith(QLatin1String("mode:"))) {
        setProxyOutboundMode(menuId.mid(5));
    } else if (menuId.startsWith(QLatin1String("override:"))) {
        setSceneOverride(menuId.mid(9));
    } else if (menuId == QLatin1String("recheck-scene")) {
        triggerSceneCheckNow(true);
    } else if (menuId == QLatin1String("flush-dns")) {
        flushDnsCache();
    }
}

void NetController::handleSettingsChanged(const QJsonObject& params)
{
    const QJsonObject settings = params.value(QStringLiteral("settings")).toObject();
    if (settings.contains(QStringLiteral("autoStartSaved"))) {
        setAutoStartSaved(settings.value(QStringLiteral("autoStartSaved")).toBool(m_autoStartSaved));
    }
    if (settings.contains(QStringLiteral("autoSyncMeshRoutes"))) {
        setAutoSyncMeshRoutes(settings.value(QStringLiteral("autoSyncMeshRoutes")).toBool(m_sceneSettings.autoSyncMeshRoutes));
    }
}

void NetController::handleAppearance(const QJsonObject& params)
{
    const QString locale = params.value(QStringLiteral("locale")).toString();
    const QString themeName = params.value(QStringLiteral("theme")).toString();
    const QJsonObject app = params.contains(QStringLiteral("appearance"))
        ? params.value(QStringLiteral("appearance")).toObject()
        : params;
    m_theme->updateFromAppearance(locale, themeName, app);
}

void NetController::handleShutdown(const QJsonValue& id, bool hasId)
{
    beginShutdown();
    if (hasId && m_protocol) {
        m_protocol->respond(id, QJsonObject{});
    }
    QCoreApplication::quit();
}

} // namespace net
