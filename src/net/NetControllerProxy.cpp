#include "net/NetController.h"

#include "mihomo/SystemProxy.h"
#include "mihomo/YamlMerger.h"
#include "net/Protocol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QTimeZone>
#include <QUuid>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <thread>
#include <vector>

namespace net {
namespace {

QString pickOpenYamlFileDialog()
{
    std::vector<wchar_t> fileBuf(4096, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"YAML Config (*.yaml;*.yml)\0*.yaml;*.yml\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrTitle = L"导入本地 Mihomo / Clash 配置文件";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (::GetOpenFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf.data());
    }
    return {};
}

QString formatDurationText(qint64 elapsedMs)
{
    if (elapsedMs < 0) {
        return QStringLiteral("--");
    }
    const qint64 totalSec = elapsedMs / 1000;
    const qint64 hours = totalSec / 3600;
    const qint64 mins = (totalSec % 3600) / 60;
    const qint64 secs = totalSec % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

QString normalizeProfileFileName(const QString& id)
{
    QString clean = id;
    clean.remove(QLatin1Char('{'));
    clean.remove(QLatin1Char('}'));
    clean.replace(QLatin1Char('/'), QLatin1Char('_'));
    clean.replace(QLatin1Char('\\'), QLatin1Char('_'));
    return clean + QStringLiteral(".yaml");
}

struct ResolvedLeafProxy {
    QString nodeName;
    int delayMs = -1;
};

ResolvedLeafProxy resolveActiveLeafProxy(
    const QList<mh::ProxyGroupInfo>& groups,
    const QString& preferredGroupName)
{
    ResolvedLeafProxy out;
    if (groups.isEmpty()) {
        return out;
    }

    auto findGroup = [&groups](const QString& name) -> const mh::ProxyGroupInfo* {
        for (const mh::ProxyGroupInfo& g : groups) {
            if (g.name == name) {
                return &g;
            }
        }
        return nullptr;
    };

    auto findNodeDelay = [&groups](const mh::ProxyGroupInfo* group, const QString& nodeName) -> int {
        if (group) {
            for (const mh::ProxyNodeInfo& n : group->nodes) {
                if (n.name == nodeName && n.delayMs >= 0) {
                    return n.delayMs;
                }
            }
        }
        for (const mh::ProxyGroupInfo& g : groups) {
            for (const mh::ProxyNodeInfo& n : g.nodes) {
                if (n.name == nodeName && n.delayMs >= 0) {
                    return n.delayMs;
                }
            }
        }
        return -1;
    };

    const mh::ProxyGroupInfo* curGroup = nullptr;
    if (!preferredGroupName.isEmpty()) {
        curGroup = findGroup(preferredGroupName);
        if (curGroup && curGroup->current.isEmpty()) {
            curGroup = nullptr;
        }
    }
    if (!curGroup) {
        for (const mh::ProxyGroupInfo& g : groups) {
            if (g.selectable && !g.current.isEmpty()) {
                curGroup = &g;
                break;
            }
        }
    }
    if (!curGroup) {
        for (const mh::ProxyGroupInfo& g : groups) {
            if (!g.current.isEmpty()) {
                curGroup = &g;
                break;
            }
        }
    }
    if (!curGroup) {
        return out;
    }

    QSet<QString> visited;
    visited.insert(curGroup->name);
    QString curNode = curGroup->current;
    int fallbackDelay = findNodeDelay(curGroup, curNode);

    for (int hop = 0; hop < 6; ++hop) {
        const mh::ProxyGroupInfo* nextGroup = findGroup(curNode);
        if (!nextGroup || nextGroup->current.isEmpty() || visited.contains(nextGroup->name)) {
            break;
        }
        const int hopDelay = findNodeDelay(curGroup, curNode);
        if (hopDelay >= 0) {
            fallbackDelay = hopDelay;
        }
        visited.insert(nextGroup->name);
        curGroup = nextGroup;
        curNode = nextGroup->current;
    }

    out.nodeName = curNode;
    const int leafDelay = findNodeDelay(curGroup, curNode);
    out.delayMs = (leafDelay >= 0) ? leafDelay : fallbackDelay;
    return out;
}

QString activeProxyNodeFallback(const SceneDecision& decision)
{
    return decision.proxyTier == QLatin1String("L1")
        ? decision.matchedAnchorName
        : QStringLiteral("--");
}

} // namespace

bool NetController::proxyRunning() const
{
    if (m_proxyCoreRunning || m_sysProxyActive) {
        return true;
    }
    return m_sceneDecision.proxyTier == QLatin1String("L1");
}

QString NetController::proxyTierLabel() const
{
    const QString& t = m_sceneDecision.proxyTier;
    if (t == QLatin1String("L1")) {
        return QStringLiteral("L1 旁路由直连");
    }
    if (t == QLatin1String("L2")) {
        return m_sceneSettings.l2RelayMode == QLatin1String("system_proxy")
            ? QStringLiteral("L2 旁路由代理")
            : QStringLiteral("L2 轻量 TUN 接力");
    }
    if (t == QLatin1String("L3")) {
        return m_tunActive ? QStringLiteral("L3 本机 TUN") : QStringLiteral("L3 本机代理");
    }
    return QStringLiteral("待机");
}

QString NetController::activeProfileName() const
{
    for (const mh::ProfileEntry& p : m_profiles) {
        if (p.id == m_selectedProfileId) {
            return p.name;
        }
    }
    return m_profiles.isEmpty() ? QStringLiteral("未导入配置") : m_profiles.first().name;
}

QString NetController::activeProxyNode() const
{
    const ResolvedLeafProxy leaf = resolveActiveLeafProxy(m_proxyGroups, m_selectedGroupName);
    if (!leaf.nodeName.isEmpty()) {
        return leaf.nodeName;
    }
    return activeProxyNodeFallback(m_sceneDecision);
}

int NetController::activeProxyDelayMs() const
{
    return resolveActiveLeafProxy(m_proxyGroups, m_selectedGroupName).delayMs;
}

NetController::GatewayEndpoint NetController::resolveGatewayEndpoint() const
{
    GatewayEndpoint ep;
    if (!m_sceneDecision.matchedAnchorHost.isEmpty()) {
        ep.valid = true;
        ep.name = m_sceneDecision.matchedAnchorName;
        ep.host = m_sceneDecision.matchedAnchorHost;
        ep.apiPort = m_sceneDecision.matchedAnchorPort > 0 ? m_sceneDecision.matchedAnchorPort : 9090;
        ep.proxyPort = m_sceneDecision.matchedAnchorProxyPort > 0 ? m_sceneDecision.matchedAnchorProxyPort : 7890;
        ep.secret = m_sceneDecision.matchedAnchorSecret;
        // Refresh secret from latest saved anchors if user edited it
        for (const mh::SideRouterAnchor& a : m_sceneSettings.anchors) {
            if (a.host == ep.host && a.enabled) {
                ep.apiPort = a.apiPort > 0 ? a.apiPort : ep.apiPort;
                ep.proxyPort = a.proxyPort > 0 ? a.proxyPort : ep.proxyPort;
                ep.secret = a.apiSecret;
                if (!a.name.isEmpty()) {
                    ep.name = a.name;
                }
                break;
            }
        }
        return ep;
    }

    // Fallback: any same-subnet reachable anchor from latest probe snapshot
    for (const mh::SideRouterProbeResult& probe : m_lastNetEnv.probes) {
        if (!probe.sameSubnet || (!probe.apiReachable && !probe.proxyReachable)) {
            continue;
        }
        ep.valid = true;
        ep.name = probe.anchorName.isEmpty() ? probe.host : probe.anchorName;
        ep.host = probe.host;
        ep.apiPort = probe.apiPort > 0 ? probe.apiPort : 9090;
        ep.proxyPort = probe.proxyPort > 0 ? probe.proxyPort : 7890;
        for (const mh::SideRouterAnchor& a : m_sceneSettings.anchors) {
            if (a.host == probe.host) {
                ep.secret = a.apiSecret;
                break;
            }
        }
        return ep;
    }
    return ep;
}

bool NetController::hasGatewaySource() const
{
    return resolveGatewayEndpoint().valid;
}

QString NetController::gatewaySourceLabel() const
{
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    if (!gw.valid) {
        return QString();
    }
    return gw.name.isEmpty() ? gw.host : gw.name;
}

QString NetController::localSourceLabel() const
{
    return activeProfileName();
}

QString NetController::proxySourceLabel() const
{
    if (m_effectiveProxySource == QLatin1String("gateway")) {
        const QString lbl = gatewaySourceLabel();
        return lbl.isEmpty() ? QStringLiteral("旁路由网关") : QStringLiteral("旁路由 · %1").arg(lbl);
    }
    if (m_effectiveProxySource == QLatin1String("local_live")) {
        return QStringLiteral("本机核心 · %1").arg(localSourceLabel());
    }
    if (m_effectiveProxySource == QLatin1String("local_preview")) {
        return QStringLiteral("订阅预览 · %1").arg(localSourceLabel());
    }
    return QStringLiteral("未就绪");
}

bool NetController::proxyInteractive() const
{
    return m_effectiveProxySource == QLatin1String("gateway")
        || m_effectiveProxySource == QLatin1String("local_live");
}

QString NetController::proxyUptimeText() const
{
    if (!m_proxyCoreRunning) {
        return m_sceneDecision.proxyTier == QLatin1String("L1")
            ? QStringLiteral("旁路由接管")
            : QStringLiteral("--");
    }
    const qint64 started = m_proxyProcess.startedAtEpochMs();
    if (started <= 0) {
        return QStringLiteral("--");
    }
    return formatDurationText(QDateTime::currentMSecsSinceEpoch() - started);
}

QString NetController::lanIpText() const
{
    for (const mh::PhysicalInterfaceInfo& nic : m_lastNetEnv.interfaces) {
        if (nic.isDefaultRoute && !nic.localIpv4.isEmpty()) {
            return nic.localIpv4;
        }
    }
    for (const mh::PhysicalInterfaceInfo& nic : m_lastNetEnv.interfaces) {
        if (!nic.localIpv4.isEmpty()) {
            return nic.localIpv4;
        }
    }
    return QStringLiteral("--");
}

QString NetController::gatewayIpText() const
{
    for (const mh::PhysicalInterfaceInfo& nic : m_lastNetEnv.interfaces) {
        if (nic.isDefaultRoute && !nic.gatewayIpv4.isEmpty()) {
            return nic.gatewayIpv4;
        }
    }
    for (const mh::PhysicalInterfaceInfo& nic : m_lastNetEnv.interfaces) {
        if (!nic.gatewayIpv4.isEmpty()) {
            return nic.gatewayIpv4;
        }
    }
    return QStringLiteral("--");
}

QVariantList NetController::proxyGroupsSummary() const
{
    QVariantList out;
    const qsizetype limit = std::min<qsizetype>(m_proxyGroups.size(), 6);
    out.reserve(limit);
    for (qsizetype i = 0; i < limit; ++i) {
        const mh::ProxyGroupInfo& g = m_proxyGroups.at(i);
        out.append(QVariantMap{
            {QStringLiteral("name"), g.name},
            {QStringLiteral("type"), g.type},
            {QStringLiteral("current"), g.current},
            {QStringLiteral("selectable"), g.selectable},
            {QStringLiteral("nodeCount"), static_cast<int>(g.nodes.size())},
        });
    }
    return out;
}

void NetController::setConnectionFilter(const QString& filter)
{
    const QString trimmed = filter.trimmed();
    if (m_connectionFilter == trimmed) {
        return;
    }
    m_connectionFilter = trimmed;
    rebuildFilteredConnections();
    emit connectionsChanged();
}

void NetController::reloadLocalProfilePreview()
{
    const QString path = activeProfileFilePath();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        m_localProfilePreviewGroups.clear();
        rebuildDisplayedProxies();
        return;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_localProfilePreviewGroups.clear();
        rebuildDisplayedProxies();
        return;
    }
    const QString yaml = QString::fromUtf8(f.readAll());
    m_localProfilePreviewGroups = mh::parseProfileProxiesFromYaml(yaml);
    rebuildDisplayedProxies();
}

void NetController::rebuildDisplayedProxies()
{
    const bool localLive = m_proxyCoreRunning && m_activeRuntimeKind == QLatin1String("l3_full");
    const bool gwAvailable = hasGatewaySource();

    QString nextSource = QStringLiteral("none");
    if (m_proxySourceMode == QLatin1String("gateway")) {
        if (gwAvailable) {
            nextSource = QStringLiteral("gateway");
        } else if (localLive) {
            nextSource = QStringLiteral("local_live");
        } else if (!m_localProfilePreviewGroups.isEmpty()) {
            nextSource = QStringLiteral("local_preview");
        }
    } else if (m_proxySourceMode == QLatin1String("local")) {
        if (localLive) {
            nextSource = QStringLiteral("local_live");
        } else if (!m_localProfilePreviewGroups.isEmpty()) {
            nextSource = QStringLiteral("local_preview");
        }
    } else {
        // auto
        if (localLive) {
            nextSource = QStringLiteral("local_live");
        } else if (gwAvailable) {
            nextSource = QStringLiteral("gateway");
        } else if (!m_localProfilePreviewGroups.isEmpty()) {
            nextSource = QStringLiteral("local_preview");
        }
    }

    m_effectiveProxySource = nextSource;

    if (nextSource == QLatin1String("gateway")) {
        m_proxyGroups = m_gatewayProxyGroups;
    } else if (nextSource == QLatin1String("local_live")) {
        m_proxyGroups = m_localLiveProxyGroups;
    } else if (nextSource == QLatin1String("local_preview")) {
        m_proxyGroups = m_localProfilePreviewGroups;
    } else {
        m_proxyGroups.clear();
    }

    bool groupExists = false;
    for (const mh::ProxyGroupInfo& g : m_proxyGroups) {
        if (g.name == m_selectedGroupName) {
            groupExists = true;
            break;
        }
    }
    if (!groupExists) {
        m_selectedGroupName = m_proxyGroups.isEmpty() ? QString() : m_proxyGroups.first().name;
    }

    if (m_proxyGroupModel) {
        m_proxyGroupModel->setGroups(m_proxyGroups);
    }
    syncSelectedGroupNodes();
    emit proxiesChanged();
}

void NetController::syncSelectedGroupNodes()
{
    if (!m_proxyNodeModel) {
        return;
    }
    for (const mh::ProxyGroupInfo& g : m_proxyGroups) {
        if (g.name == m_selectedGroupName) {
            m_proxyNodeModel->setNodes(g.nodes);
            return;
        }
    }
    m_proxyNodeModel->setNodes({});
}

void NetController::rebuildFilteredConnections()
{
    m_filteredConnections.clear();
    if (m_connectionFilter.isEmpty()) {
        m_filteredConnections = m_allConnections;
    } else {
        const QString needle = m_connectionFilter.toLower();
        for (const mh::ConnectionItem& item : m_allConnections) {
            if (item.host.toLower().contains(needle)
                || item.processName.toLower().contains(needle)
                || item.chains.toLower().contains(needle)
                || item.rule.toLower().contains(needle)
                || item.network.toLower().contains(needle)) {
                m_filteredConnections.append(item);
            }
        }
    }
    if (m_connectionModel) {
        m_connectionModel->setConnections(m_filteredConnections);
    }
}

bool NetController::applyProxyPlanOnWorker(
    const SceneDecision& decision,
    const mh::AdaptiveSettings& proxyCfg,
    const QStringList& dynamicCidrs,
    const QString& activeProfilePath,
    bool forceRestart,
    QString* outError)
{
    const QString tier = decision.proxyTier;
    const bool needL2Relay = (tier == QLatin1String("L2") && m_sceneSettings.l2RelayMode != QLatin1String("system_proxy"));
    const bool needL2SysProxy = (tier == QLatin1String("L2") && m_sceneSettings.l2RelayMode == QLatin1String("system_proxy"));
    const bool needL3 = (tier == QLatin1String("L3"));
    const bool needLocalCore = needL2Relay || (needL3 && !activeProfilePath.isEmpty() && QFileInfo::exists(activeProfilePath));
    const QString targetKind = needL2Relay ? QStringLiteral("l2_relay")
        : (needLocalCore ? QStringLiteral("l3_full") : QStringLiteral("none"));
    const bool targetTun = needLocalCore && (needL2Relay || proxyCfg.l3TunEnabled);
    const bool targetSysProxy = needL2SysProxy || (needLocalCore && needL3 && proxyCfg.l3SystemProxy);
    const QString sysProxyAddr = needL2SysProxy
        ? QStringLiteral("%1:%2").arg(decision.matchedAnchorHost).arg(decision.matchedAnchorProxyPort > 0 ? decision.matchedAnchorProxyPort : 7890)
        : QStringLiteral("127.0.0.1:%1").arg(proxyCfg.mixedPort);

    const QString sig = QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8|%9|%10")
        .arg(tier, targetKind, decision.matchedAnchorHost)
        .arg(decision.matchedAnchorProxyPort)
        .arg(targetTun ? 1 : 0)
        .arg(targetSysProxy ? 1 : 0)
        .arg(proxyCfg.mixedPort)
        .arg(proxyCfg.apiPort)
        .arg(activeProfilePath, dynamicCidrs.join(QLatin1Char(',')));

    const bool coreAlive = m_proxyProcess.isRunning();
    if (!forceRestart && sig == m_lastAppliedProxySig && coreAlive == needLocalCore) {
        return true;
    }

    const auto markSelfNetMutation = [this]() {
        m_lastSelfNetMutationMs = QDateTime::currentMSecsSinceEpoch();
    };

    if (!needLocalCore) {
        if (m_proxyProcess.isRunning()) {
            markSelfNetMutation();
            m_proxyProcess.stop();
        }
        if (needL2SysProxy) {
            QString spErr;
            if (mh::applySystemProxy(sysProxyAddr, mh::defaultProxyOverrideList(), &spErr)) {
                m_sysProxyOwnedByPlugin = true;
            }
        } else if (m_sysProxyOwnedByPlugin) {
            mh::clearSystemProxy();
            m_sysProxyOwnedByPlugin = false;
        }
        if (proxyCfg.flushDnsOnSwitch) {
            mh::flushWindowsDnsCache();
        }
        m_lastAppliedProxySig = sig;
        const bool sysActive = needL2SysProxy;
        QMetaObject::invokeMethod(this, [this, sysActive]() {
            m_proxyCoreRunning = false;
            m_tunActive = false;
            m_sysProxyActive = sysActive;
            m_activeRuntimeKind = QStringLiteral("none");
            m_localLiveProxyGroups.clear();
            rebuildDisplayedProxies();
            emit proxyRuntimeChanged();
        }, Qt::QueuedConnection);
        return true;
    }

    if (!m_proxyProcess.executableExists()) {
        if (outError) {
            *outError = QStringLiteral("未找到 mihomo.exe，请检查插件安装完整性");
        }
        return false;
    }

    // Build merged config with dynamic EasyTier CIDRs excluded
    mh::RuntimeConfigRequest req;
    req.kind = targetKind;
    req.relayHost = decision.matchedAnchorHost;
    req.relayPort = decision.matchedAnchorProxyPort > 0 ? decision.matchedAnchorProxyPort : 7890;
    req.controllerListen = QStringLiteral("127.0.0.1:%1").arg(proxyCfg.apiPort);
    req.controllerSecret = m_controllerSecret;
    req.mixedPort = proxyCfg.mixedPort;
    req.allowLan = proxyCfg.allowLan;
    req.mode = proxyCfg.proxyMode;
    req.enableTun = targetTun;
    req.tunStack = proxyCfg.tunStack;
    req.easytierCoexist = proxyCfg.easytierCoexist;
    req.excludeCidrs = proxyCfg.excludeCidrs;
    for (const QString& cidr : dynamicCidrs) {
        if (!req.excludeCidrs.contains(cidr)) {
            req.excludeCidrs.append(cidr);
        }
    }
    req.bypassProcesses = proxyCfg.bypassProcesses;
    if (!req.bypassProcesses.contains(QStringLiteral("EasyTierWorker.exe"))) {
        req.bypassProcesses.append(QStringLiteral("EasyTierWorker.exe"));
    }
    if (!req.bypassProcesses.contains(QStringLiteral("NetPlugin.exe"))) {
        req.bypassProcesses.append(QStringLiteral("NetPlugin.exe"));
    }
    req.fakeIpFilters = proxyCfg.fakeIpFilters;
    req.customOverrideYaml = proxyCfg.customOverrideYaml;

    QString generatedYaml;
    if (targetKind == QLatin1String("l2_relay")) {
        generatedYaml = mh::generateL2RelayConfig(req);
    } else {
        QFile baseFile(activeProfilePath);
        if (!baseFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (outError) {
                *outError = QStringLiteral("无法读取当前订阅配置文件");
            }
            return false;
        }
        generatedYaml = mh::mergeL3RuntimeConfig(QString::fromUtf8(baseFile.readAll()), req);
    }

    const QString workDir = runtimeWorkDirPath();
    QDir().mkpath(workDir);
    const QString outPath = QDir(workDir).filePath(
        targetKind == QLatin1String("l2_relay") ? QStringLiteral("runtime-l2.yaml") : QStringLiteral("runtime-l3.yaml"));
    {
        QFile outFile(outPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (outError) {
                *outError = QStringLiteral("写入运行时配置失败: %1").arg(outPath);
            }
            return false;
        }
        outFile.write(generatedYaml.toUtf8());
    }

    QString valErr;
    if (!m_proxyProcess.validateConfig(workDir, outPath, &valErr)) {
        if (outError) {
            *outError = QStringLiteral("配置校验失败: %1").arg(valErr);
        }
        return false;
    }

    markSelfNetMutation();
    const int goMemMiB = (targetKind == QLatin1String("l2_relay")) ? 25 : 40;
    QString startErr;
    if (!m_proxyProcess.start(workDir, outPath, &startErr, goMemMiB)) {
        if (outError) {
            *outError = startErr;
        }
        return false;
    }

    m_proxyApi.configure(QStringLiteral("127.0.0.1"), proxyCfg.apiPort, m_controllerSecret);

    if (targetSysProxy) {
        if (mh::applySystemProxy(sysProxyAddr, mh::defaultProxyOverrideList())) {
            m_sysProxyOwnedByPlugin = true;
        }
    } else if (m_sysProxyOwnedByPlugin) {
        mh::clearSystemProxy();
        m_sysProxyOwnedByPlugin = false;
    }

    if (proxyCfg.flushDnsOnSwitch) {
        mh::flushWindowsDnsCache();
    }

    m_lastAppliedProxySig = sig;
    QMetaObject::invokeMethod(this, [this, targetKind, targetTun, targetSysProxy]() {
        m_proxyCoreRunning = true;
        m_tunActive = targetTun;
        m_sysProxyActive = targetSysProxy;
        m_activeRuntimeKind = targetKind;
        m_prevSampleEpochMs = 0;
        rebuildDisplayedProxies();
        emit proxyRuntimeChanged();
    }, Qt::QueuedConnection);

    return true;
}

void NetController::stopProxyOnWorker(bool flushDns)
{
    m_lastSelfNetMutationMs = QDateTime::currentMSecsSinceEpoch();
    if (m_proxyProcess.isRunning()) {
        m_proxyProcess.stop();
    }
    if (m_sysProxyOwnedByPlugin) {
        mh::clearSystemProxy();
        m_sysProxyOwnedByPlugin = false;
    }
    if (flushDns) {
        mh::flushWindowsDnsCache();
    }
    m_lastAppliedProxySig.clear();
    QMetaObject::invokeMethod(this, [this]() {
        m_proxyCoreRunning = false;
        m_tunActive = false;
        m_sysProxyActive = false;
        m_activeRuntimeKind = QStringLiteral("none");
        m_localLiveProxyGroups.clear();
        rebuildDisplayedProxies();
        emit proxyRuntimeChanged();
    }, Qt::QueuedConnection);
}

void NetController::toggleProxy()
{
    if (m_proxyCoreRunning || m_sysProxyActive) {
        // Switch override to standby (or mesh_only if mesh is running)
        const QString nextOverride = (m_meshRunningCount > 0)
            ? QStringLiteral("mesh_only")
            : QStringLiteral("standby");
        setSceneOverride(nextOverride);
        return;
    }

    if (m_sceneSettings.globalOverride == QLatin1String("standby")
        || m_sceneSettings.globalOverride == QLatin1String("mesh_only")) {
        setSceneOverride(QStringLiteral("auto"));
        return;
    }

    // If currently in L1 standby and user clicks start, force local proxy (proxy_only)
    setSceneOverride(QStringLiteral("proxy_only"));
}

void NetController::setProxyOutboundMode(const QString& mode)
{
    const QString norm = mode.trimmed().toLower();
    if (norm != QLatin1String("rule") && norm != QLatin1String("global") && norm != QLatin1String("direct")) {
        return;
    }
    m_proxySettings.proxyMode = norm;
    saveProxySettingsToDisk();
    emit proxyRuntimeChanged();
    emit proxySettingsChanged();

    const bool useLocal = m_proxyCoreRunning && m_activeRuntimeKind == QLatin1String("l3_full");
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, norm, useLocal, gw]() {
        QString err;
        bool ok = false;
        if (useLocal) {
            ok = m_proxyApi.patchConfig(QJsonObject{{QStringLiteral("mode"), norm}}, &err);
        } else if (gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            ok = sideApi.patchConfig(QJsonObject{{QStringLiteral("mode"), norm}}, &err);
        } else {
            ok = true;
        }
        QMetaObject::invokeMethod(this, [self, ok, err, norm]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("切换出站模式失败: %1").arg(err), true);
            } else {
                self->setStatus(QStringLiteral("已切换出站模式: %1").arg(norm.toUpper()), false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::setSystemProxyEnabled(bool enabled)
{
    m_proxySettings.l3SystemProxy = enabled;
    saveProxySettingsToDisk();
    emit proxySettingsChanged();

    const QString addr = (m_sceneDecision.proxyTier == QLatin1String("L2") && !m_proxyCoreRunning && !m_sceneDecision.matchedAnchorHost.isEmpty())
        ? QStringLiteral("%1:%2").arg(m_sceneDecision.matchedAnchorHost).arg(m_sceneDecision.matchedAnchorProxyPort > 0 ? m_sceneDecision.matchedAnchorProxyPort : 7890)
        : QStringLiteral("127.0.0.1:%1").arg(m_proxySettings.mixedPort);
    const QPointer<NetController> self(this);

    enqueueTask([this, self, enabled, addr]() {
        QString err;
        bool ok = false;
        if (enabled) {
            ok = mh::applySystemProxy(addr, mh::defaultProxyOverrideList(), &err);
            if (ok) {
                m_sysProxyOwnedByPlugin = true;
            }
        } else {
            ok = mh::clearSystemProxy(&err);
            if (ok) {
                m_sysProxyOwnedByPlugin = false;
            }
        }
        QMetaObject::invokeMethod(this, [self, ok, enabled, err]() {
            if (!self) {
                return;
            }
            if (ok) {
                self->m_sysProxyActive = enabled;
                emit self->proxyRuntimeChanged();
                self->setStatus(enabled ? QStringLiteral("已开启系统代理") : QStringLiteral("已关闭系统代理"), false);
            } else {
                self->setStatus(QStringLiteral("切换系统代理失败: %1").arg(err), true);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::setTunEnabled(bool enabled)
{
    m_proxySettings.l3TunEnabled = enabled;
    saveProxySettingsToDisk();
    emit proxySettingsChanged();

    if (m_proxyCoreRunning) {
        restartProxyCore();
    } else {
        m_tunActive = false;
        emit proxyRuntimeChanged();
    }
}

void NetController::setProxySourceMode(const QString& mode)
{
    const QString norm = mode.trimmed().toLower();
    if (norm != QLatin1String("auto") && norm != QLatin1String("gateway") && norm != QLatin1String("local")) {
        return;
    }
    if (m_proxySourceMode == norm) {
        return;
    }
    m_proxySourceMode = norm;
    saveGeneralSettings();
    rebuildDisplayedProxies();
    pollTelemetryAsync(true);
}

void NetController::selectProxyGroup(const QString& groupName)
{
    if (m_selectedGroupName == groupName) {
        return;
    }
    m_selectedGroupName = groupName;
    syncSelectedGroupNodes();
    emit proxiesChanged();
}

void NetController::selectProxyNode(const QString& groupName, const QString& nodeName)
{
    if (groupName.trimmed().isEmpty() || nodeName.trimmed().isEmpty()) {
        return;
    }
    if (!proxyInteractive()) {
        setStatus(QStringLiteral("当前为离线预览模式，请切换至旁路由或启动本机核心"), true);
        return;
    }

    const bool useGateway = (m_effectiveProxySource == QLatin1String("gateway"));
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, useGateway, gw, groupName, nodeName]() {
        QString err;
        bool ok = false;
        if (useGateway && gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            ok = sideApi.selectProxy(groupName, nodeName, &err);
        } else {
            ok = m_proxyApi.selectProxy(groupName, nodeName, &err);
        }

        QMetaObject::invokeMethod(this, [self, ok, err, groupName, nodeName, useGateway]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("切换节点失败: %1").arg(err), true);
                return;
            }
            auto updateList = [&](QList<mh::ProxyGroupInfo>& list) {
                for (mh::ProxyGroupInfo& g : list) {
                    if (g.name == groupName) {
                        g.current = nodeName;
                        for (mh::ProxyNodeInfo& n : g.nodes) {
                            n.selected = (n.name == nodeName);
                        }
                    }
                }
            };
            if (useGateway) {
                updateList(self->m_gatewayProxyGroups);
            } else {
                updateList(self->m_localLiveProxyGroups);
            }
            self->rebuildDisplayedProxies();
            self->setStatus(QStringLiteral("已切换 %1 -> %2").arg(groupName, nodeName), false);
        }, Qt::QueuedConnection);
    });
}

void NetController::testProxyNodeDelay(const QString& nodeName)
{
    if (nodeName.trimmed().isEmpty() || !proxyInteractive()) {
        return;
    }
    const bool useGateway = (m_effectiveProxySource == QLatin1String("gateway"));
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, useGateway, gw, nodeName]() {
        QString err;
        int ms = 0;
        const QString url = QStringLiteral("https://www.gstatic.com/generate_204");
        if (useGateway && gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            ms = sideApi.testProxyDelay(nodeName, url, 5000, &err);
        } else {
            ms = m_proxyApi.testProxyDelay(nodeName, url, 5000, &err);
        }

        QMetaObject::invokeMethod(this, [self, useGateway, nodeName, ms, err]() {
            if (!self) {
                return;
            }
            auto applyDelay = [&](QList<mh::ProxyGroupInfo>& list) {
                for (mh::ProxyGroupInfo& g : list) {
                    for (mh::ProxyNodeInfo& n : g.nodes) {
                        if (n.name == nodeName) {
                            n.delayMs = ms;
                        }
                    }
                }
            };
            if (useGateway) {
                applyDelay(self->m_gatewayProxyGroups);
            } else {
                applyDelay(self->m_localLiveProxyGroups);
            }
            self->rebuildDisplayedProxies();
            if (ms > 0) {
                self->setStatus(QStringLiteral("%1 延迟 %2 ms").arg(nodeName).arg(ms), false);
            } else {
                self->setStatus(QStringLiteral("%1 测速超时").arg(nodeName), true);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::testCurrentGroupDelays(const QString& groupName)
{
    const QString targetGroup = groupName.trimmed().isEmpty() ? m_selectedGroupName : groupName.trimmed();
    if (targetGroup.isEmpty() || !proxyInteractive()) {
        return;
    }
    const bool useGateway = (m_effectiveProxySource == QLatin1String("gateway"));
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, useGateway, gw, targetGroup]() {
        QString err;
        QMap<QString, int> delays;
        const QString url = QStringLiteral("https://www.gstatic.com/generate_204");
        if (useGateway && gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            delays = sideApi.testGroupDelay(targetGroup, url, 5000, &err);
        } else {
            delays = m_proxyApi.testGroupDelay(targetGroup, url, 5000, &err);
        }

        QMetaObject::invokeMethod(this, [self, useGateway, targetGroup, delays, err]() {
            if (!self) {
                return;
            }
            if (!err.isEmpty() && delays.isEmpty()) {
                self->setStatus(QStringLiteral("测速失败: %1").arg(err), true);
                return;
            }
            auto applyDelays = [&](QList<mh::ProxyGroupInfo>& list) {
                for (mh::ProxyGroupInfo& g : list) {
                    if (g.name == targetGroup) {
                        for (mh::ProxyNodeInfo& n : g.nodes) {
                            const auto it = delays.constFind(n.name);
                            n.delayMs = (it != delays.constEnd()) ? it.value() : 0;
                        }
                    }
                }
            };
            if (useGateway) {
                applyDelays(self->m_gatewayProxyGroups);
            } else {
                applyDelays(self->m_localLiveProxyGroups);
            }
            self->rebuildDisplayedProxies();
            self->setStatus(QStringLiteral("已完成 %1 测速（%2 个可用）").arg(targetGroup).arg(delays.size()), false);
        }, Qt::QueuedConnection);
    });
}

void NetController::testConnectivity()
{
    if (m_shuttingDown) {
        return;
    }
    if (m_connectivityInFlight.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    m_lastConnectivityTestMs = QDateTime::currentMSecsSinceEpoch();

    QString proxyServer;
    if (m_proxyCoreRunning) {
        proxyServer = QStringLiteral("127.0.0.1:%1").arg(m_proxySettings.mixedPort);
    } else if (m_sceneDecision.proxyTier == QLatin1String("L2") && !m_sceneDecision.matchedAnchorHost.isEmpty()) {
        proxyServer = QStringLiteral("%1:%2")
            .arg(m_sceneDecision.matchedAnchorHost)
            .arg(m_sceneDecision.matchedAnchorProxyPort > 0 ? m_sceneDecision.matchedAnchorProxyPort : 7890);
    }
    const QPointer<NetController> self(this);

    std::thread([self, proxyServer]() {
        const int gMs = mh::MihomoApiClient::probeHttpsEndpointLatency(
            QStringLiteral("https://www.google.com/generate_204"), proxyServer, 2500);
        const int ghMs = mh::MihomoApiClient::probeHttpsEndpointLatency(
            QStringLiteral("https://api.github.com"), proxyServer, 2500);
        if (QCoreApplication* app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, [self, gMs, ghMs]() {
                if (!self) {
                    return;
                }
                self->m_connectivityInFlight.store(false, std::memory_order_release);
                if (self->m_shuttingDown) {
                    return;
                }
                self->m_googleDelayMs = gMs;
                self->m_githubDelayMs = ghMs;
                self->m_lastConnectivityTestMs = QDateTime::currentMSecsSinceEpoch();
                emit self->healthChanged();
            }, Qt::QueuedConnection);
        }
    }).detach();
}

void NetController::addRemoteProfile(const QString& name, const QString& url)
{
    const QString trimmedUrl = url.trimmed();
    if (trimmedUrl.isEmpty()) {
        setStatus(QStringLiteral("请输入订阅链接"), true);
        return;
    }
    const QString desiredName = name.trimmed();
    QString proxyServer;
    if (m_proxyCoreRunning) {
        proxyServer = QStringLiteral("127.0.0.1:%1").arg(m_proxySettings.mixedPort);
    } else if (!m_sceneDecision.matchedAnchorHost.isEmpty()) {
        proxyServer = QStringLiteral("%1:%2")
            .arg(m_sceneDecision.matchedAnchorHost)
            .arg(m_sceneDecision.matchedAnchorProxyPort > 0 ? m_sceneDecision.matchedAnchorProxyPort : 7890);
    }
    const QPointer<NetController> self(this);

    enqueueTask([this, self, desiredName, trimmedUrl, proxyServer]() {
        mh::SubscriptionFetchResult res = mh::MihomoApiClient::downloadSubscription(trimmedUrl, proxyServer, 15000);
        if (!res.ok && !proxyServer.isEmpty()) {
            res = mh::MihomoApiClient::downloadSubscription(trimmedUrl, QString(), 15000);
        }
        QMetaObject::invokeMethod(this, [self, res, desiredName, trimmedUrl]() {
            if (!self) {
                return;
            }
            if (!res.ok) {
                self->setStatus(QStringLiteral("订阅下载失败: %1").arg(res.error), true);
                return;
            }
            mh::ProfileEntry entry;
            entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            entry.name = !desiredName.isEmpty() ? desiredName
                : (!res.suggestedName.isEmpty() ? QFileInfo(res.suggestedName).completeBaseName() : QStringLiteral("远程订阅"));
            entry.sourceType = QStringLiteral("remote");
            entry.subscriptionUrl = trimmedUrl;
            entry.fileName = normalizeProfileFileName(entry.id);
            entry.lastUpdatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            entry.proxyCount = mh::countProxiesInYaml(res.yamlContent);
            entry.usage = res.usage;

            QDir().mkpath(self->profilesDirPath());
            QFile out(QDir(self->profilesDirPath()).filePath(entry.fileName));
            if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                self->setStatus(QStringLiteral("保存订阅文件失败"), true);
                return;
            }
            out.write(res.yamlContent.toUtf8());
            out.close();

            self->m_profiles.append(entry);
            self->m_selectedProfileId = entry.id;
            self->saveProfilesToDisk();
            self->saveGeneralSettings();
            if (self->m_profileModel) {
                self->m_profileModel->setProfiles(self->m_profiles, self->m_selectedProfileId);
            }
            self->reloadLocalProfilePreview();
            emit self->profilesChanged();
            self->setStatus(QStringLiteral("已导入订阅 %1（%2 个节点）").arg(entry.name).arg(entry.proxyCount), false);
            if (self->m_proxyCoreRunning && self->m_activeRuntimeKind == QLatin1String("l3_full")) {
                self->restartProxyCore();
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::importLocalProfile()
{
    setDialogOpen(true);
    const QString srcPath = pickOpenYamlFileDialog();
    setDialogOpen(false);
    if (srcPath.isEmpty()) {
        return;
    }
    QFile in(srcPath);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStatus(QStringLiteral("无法读取配置文件: %1").arg(srcPath), true);
        return;
    }
    const QString yaml = QString::fromUtf8(in.readAll());
    mh::ProfileEntry entry;
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.name = QFileInfo(srcPath).completeBaseName();
    if (entry.name.isEmpty()) {
        entry.name = QStringLiteral("本地配置");
    }
    entry.sourceType = QStringLiteral("local");
    entry.fileName = normalizeProfileFileName(entry.id);
    entry.lastUpdatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    entry.proxyCount = mh::countProxiesInYaml(yaml);

    QDir().mkpath(profilesDirPath());
    QFile out(QDir(profilesDirPath()).filePath(entry.fileName));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("写入配置副本失败"), true);
        return;
    }
    out.write(yaml.toUtf8());
    out.close();

    m_profiles.append(entry);
    m_selectedProfileId = entry.id;
    saveProfilesToDisk();
    saveGeneralSettings();
    if (m_profileModel) {
        m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
    }
    reloadLocalProfilePreview();
    emit profilesChanged();
    setStatus(QStringLiteral("已导入本地配置 %1（%2 个节点）").arg(entry.name).arg(entry.proxyCount), false);
}

void NetController::createBlankProfile()
{
    const QString yaml = mh::buildDefaultTemplateProfileYaml();
    mh::ProfileEntry entry;
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.name = QStringLiteral("空白模板 %1").arg(m_profiles.size() + 1);
    entry.sourceType = QStringLiteral("local");
    entry.fileName = normalizeProfileFileName(entry.id);
    entry.lastUpdatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    entry.proxyCount = mh::countProxiesInYaml(yaml);

    QDir().mkpath(profilesDirPath());
    QFile out(QDir(profilesDirPath()).filePath(entry.fileName));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("创建模板配置失败"), true);
        return;
    }
    out.write(yaml.toUtf8());
    out.close();

    m_profiles.append(entry);
    m_selectedProfileId = entry.id;
    saveProfilesToDisk();
    saveGeneralSettings();
    if (m_profileModel) {
        m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
    }
    reloadLocalProfilePreview();
    emit profilesChanged();
    setStatus(QStringLiteral("已创建空白配置模板"), false);
}

void NetController::activateProfile(const QString& profileId)
{
    bool found = false;
    for (const mh::ProfileEntry& p : m_profiles) {
        if (p.id == profileId) {
            found = true;
            break;
        }
    }
    if (!found) {
        return;
    }
    m_selectedProfileId = profileId;
    saveGeneralSettings();
    if (m_profileModel) {
        m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
    }
    reloadLocalProfilePreview();
    emit profilesChanged();
    setStatus(QStringLiteral("已切换当前配置: %1").arg(activeProfileName()), false);
    if (m_proxyCoreRunning && m_activeRuntimeKind == QLatin1String("l3_full")) {
        restartProxyCore();
    }
}

void NetController::updateProfile(const QString& profileId)
{
    QString url;
    QString fileName;
    for (const mh::ProfileEntry& p : m_profiles) {
        if (p.id == profileId) {
            url = p.subscriptionUrl;
            fileName = p.fileName;
            break;
        }
    }
    if (url.trimmed().isEmpty()) {
        setStatus(QStringLiteral("该配置不是远程订阅，无法更新"), true);
        return;
    }
    QString proxyServer;
    if (m_proxyCoreRunning) {
        proxyServer = QStringLiteral("127.0.0.1:%1").arg(m_proxySettings.mixedPort);
    } else if (!m_sceneDecision.matchedAnchorHost.isEmpty()) {
        proxyServer = QStringLiteral("%1:%2")
            .arg(m_sceneDecision.matchedAnchorHost)
            .arg(m_sceneDecision.matchedAnchorProxyPort > 0 ? m_sceneDecision.matchedAnchorProxyPort : 7890);
    }
    const QPointer<NetController> self(this);

    enqueueTask([this, self, profileId, url, fileName, proxyServer]() {
        mh::SubscriptionFetchResult res = mh::MihomoApiClient::downloadSubscription(url, proxyServer, 15000);
        if (!res.ok && !proxyServer.isEmpty()) {
            res = mh::MihomoApiClient::downloadSubscription(url, QString(), 15000);
        }
        QMetaObject::invokeMethod(this, [self, profileId, fileName, res]() {
            if (!self) {
                return;
            }
            for (mh::ProfileEntry& p : self->m_profiles) {
                if (p.id != profileId) {
                    continue;
                }
                if (!res.ok) {
                    p.lastError = res.error;
                    self->saveProfilesToDisk();
                    if (self->m_profileModel) {
                        self->m_profileModel->setProfiles(self->m_profiles, self->m_selectedProfileId);
                    }
                    emit self->profilesChanged();
                    self->setStatus(QStringLiteral("更新订阅失败: %1").arg(res.error), true);
                    return;
                }
                QDir().mkpath(self->profilesDirPath());
                QFile out(QDir(self->profilesDirPath()).filePath(fileName));
                if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    out.write(res.yamlContent.toUtf8());
                    out.close();
                }
                p.lastUpdatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                p.proxyCount = mh::countProxiesInYaml(res.yamlContent);
                p.lastError.clear();
                if (res.usage.valid) {
                    p.usage = res.usage;
                }
                self->saveProfilesToDisk();
                if (self->m_profileModel) {
                    self->m_profileModel->setProfiles(self->m_profiles, self->m_selectedProfileId);
                }
                if (profileId == self->m_selectedProfileId) {
                    self->reloadLocalProfilePreview();
                    if (self->m_proxyCoreRunning && self->m_activeRuntimeKind == QLatin1String("l3_full")) {
                        self->restartProxyCore();
                    }
                }
                emit self->profilesChanged();
                self->setStatus(QStringLiteral("已更新订阅 %1（%2 个节点）").arg(p.name).arg(p.proxyCount), false);
                return;
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::deleteProfile(const QString& profileId)
{
    for (qsizetype i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles.at(i).id == profileId) {
            const QString fileName = m_profiles.at(i).fileName;
            m_profiles.removeAt(i);
            if (!fileName.isEmpty()) {
                QFile::remove(QDir(profilesDirPath()).filePath(fileName));
            }
            if (m_selectedProfileId == profileId) {
                m_selectedProfileId = m_profiles.isEmpty() ? QString() : m_profiles.first().id;
            }
            saveProfilesToDisk();
            saveGeneralSettings();
            if (m_profileModel) {
                m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
            }
            reloadLocalProfilePreview();
            emit profilesChanged();
            setStatus(QStringLiteral("已删除配置文件"), false);
            return;
        }
    }
}

QString NetController::readProfileYaml(const QString& profileId) const
{
    for (const mh::ProfileEntry& p : m_profiles) {
        if (p.id == profileId) {
            QFile f(QDir(profilesDirPath()).filePath(p.fileName));
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                return QString::fromUtf8(f.readAll());
            }
        }
    }
    return {};
}

void NetController::saveProfileYaml(const QString& profileId, const QString& yamlText)
{
    for (mh::ProfileEntry& p : m_profiles) {
        if (p.id == profileId) {
            QDir().mkpath(profilesDirPath());
            QFile f(QDir(profilesDirPath()).filePath(p.fileName));
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                setStatus(QStringLiteral("保存 YAML 失败"), true);
                return;
            }
            f.write(yamlText.toUtf8());
            f.close();
            p.proxyCount = mh::countProxiesInYaml(yamlText);
            p.lastUpdatedUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            saveProfilesToDisk();
            if (m_profileModel) {
                m_profileModel->setProfiles(m_profiles, m_selectedProfileId);
            }
            if (profileId == m_selectedProfileId) {
                reloadLocalProfilePreview();
                if (m_proxyCoreRunning && m_activeRuntimeKind == QLatin1String("l3_full")) {
                    restartProxyCore();
                }
            }
            emit profilesChanged();
            setStatus(QStringLiteral("已保存配置文件（%1 个节点）").arg(p.proxyCount), false);
            return;
        }
    }
}

void NetController::saveProxySettings(const QVariantMap& cfg)
{
    mh::AdaptiveSettings merged = m_proxySettings;
    const mh::AdaptiveSettings incoming = mh::AdaptiveSettings::fromVariantMap(cfg);
    if (cfg.contains(QStringLiteral("mixedPort"))) {
        merged.mixedPort = incoming.mixedPort;
    }
    if (cfg.contains(QStringLiteral("apiPort"))) {
        merged.apiPort = incoming.apiPort;
    }
    if (cfg.contains(QStringLiteral("allowLan"))) {
        merged.allowLan = incoming.allowLan;
    }
    if (cfg.contains(QStringLiteral("tunStack"))) {
        merged.tunStack = incoming.tunStack;
    }
    if (cfg.contains(QStringLiteral("l3TunEnabled"))) {
        merged.l3TunEnabled = incoming.l3TunEnabled;
    }
    if (cfg.contains(QStringLiteral("l3SystemProxy"))) {
        merged.l3SystemProxy = incoming.l3SystemProxy;
    }
    if (cfg.contains(QStringLiteral("proxyMode"))) {
        merged.proxyMode = incoming.proxyMode;
    }
    if (cfg.contains(QStringLiteral("flushDnsOnSwitch"))) {
        merged.flushDnsOnSwitch = incoming.flushDnsOnSwitch;
    }
    if (cfg.contains(QStringLiteral("easytierCoexist"))) {
        merged.easytierCoexist = incoming.easytierCoexist;
    }
    if (cfg.contains(QStringLiteral("excludeCidrs")) || cfg.contains(QStringLiteral("excludeCidrsText"))) {
        merged.excludeCidrs = incoming.excludeCidrs;
    }
    if (cfg.contains(QStringLiteral("bypassProcesses")) || cfg.contains(QStringLiteral("bypassProcessesText"))) {
        merged.bypassProcesses = incoming.bypassProcesses;
    }
    if (cfg.contains(QStringLiteral("fakeIpFilters")) || cfg.contains(QStringLiteral("fakeIpFiltersText"))) {
        merged.fakeIpFilters = incoming.fakeIpFilters;
    }
    if (cfg.contains(QStringLiteral("customOverrideYaml"))) {
        merged.customOverrideYaml = incoming.customOverrideYaml;
    }

    m_proxySettings = merged;
    saveProxySettingsToDisk();
    emit proxySettingsChanged();
    emit proxyRuntimeChanged();
    setStatus(QStringLiteral("已保存代理核心设置"), false);

    if (m_proxyCoreRunning) {
        restartProxyCore();
    }
}

void NetController::closeConnection(const QString& connId)
{
    if (connId.trimmed().isEmpty()) {
        return;
    }
    const bool useLocal = m_proxyCoreRunning;
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, useLocal, gw, connId]() {
        QString err;
        bool ok = false;
        if (useLocal) {
            ok = m_proxyApi.closeConnection(connId, &err);
        } else if (gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            ok = sideApi.closeConnection(connId, &err);
        }
        QMetaObject::invokeMethod(this, [self, ok, err]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("断开连接失败: %1").arg(err), true);
            } else {
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::closeAllConnections()
{
    const bool useLocal = m_proxyCoreRunning;
    const GatewayEndpoint gw = resolveGatewayEndpoint();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, useLocal, gw]() {
        QString err;
        bool ok = false;
        if (useLocal) {
            ok = m_proxyApi.closeAllConnections(&err);
        } else if (gw.valid) {
            mh::MihomoApiClient sideApi;
            sideApi.configure(gw.host, gw.apiPort, gw.secret);
            ok = sideApi.closeAllConnections(&err);
        }
        QMetaObject::invokeMethod(this, [self, ok, err]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("断开全部连接失败: %1").arg(err), true);
            } else {
                self->m_allConnections.clear();
                self->rebuildFilteredConnections();
                emit self->connectionsChanged();
                self->setStatus(QStringLiteral("已断开全部活跃连接"), false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::clearLogs()
{
    if (m_logModel) {
        m_logModel->clearLogs();
    }
}

void NetController::restartProxyCore()
{
    const SceneDecision decision = m_sceneDecision;
    const mh::AdaptiveSettings proxyCfg = m_proxySettings;
    const QStringList cidrs = m_sceneSettings.autoSyncMeshRoutes ? m_dynamicMeshCidrs : QStringList{};
    const QString profilePath = activeProfileFilePath();
    const QPointer<NetController> self(this);

    enqueueTask([this, self, decision, proxyCfg, cidrs, profilePath]() {
        SceneDecision effective = decision;
        if (effective.proxyTier == QLatin1String("standby") || effective.proxyTier == QLatin1String("L1")) {
            effective.proxyTier = QStringLiteral("L3");
        }
        QString err;
        const bool ok = applyProxyPlanOnWorker(effective, proxyCfg, cidrs, profilePath, true, &err);
        QMetaObject::invokeMethod(this, [self, ok, err]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("重启代理核心失败: %1").arg(err), true);
            } else {
                self->setStatus(QStringLiteral("已重启 Mihomo 代理核心"), false);
                self->pollTelemetryAsync(true);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::stopProxyCore()
{
    const bool flushDns = m_proxySettings.flushDnsOnSwitch;
    const QPointer<NetController> self(this);
    enqueueTask([this, self, flushDns]() {
        stopProxyOnWorker(flushDns);
        QMetaObject::invokeMethod(this, [self]() {
            if (self) {
                self->setStatus(QStringLiteral("已停止 Mihomo 代理核心"), false);
            }
        }, Qt::QueuedConnection);
    });
}

} // namespace net
