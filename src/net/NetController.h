#pragma once

#include "easytier/EasyTierModels.h"
#include "easytier/EventListModel.h"
#include "easytier/NetworkListModel.h"
#include "easytier/PeerListModel.h"
#include "mihomo/LanDetector.h"
#include "mihomo/MihomoApiClient.h"
#include "mihomo/MihomoModels.h"
#include "mihomo/MihomoProcess.h"
#include "mihomo/ProxyModels.h"
#include "net/EasyTierWorkerClient.h"
#include "net/MigrationHelper.h"
#include "net/SceneEngine.h"
#include "net/UnifiedTheme.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

class QFileSystemWatcher;
class QQmlApplicationEngine;
class QQuickWindow;
class QTimer;

namespace net {

class Protocol;

class NetController : public QObject {
    Q_OBJECT

    // Global & Shell
    Q_PROPERTY(net::UnifiedTheme* theme READ theme CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(bool isElevated READ isElevated CONSTANT)
    Q_PROPERTY(bool hardwareAccelerated READ hardwareAccelerated CONSTANT)
    Q_PROPERTY(bool standaloneMode READ standaloneMode CONSTANT)
    Q_PROPERTY(bool shuttingDown READ shuttingDown NOTIFY shuttingDownChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(bool statusError READ statusError NOTIFY statusChanged)
    Q_PROPERTY(bool dialogOpen READ dialogOpen WRITE setDialogOpen NOTIFY dialogOpenChanged)
    Q_PROPERTY(int activeTab READ activeTab WRITE setActiveTab NOTIFY activeTabChanged)
    Q_PROPERTY(QString toolsSubpage READ toolsSubpage WRITE setToolsSubpage NOTIFY toolsSubpageChanged)
    Q_PROPERTY(int meshSubtab READ meshSubtab WRITE setMeshSubtab NOTIFY meshSubtabChanged)
    Q_PROPERTY(QString dataDirPath READ dataDirPath NOTIFY settingsChanged)

    // Unified Scene & Synergy
    Q_PROPERTY(QVariantMap sceneSettings READ sceneSettings NOTIFY sceneChanged)
    Q_PROPERTY(QString sceneName READ sceneName NOTIFY sceneChanged)
    Q_PROPERTY(QString sceneLabel READ sceneLabel NOTIFY sceneChanged)
    Q_PROPERTY(QString sceneReason READ sceneReason NOTIFY sceneChanged)
    Q_PROPERTY(QString matchedGatewayHost READ matchedGatewayHost NOTIFY sceneChanged)
    Q_PROPERTY(QString sceneOverride READ sceneOverride NOTIFY sceneChanged)
    Q_PROPERTY(bool sceneProbing READ sceneProbing NOTIFY sceneChanged)
    Q_PROPERTY(bool autoSyncMeshRoutes READ autoSyncMeshRoutes NOTIFY sceneChanged)
    Q_PROPERTY(QStringList dynamicMeshCidrs READ dynamicMeshCidrs NOTIFY sceneChanged)
    Q_PROPERTY(QVariantMap detectedNetworkInfo READ detectedNetworkInfo NOTIFY sceneChanged)
    Q_PROPERTY(QVariantList anchorProbeResults READ anchorProbeResults NOTIFY sceneChanged)
    Q_PROPERTY(QVariantMap legacyDetection READ legacyDetection NOTIFY legacyChanged)
    Q_PROPERTY(double uiMemoryMb READ uiMemoryMb NOTIFY telemetryChanged)
    Q_PROPERTY(double proxyMemoryMb READ proxyMemoryMb NOTIFY telemetryChanged)
    Q_PROPERTY(double meshMemoryMb READ meshMemoryMb NOTIFY telemetryChanged)
    Q_PROPERTY(double totalMemoryMb READ totalMemoryMb NOTIFY telemetryChanged)
    Q_PROPERTY(bool proxyProcessRunning READ proxyProcessRunning NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(qint64 proxyProcessPid READ proxyProcessPid NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(bool meshWorkerRunning READ meshWorkerRunning NOTIFY meshRuntimeChanged)
    Q_PROPERTY(qint64 meshWorkerPid READ meshWorkerPid NOTIFY meshRuntimeChanged)

    // Proxy (Mihomo)
    Q_PROPERTY(mh::ProfileListModel* profileModel READ profileModel CONSTANT)
    Q_PROPERTY(mh::ProxyGroupListModel* proxyGroupModel READ proxyGroupModel CONSTANT)
    Q_PROPERTY(mh::ProxyNodeListModel* proxyNodeModel READ proxyNodeModel CONSTANT)
    Q_PROPERTY(mh::ConnectionListModel* connectionModel READ connectionModel CONSTANT)
    Q_PROPERTY(mh::LogListModel* logModel READ logModel CONSTANT)
    Q_PROPERTY(bool proxyRunning READ proxyRunning NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(QString proxyTier READ proxyTier NOTIFY sceneChanged)
    Q_PROPERTY(QString proxyTierLabel READ proxyTierLabel NOTIFY sceneChanged)
    Q_PROPERTY(QString proxyCoreVersion READ proxyCoreVersion NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(bool proxyCoreExists READ proxyCoreExists NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(QString proxyOutboundMode READ proxyOutboundMode NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(bool systemProxyEnabled READ systemProxyEnabled NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(bool tunEnabled READ tunEnabled NOTIFY proxyRuntimeChanged)
    Q_PROPERTY(QString activeProfileId READ activeProfileId NOTIFY profilesChanged)
    Q_PROPERTY(QString activeProfileName READ activeProfileName NOTIFY profilesChanged)
    Q_PROPERTY(QString activeProxyNode READ activeProxyNode NOTIFY proxiesChanged)
    Q_PROPERTY(int activeProxyDelayMs READ activeProxyDelayMs NOTIFY proxiesChanged)
    Q_PROPERTY(QString selectedProxyGroup READ selectedProxyGroup NOTIFY proxiesChanged)
    Q_PROPERTY(QString proxySourceMode READ proxySourceMode NOTIFY proxiesChanged)
    Q_PROPERTY(QString effectiveProxySource READ effectiveProxySource NOTIFY proxiesChanged)
    Q_PROPERTY(QString proxySourceLabel READ proxySourceLabel NOTIFY proxiesChanged)
    Q_PROPERTY(bool proxyControlUnauthorized READ proxyControlUnauthorized NOTIFY proxiesChanged)
    Q_PROPERTY(QString proxyApiError READ proxyApiError NOTIFY proxiesChanged)
    Q_PROPERTY(bool proxyInteractive READ proxyInteractive NOTIFY proxiesChanged)
    Q_PROPERTY(bool hasGatewaySource READ hasGatewaySource NOTIFY proxiesChanged)
    Q_PROPERTY(QString gatewaySourceLabel READ gatewaySourceLabel NOTIFY proxiesChanged)
    Q_PROPERTY(QString localSourceLabel READ localSourceLabel NOTIFY proxiesChanged)
    Q_PROPERTY(QString proxyUptimeText READ proxyUptimeText NOTIFY telemetryChanged)
    Q_PROPERTY(QString upSpeedText READ upSpeedText NOTIFY telemetryChanged)
    Q_PROPERTY(QString downSpeedText READ downSpeedText NOTIFY telemetryChanged)
    Q_PROPERTY(QString totalUpText READ totalUpText NOTIFY telemetryChanged)
    Q_PROPERTY(QString totalDownText READ totalDownText NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList upHistory READ upHistory NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList downHistory READ downHistory NOTIFY telemetryChanged)
    Q_PROPERTY(int googleDelayMs READ googleDelayMs NOTIFY healthChanged)
    Q_PROPERTY(int githubDelayMs READ githubDelayMs NOTIFY healthChanged)
    Q_PROPERTY(QString lanIpText READ lanIpText NOTIFY sceneChanged)
    Q_PROPERTY(QString gatewayIpText READ gatewayIpText NOTIFY sceneChanged)
    Q_PROPERTY(QVariantMap proxySettings READ proxySettings NOTIFY proxySettingsChanged)
    Q_PROPERTY(int proxyConnectionsCount READ proxyConnectionsCount NOTIFY connectionsChanged)
    Q_PROPERTY(QString connectionFilter READ connectionFilter WRITE setConnectionFilter NOTIFY connectionsChanged)
    Q_PROPERTY(QVariantList proxyGroupsSummary READ proxyGroupsSummary NOTIFY proxiesChanged)

    // Mesh (EasyTier)
    Q_PROPERTY(et::NetworkListModel* networkModel READ networkModel CONSTANT)
    Q_PROPERTY(et::PeerListModel* peerModel READ peerModel CONSTANT)
    Q_PROPERTY(et::EventListModel* eventModel READ eventModel CONSTANT)
    Q_PROPERTY(bool ffiLoaded READ ffiLoaded NOTIFY meshRuntimeChanged)
    Q_PROPERTY(QString ffiErrorText READ ffiErrorText NOTIFY meshRuntimeChanged)
    Q_PROPERTY(QString meshCoreVersion READ meshCoreVersion NOTIFY meshRuntimeChanged)
    Q_PROPERTY(QString selectedInstanceId READ selectedInstanceId NOTIFY meshSelectionChanged)
    Q_PROPERTY(QString meshDisplayName READ meshDisplayName NOTIFY meshSelectionChanged)
    Q_PROPERTY(QString meshConfigSummary READ meshConfigSummary NOTIFY meshSelectionChanged)
    Q_PROPERTY(QVariantMap selectedProfile READ selectedProfile NOTIFY meshSelectionChanged)
    Q_PROPERTY(QVariantMap selectedRuntime READ selectedRuntime NOTIFY meshRuntimeChanged)
    Q_PROPERTY(int meshRunningCount READ meshRunningCount NOTIFY meshListChanged)
    Q_PROPERTY(int meshTotalCount READ meshTotalCount NOTIFY meshListChanged)
    Q_PROPERTY(bool meshStandby READ meshStandby NOTIFY sceneChanged)
    Q_PROPERTY(bool remoteMode READ remoteMode NOTIFY remoteStateChanged)
    Q_PROPERTY(QVariantMap remoteConfig READ remoteConfig NOTIFY remoteStateChanged)
    Q_PROPERTY(bool remoteConnected READ remoteConnected NOTIFY remoteStateChanged)
    Q_PROPERTY(bool autoStartSaved READ autoStartSaved NOTIFY settingsChanged)
    Q_PROPERTY(QString meshTxRateText READ meshTxRateText NOTIFY telemetryChanged)
    Q_PROPERTY(QString meshRxRateText READ meshRxRateText NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList meshTxHistory READ meshTxHistory NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList meshRxHistory READ meshRxHistory NOTIFY telemetryChanged)
    Q_PROPERTY(int meshP2pCount READ meshP2pCount NOTIFY meshRuntimeChanged)

public:
    explicit NetController(
        Protocol* protocol,
        QString dataDir,
        bool standaloneMode,
        bool deferInitialWindow = false,
        QObject* parent = nullptr);
    ~NetController() override;

    // Global getters
    UnifiedTheme* theme() const { return m_theme; }
    QString appVersion() const { return QStringLiteral("1.0.3"); }
    bool isElevated() const { return m_isElevated; }
    bool hardwareAccelerated() const { return m_hardwareAccelerated; }
    bool standaloneMode() const { return m_standaloneMode; }
    bool shuttingDown() const { return m_shuttingDown; }
    bool busy() const { return m_pendingTasks > 0; }
    QString statusMessage() const { return m_statusMessage; }
    bool statusError() const { return m_statusError; }
    bool dialogOpen() const { return m_dialogOpen; }
    int activeTab() const { return m_activeTab; }
    void setActiveTab(int tabIndex);
    QString toolsSubpage() const { return m_toolsSubpage; }
    void setToolsSubpage(const QString& subpage);
    int meshSubtab() const { return m_meshSubtab; }
    void setMeshSubtab(int subtab);
    QString dataDirPath() const { return m_dataDir; }

    // Scene & Synergy getters
    QVariantMap sceneSettings() const { return m_sceneSettings.toVariantMap(); }
    QString sceneName() const { return m_sceneDecision.sceneName; }
    QString sceneLabel() const { return m_sceneDecision.sceneLabel; }
    QString sceneReason() const { return m_sceneDecision.reason; }
    QString matchedGatewayHost() const { return m_sceneDecision.matchedAnchorHost; }
    QString sceneOverride() const { return m_sceneSettings.globalOverride; }
    bool sceneProbing() const { return m_sceneProbing; }
    bool autoSyncMeshRoutes() const { return m_sceneSettings.autoSyncMeshRoutes; }
    QStringList dynamicMeshCidrs() const { return m_dynamicMeshCidrs; }
    QVariantMap detectedNetworkInfo() const { return m_lastNetEnv.toVariantMap(); }
    QVariantList anchorProbeResults() const;
    QVariantMap legacyDetection() const { return m_legacyDetection.toVariantMap(); }
    double uiMemoryMb() const { return m_uiMemoryMb; }
    double proxyMemoryMb() const { return m_proxyMemoryMb; }
    double meshMemoryMb() const { return m_meshMemoryMb; }
    double totalMemoryMb() const { return m_uiMemoryMb + m_proxyMemoryMb + m_meshMemoryMb; }
    bool proxyProcessRunning() const { return m_proxyCoreRunning; }
    qint64 proxyProcessPid() const { return static_cast<qint64>(m_proxyProcess.processId()); }
    bool meshWorkerRunning() const { return m_meshWorkerRunning; }
    qint64 meshWorkerPid() const { return m_meshWorkerPid; }

    // Proxy getters
    mh::ProfileListModel* profileModel() const { return m_profileModel; }
    mh::ProxyGroupListModel* proxyGroupModel() const { return m_proxyGroupModel; }
    mh::ProxyNodeListModel* proxyNodeModel() const { return m_proxyNodeModel; }
    mh::ConnectionListModel* connectionModel() const { return m_connectionModel; }
    mh::LogListModel* logModel() const { return m_logModel; }
    bool proxyRunning() const;
    QString proxyTier() const { return m_sceneDecision.proxyTier; }
    QString proxyTierLabel() const;
    QString proxyCoreVersion() const { return m_proxyCoreVersion; }
    bool proxyCoreExists() const { return m_proxyProcess.executableExists(); }
    QString proxyOutboundMode() const { return m_proxySettings.proxyMode; }
    bool systemProxyEnabled() const { return m_sysProxyActive; }
    bool tunEnabled() const { return m_tunActive; }
    QString activeProfileId() const { return m_selectedProfileId; }
    QString activeProfileName() const;
    QString activeProxyNode() const;
    int activeProxyDelayMs() const;
    QString selectedProxyGroup() const { return m_selectedGroupName; }
    QString proxySourceMode() const { return m_proxySourceMode; }
    QString effectiveProxySource() const { return m_effectiveProxySource; }
    QString proxySourceLabel() const;
    bool proxyControlUnauthorized() const { return m_proxyControlUnauthorized; }
    QString proxyApiError() const { return m_proxyApiError; }
    bool proxyInteractive() const;
    bool hasGatewaySource() const;
    QString gatewaySourceLabel() const;
    QString localSourceLabel() const;
    QString proxyUptimeText() const;
    QString upSpeedText() const { return mh::formatHumanSpeed(m_lastUpSpeed); }
    QString downSpeedText() const { return mh::formatHumanSpeed(m_lastDownSpeed); }
    QString totalUpText() const { return mh::formatHumanBytes(m_totalUpBytes); }
    QString totalDownText() const { return mh::formatHumanBytes(m_totalDownBytes); }
    QVariantList upHistory() const { return m_upHistory; }
    QVariantList downHistory() const { return m_downHistory; }
    int googleDelayMs() const { return m_googleDelayMs; }
    int githubDelayMs() const { return m_githubDelayMs; }
    QString lanIpText() const;
    QString gatewayIpText() const;
    QVariantMap proxySettings() const { return m_proxySettings.toVariantMap(); }
    int proxyConnectionsCount() const { return static_cast<int>(m_filteredConnections.size()); }
    QString connectionFilter() const { return m_connectionFilter; }
    void setConnectionFilter(const QString& filter);
    QVariantList proxyGroupsSummary() const;

    // Mesh getters
    et::NetworkListModel* networkModel() const { return m_networkModel; }
    et::PeerListModel* peerModel() const { return m_peerModel; }
    et::EventListModel* eventModel() const { return m_eventModel; }
    bool ffiLoaded() const { return m_meshFfiLoaded; }
    QString ffiErrorText() const { return m_meshFfiError; }
    QString meshCoreVersion() const;
    QString selectedInstanceId() const { return m_selectedInstanceId; }
    QString meshDisplayName() const;
    QString meshConfigSummary() const;
    QVariantMap selectedProfile() const;
    QVariantMap selectedRuntime() const;
    int meshRunningCount() const { return m_meshRunningCount; }
    int meshTotalCount() const { return m_networkModel ? m_networkModel->count() : 0; }
    bool meshStandby() const { return m_meshStandby; }
    bool remoteMode() const { return m_remoteMode; }
    QVariantMap remoteConfig() const { return m_remoteConfig.toVariantMap(); }
    bool remoteConnected() const { return m_remoteConnected; }
    bool autoStartSaved() const { return m_autoStartSaved; }
    QString meshTxRateText() const { return mh::formatHumanSpeed(m_meshLastTxRate); }
    QString meshRxRateText() const { return mh::formatHumanSpeed(m_meshLastRxRate); }
    QVariantList meshTxHistory() const { return m_meshTxHistory; }
    QVariantList meshRxHistory() const { return m_meshRxHistory; }
    int meshP2pCount() const { return m_meshP2pCount; }

    // Global invokables
    Q_INVOKABLE void openPage(int tab, const QString& subpage = QString());
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void openDataDir();
    Q_INVOKABLE void refreshNow();
    Q_INVOKABLE void showWindow();
    Q_INVOKABLE void hideWindow();
    Q_INVOKABLE void flushDnsCache();
    Q_INVOKABLE void setDialogOpen(bool open);
    void startPageCaptureAudit(const QString& outDir);

    // Scene & Synergy invokables
    Q_INVOKABLE void saveSceneSettings(const QVariantMap& cfg);
    Q_INVOKABLE void setSceneOverride(const QString& mode);
    Q_INVOKABLE void setAutoSyncMeshRoutes(bool enabled);
    Q_INVOKABLE void triggerSceneCheckNow(bool forceProbe = true);
    Q_INVOKABLE void addTrustedGatewayMac(const QString& mac);
    Q_INVOKABLE void addTrustedSsid(const QString& ssid);
    Q_INVOKABLE void detectLegacyPluginsNow(bool checkProcesses = true);
    Q_INVOKABLE void importLegacyPluginData(bool overwriteExisting = false);
    Q_INVOKABLE void restartProxyCore();
    Q_INVOKABLE void stopProxyCore();
    Q_INVOKABLE void restartMeshWorker();
    Q_INVOKABLE void stopMeshWorker();

    // Proxy invokables
    Q_INVOKABLE void toggleProxy();
    Q_INVOKABLE void setProxyOutboundMode(const QString& mode);
    Q_INVOKABLE void setSystemProxyEnabled(bool enabled);
    Q_INVOKABLE void setTunEnabled(bool enabled);
    Q_INVOKABLE void setProxySourceMode(const QString& mode);
    Q_INVOKABLE void selectProxyGroup(const QString& groupName);
    Q_INVOKABLE void selectProxyNode(const QString& groupName, const QString& nodeName);
    Q_INVOKABLE void testProxyNodeDelay(const QString& nodeName);
    Q_INVOKABLE void testCurrentGroupDelays(const QString& groupName = QString());
    Q_INVOKABLE void testConnectivity();
    Q_INVOKABLE void addRemoteProfile(const QString& name, const QString& url);
    Q_INVOKABLE void importLocalProfile();
    Q_INVOKABLE void createBlankProfile();
    Q_INVOKABLE void activateProfile(const QString& profileId);
    Q_INVOKABLE void updateProfile(const QString& profileId);
    Q_INVOKABLE void deleteProfile(const QString& profileId);
    Q_INVOKABLE QString readProfileYaml(const QString& profileId) const;
    Q_INVOKABLE void saveProfileYaml(const QString& profileId, const QString& yamlText);
    Q_INVOKABLE void saveProxySettings(const QVariantMap& cfg);
    Q_INVOKABLE void closeConnection(const QString& connId);
    Q_INVOKABLE void closeAllConnections();
    Q_INVOKABLE void clearLogs();

    // Mesh invokables
    Q_INVOKABLE void selectNetwork(const QString& instanceId);
    Q_INVOKABLE void createNetwork();
    Q_INVOKABLE void duplicateNetwork(const QString& instanceId);
    Q_INVOKABLE void deleteNetwork(const QString& instanceId);
    Q_INVOKABLE bool saveNetworkProfile(const QVariantMap& map, bool restartIfRunning = false);
    Q_INVOKABLE void toggleNetwork(const QString& instanceId, bool start);
    Q_INVOKABLE void restartNetwork(const QString& instanceId);
    Q_INVOKABLE void startAllNetworks();
    Q_INVOKABLE void stopAllNetworks();
    Q_INVOKABLE QVariantMap validateToml(const QString& toml);
    Q_INVOKABLE QString generateTomlPreview(const QVariantMap& map);
    Q_INVOKABLE QVariantMap parseTomlToProfileMap(const QString& toml);
    Q_INVOKABLE void importTomlFile();
    Q_INVOKABLE void exportTomlFile(const QString& toml, const QString& suggestedName);
    Q_INVOKABLE bool importTomlText(const QString& toml, bool replaceSelected = false);
    Q_INVOKABLE void fetchVpnPortalInfo(const QString& instanceId);
    Q_INVOKABLE void setRemoteMode(bool enabled);
    Q_INVOKABLE void saveAndStartRemoteServer(const QVariantMap& cfg);
    Q_INVOKABLE void stopRemoteServer();
    Q_INVOKABLE void setAutoStartSaved(bool enabled);

signals:
    void activeTabChanged();
    void toolsSubpageChanged();
    void meshSubtabChanged();
    void shuttingDownChanged();
    void busyChanged();
    void dialogOpenChanged();
    void settingsChanged();
    void statusChanged();
    void sceneChanged();
    void legacyChanged();
    void telemetryChanged();
    void healthChanged();
    void proxyRuntimeChanged();
    void proxySettingsChanged();
    void profilesChanged();
    void proxiesChanged();
    void connectionsChanged();
    void meshSelectionChanged();
    void meshRuntimeChanged();
    void meshListChanged();
    void remoteStateChanged();
    void navigateTabRequested(int tabIndex);
    void vpnPortalReady(const QVariantMap& summary);
    void profileSaved(bool ok, const QString& message);
    void legacyMigrationCompleted(const QVariantMap& report);

private:
    struct GatewayEndpoint {
        bool valid = false;
        QString name;
        QString host;
        int apiPort = 9090;
        int proxyPort = 7890;
        QString secret;
    };

    // Core lifecycle & worker
    void startWorker();
    void stopWorker();
    void enqueueTask(std::function<void()> task, bool trackBusy = true);
    void beginTask();
    void endTask();
    void beginShutdown();
    bool ensureWindow();
    void releaseWindowResources();
    void startShowTriggerWatch();
    void stopShowTriggerWatch();
    void consumeShowTrigger();

    // Persistence & paths
    void locateCoreBinary();
    void loadAllState();
    void saveGeneralSettings() const;
    void saveSceneSettingsToDisk() const;
    void saveProxySettingsToDisk() const;
    void saveProfilesToDisk() const;
    void saveNetworksToDisk() const;
    void saveRemoteConfigToDisk() const;
    void ensureRemoteMachineId();
    QString profilesDirPath() const;
    QString runtimeWorkDirPath() const;
    QString activeProfileFilePath() const;
    void setStatus(const QString& message, bool isError);
    void appendLogLine(const QString& level, const QString& source, const QString& message);

    // Scene engine & synergy
    void syncNetworkWatcherState();
    void scheduleSceneCheck(int delayMs);
    void evaluateSceneAsync(bool notifyOnChange, bool forceProbe, bool includeWifiSsid = false);
    void applySceneDecisionOnWorker(const SceneDecision& decision, bool notifyUser);
    void syncDynamicMeshRoutesIfChanged(bool allowReload);
    void pollTelemetryAsync(bool forceProxyRefresh = false);

    // Proxy helpers (implemented in NetControllerProxy.cpp)
    GatewayEndpoint resolveGatewayEndpoint() const;
    void reloadLocalProfilePreview();
    void rebuildDisplayedProxies();
    void syncSelectedGroupNodes();
    void rebuildFilteredConnections();
    bool applyProxyPlanOnWorker(
        const SceneDecision& decision,
        const mh::AdaptiveSettings& proxyCfg,
        const QStringList& dynamicCidrs,
        const QString& activeProfilePath,
        bool forceRestart,
        QString* outError);
    void stopProxyOnWorker(bool flushDns);

    // Mesh helpers (implemented in NetControllerMesh.cpp)
    int findNetworkIndexById(const QString& instanceId) const;
    int findNetworkIndexByName(const QString& instanceName, const QString& excludeId = {}) const;
    QString makeUniqueInstanceName(const QString& baseName, const QString& excludeId = {}) const;
    const et::NetworkRuntimeInfo* runtimeForNetwork(const et::NetworkProfile& profile) const;
    const et::NetworkRuntimeInfo* runtimeForSelectedNetwork() const;
    bool isNetworkRunning(const et::NetworkProfile& profile) const;
    void rebuildNetworkModel();
    void syncSelectedMeshModels();
    void applyMeshRuntimeSnapshot(
        const QMap<QString, et::NetworkRuntimeInfo>& runtimes,
        bool workerRunning,
        qint64 workerPid,
        double workerMemMb,
        bool ffiLoaded,
        const QString& ffiErr,
        bool remoteConnected);
    void startMeshInstancesOnWorker();
    void stopMeshForStandbyOnWorker(bool notifyUser);
    void startRemoteServerOnWorker(bool forceRestart = false);

    // WinShun JSON-RPC protocol handlers
    void handleMessage(const QJsonValue& id, const QString& method, const QJsonObject& params, bool hasId);
    void handleInitialize(const QJsonValue& id, const QJsonObject& params, bool hasId);
    void handleQuery(const QJsonValue& id, const QJsonObject& params, bool hasId);
    void handleAction(const QJsonValue& id, const QJsonObject& params, bool hasId);
    void handleTrayMenu(const QJsonValue& id, bool hasId);
    void handleMenu(const QJsonObject& params);
    void handleSettingsChanged(const QJsonObject& params);
    void handleAppearance(const QJsonObject& params);
    void handleShutdown(const QJsonValue& id, bool hasId);
    QJsonArray buildQueryItems(const QString& command, const QString& text, int limit) const;

    // Shell state
    QPointer<Protocol> m_protocol;
    QString m_pluginDir;
    QString m_dataDir;
    bool m_standaloneMode = false;
    bool m_captureAuditMode = false;
    bool m_isElevated = false;
    bool m_hardwareAccelerated = true;
    bool m_initialized = false;
    bool m_shuttingDown = false;
    bool m_shutdownDone = false;
    bool m_dialogOpen = false;
    bool m_autoStartSaved = true;
    bool m_statusError = false;
    int m_pendingTasks = 0;
    int m_activeTab = 0;
    QString m_toolsSubpage;
    int m_meshSubtab = 0;
    QString m_statusMessage = QStringLiteral("就绪");

    // Scene & Synergy state
    UnifiedSceneSettings m_sceneSettings = UnifiedSceneSettings::defaults();
    mh::NetworkEnvironmentSnapshot m_lastNetEnv;
    SceneDecision m_sceneDecision;
    bool m_sceneProbing = false;
    bool m_meshStandby = false;
    QStringList m_observedMeshOuterCidrs;
    QStringList m_dynamicMeshCidrs;
    QStringList m_appliedDynamicMeshCidrs;
    LegacyDataDetection m_legacyDetection;
    double m_uiMemoryMb = 0.0;
    double m_proxyMemoryMb = 0.0;
    double m_meshMemoryMb = 0.0;

    // Proxy state
    mh::AdaptiveSettings m_proxySettings = mh::AdaptiveSettings::defaults();
    QList<mh::ProfileEntry> m_profiles;
    QString m_selectedProfileId;
    QString m_proxyCoreVersion = QStringLiteral("Mihomo Meta");
    QString m_controllerSecret;
    bool m_proxyCoreRunning = false;
    bool m_tunActive = false;
    bool m_sysProxyActive = false;
    bool m_sysProxyOwnedByPlugin = false;
    QString m_activeRuntimeKind = QStringLiteral("none"); // "none" | "l2_relay" | "l3_full"
    QString m_lastAppliedProxySig;
    qint64 m_lastSelfNetMutationMs = 0;

    QString m_proxySourceMode = QStringLiteral("auto"); // "auto" | "gateway" | "local"
    QString m_effectiveProxySource = QStringLiteral("none"); // "gateway" | "local_live" | "local_preview" | "none"
    bool m_proxyControlUnauthorized = false;
    QString m_proxyApiError;
    QString m_selectedGroupName;
    QList<mh::ProxyGroupInfo> m_gatewayProxyGroups;
    QList<mh::ProxyGroupInfo> m_localLiveProxyGroups;
    QList<mh::ProxyGroupInfo> m_localProfilePreviewGroups;
    QList<mh::ProxyGroupInfo> m_proxyGroups;
    QList<mh::ConnectionItem> m_allConnections;
    QList<mh::ConnectionItem> m_filteredConnections;
    QString m_connectionFilter;

    quint64 m_lastUpSpeed = 0;
    quint64 m_lastDownSpeed = 0;
    quint64 m_totalUpBytes = 0;
    quint64 m_totalDownBytes = 0;
    quint64 m_prevSampleUpTotal = 0;
    quint64 m_prevSampleDownTotal = 0;
    qint64 m_prevSampleEpochMs = 0;
    QString m_prevSampleSourceKey;
    QVariantList m_upHistory;
    QVariantList m_downHistory;
    int m_googleDelayMs = -1;
    int m_githubDelayMs = -1;
    qint64 m_lastConnectivityTestMs = 0;
    int m_pollCounter = 0;

    // Mesh state
    QList<et::NetworkProfile> m_networks;
    QMap<QString, et::NetworkRuntimeInfo> m_meshRuntimes;
    QString m_selectedInstanceId;
    bool m_meshWorkerRunning = false;
    qint64 m_meshWorkerPid = 0;
    bool m_meshFfiLoaded = false;
    QString m_meshFfiError;
    int m_meshRunningCount = 0;
    int m_meshP2pCount = 0;
    bool m_remoteMode = false;
    et::RemoteConfigServerSettings m_remoteConfig;
    bool m_remoteConnected = false;
    quint64 m_meshLastTxRate = 0;
    quint64 m_meshLastRxRate = 0;
    quint64 m_meshPrevTxTotal = 0;
    quint64 m_meshPrevRxTotal = 0;
    qint64 m_meshPrevSampleMs = 0;
    QVariantList m_meshTxHistory;
    QVariantList m_meshRxHistory;

    // Models & Engines
    UnifiedTheme* m_theme = nullptr;
    mh::ProfileListModel* m_profileModel = nullptr;
    mh::ProxyGroupListModel* m_proxyGroupModel = nullptr;
    mh::ProxyNodeListModel* m_proxyNodeModel = nullptr;
    mh::ConnectionListModel* m_connectionModel = nullptr;
    mh::LogListModel* m_logModel = nullptr;
    et::NetworkListModel* m_networkModel = nullptr;
    et::PeerListModel* m_peerModel = nullptr;
    et::EventListModel* m_eventModel = nullptr;

    mh::MihomoProcess m_proxyProcess;
    mh::MihomoApiClient m_proxyApi;
    std::unique_ptr<EasyTierWorkerClient> m_meshWorker;
    std::unique_ptr<mh::NetworkChangeWatcher> m_netWatcher;

    // Timers & QML Engine
    QTimer* m_pollTimer = nullptr;
    QTimer* m_bgMeshSyncTimer = nullptr;
    QTimer* m_sceneDebounceTimer = nullptr;
    QTimer* m_scenePeriodicTimer = nullptr;
    QTimer* m_uiReleaseTimer = nullptr;
    QFileSystemWatcher* m_triggerWatcher = nullptr;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QPointer<QQuickWindow> m_window;

    // Background serial worker
    std::atomic<bool> m_pollInFlight{false};
    std::atomic<bool> m_pollQueued{false};
    std::atomic<bool> m_sceneEvalInFlight{false};
    std::atomic<bool> m_connectivityInFlight{false};
    std::atomic<bool> m_workerStop{false};
    std::mutex m_workerMutex;
    std::condition_variable m_workerCv;
    std::deque<std::function<void()>> m_workerQueue;
    std::thread m_workerThread;
};

} // namespace net
