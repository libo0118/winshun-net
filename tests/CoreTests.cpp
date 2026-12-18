#include "easytier/EasyTierModels.h"
#include "mihomo/LanDetector.h"
#include "mihomo/MihomoModels.h"
#include "mihomo/YamlMerger.h"
#include "net/MigrationHelper.h"
#include "net/SceneEngine.h"
#include "net/UnifiedTheme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line, const QString& detail = {})
{
    if (!cond) {
        ++g_failures;
        std::cerr << "[FAIL] CoreTests.cpp:" << line << " -> " << expr;
        if (!detail.isEmpty()) {
            std::cerr << " (" << detail.toStdString() << ")";
        }
        std::cerr << "\n";
    }
}

#define NET_ASSERT(cond) check((cond), #cond, __LINE__)
#define NET_ASSERT_MSG(cond, msg) check((cond), #cond, __LINE__, (msg))

mh::SideRouterProbeResult makeProbe(
    const QString& name,
    const QString& host,
    bool sameSubnet,
    bool isDefaultGateway,
    bool proxyReachable,
    bool apiReachable = false,
    const QString& viaIface = QStringLiteral("WLAN"))
{
    mh::SideRouterProbeResult p;
    p.anchorName = name;
    p.host = host;
    p.proxyPort = 7890;
    p.apiPort = 9090;
    p.sameSubnet = sameSubnet;
    p.isDefaultGateway = isDefaultGateway;
    p.proxyReachable = proxyReachable;
    p.apiReachable = apiReachable;
    p.viaInterface = (proxyReachable || apiReachable) ? viaIface : QString();
    p.latencyMs = (proxyReachable || apiReachable) ? 2 : -1;
    return p;
}

void testUnifiedTheme()
{
    net::UnifiedTheme theme;

    // Dark theme: FlClash 4-level neutral surfaces + Ocean Blue (proxy) + Emerald Teal (mesh)
    theme.updateFromAppearance(QStringLiteral("zh"), QStringLiteral("dark"), QJsonObject{});
    NET_ASSERT(theme.dark());
    NET_ASSERT(theme.page() == QColor(QStringLiteral("#FF111317")));
    NET_ASSERT(theme.sidebarBackground() == QColor(QStringLiteral("#FF16181D")));
    NET_ASSERT(theme.surface() == QColor(QStringLiteral("#FF1D2026")));
    NET_ASSERT(theme.cardSurface() == QColor(QStringLiteral("#FF262A32")));
    NET_ASSERT(theme.insetSurface() == QColor(QStringLiteral("#FF303540")));
    NET_ASSERT(theme.accent() == QColor(QStringLiteral("#FF4E8CFF")));
    NET_ASSERT(theme.meshAccent() == QColor(QStringLiteral("#FF2DD4BF")));
    NET_ASSERT(theme.meshAccentText() == QColor(QStringLiteral("#FF062A27")));
    NET_ASSERT(theme.cardBorder().isValid() && theme.cardBorder().alpha() > 0);

    // Light theme: FlClash 4-level neutral surfaces + Ocean Blue (proxy) + Emerald Teal (mesh)
    theme.updateFromAppearance(QStringLiteral("zh"), QStringLiteral("light"), QJsonObject{});
    NET_ASSERT(!theme.dark());
    NET_ASSERT(theme.page() == QColor(QStringLiteral("#FFEDF0F5")));
    NET_ASSERT(theme.sidebarBackground() == QColor(QStringLiteral("#FFE4E8F0")));
    NET_ASSERT(theme.surface() == QColor(QStringLiteral("#FFFFFFFF")));
    NET_ASSERT(theme.cardSurface() == QColor(QStringLiteral("#FFF2F5F9")));
    NET_ASSERT(theme.insetSurface() == QColor(QStringLiteral("#FFE6EBF2")));
    NET_ASSERT(theme.accent() == QColor(QStringLiteral("#FF1D68F5")));
    NET_ASSERT(theme.meshAccent() == QColor(QStringLiteral("#FF0D9488")));
    NET_ASSERT(theme.meshAccentText() == QColor(QStringLiteral("#FFFFFFFF")));
    NET_ASSERT(theme.cardBorder().isValid() && theme.cardBorder().alpha() > 0);

    // Typography & shared FlClash tokens
    NET_ASSERT(theme.fontSizeCaption() >= 12);
    NET_ASSERT(theme.fontSizeHero() == 26);
    NET_ASSERT(theme.fontSizeTitle() == 20);
    NET_ASSERT(theme.fontSizeBody() == 14);
    NET_ASSERT(theme.hairline().isValid() && theme.hairline().alpha() > 0);
    NET_ASSERT(theme.accentSoft().isValid() && theme.accentSoft().alpha() > 0);
    NET_ASSERT(theme.meshAccentSoft().isValid() && theme.meshAccentSoft().alpha() > 0);
    NET_ASSERT(theme.meshBlob().isValid() && theme.meshBlob().alpha() > 0);
    NET_ASSERT(theme.cardShadow().isValid() && theme.cardShadow().alpha() > 0);
    NET_ASSERT(theme.delayGood().isValid());
    NET_ASSERT(theme.delayWarn().isValid());
    NET_ASSERT(theme.delayBad().isValid());
}

void testSceneEngineAndDynamicCidrs()
{
    net::UnifiedSceneSettings cfg = net::UnifiedSceneSettings::defaults();
    NET_ASSERT(cfg.enabled);
    NET_ASSERT(cfg.autoSyncMeshRoutes);
    NET_ASSERT(cfg.anchors.size() >= 2);

    // JSON & VariantMap round-trip
    cfg.trustedGatewayMacs = {QStringLiteral("cc:d8:43:c7:5d:8d")};
    cfg.trustedSsids = {QStringLiteral("Lab-5G")};
    NET_ASSERT(net::UnifiedSceneSettings::fromJson(cfg.toJson()) == cfg);
    NET_ASSERT(net::UnifiedSceneSettings::fromVariantMap(cfg.toVariantMap()) == cfg);

    // 1. No network
    {
        mh::NetworkEnvironmentSnapshot env;
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, {});
        NET_ASSERT_MSG(d.sceneName == QLatin1String("no_network"), d.sceneName);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("standby"), d.proxyTier);
        NET_ASSERT(!d.meshShouldRun);
    }

    // 2. Home L1 (192.168.10.252 default gateway) -> L1 + EasyTier standby
    {
        mh::PhysicalInterfaceInfo nic;
        nic.ifIndex = 10;
        nic.friendlyName = QStringLiteral("WLAN");
        nic.localIpv4 = QStringLiteral("192.168.10.166");
        nic.prefixLength = 24;
        nic.gatewayIpv4 = QStringLiteral("192.168.10.252");
        nic.isDefaultRoute = true;

        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {nic};
        const QList<mh::SideRouterProbeResult> probes = {
            makeProbe(QStringLiteral("proxy-gw"), QStringLiteral("192.168.10.252"), true, true, true, true, QStringLiteral("WLAN")),
            makeProbe(QStringLiteral("office-proxy-gw"), QStringLiteral("192.168.6.252"), false, false, false),
        };
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, probes);
        NET_ASSERT_MSG(d.sceneName == QLatin1String("home"), d.sceneName);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("L1"), d.proxyTier);
        NET_ASSERT(d.meshShouldStandby);
        NET_ASSERT(!d.meshShouldRun);
        NET_ASSERT(d.matchedAnchorHost == QLatin1String("192.168.10.252"));
    }

    // 3. Office L1 (192.168.6.252 default gateway) -> L1 + EasyTier standby
    {
        mh::PhysicalInterfaceInfo nic;
        nic.ifIndex = 11;
        nic.friendlyName = QStringLiteral("以太网");
        nic.localIpv4 = QStringLiteral("192.168.6.100");
        nic.prefixLength = 24;
        nic.gatewayIpv4 = QStringLiteral("192.168.6.252");
        nic.isDefaultRoute = true;

        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {nic};
        const QList<mh::SideRouterProbeResult> probes = {
            makeProbe(QStringLiteral("proxy-gw"), QStringLiteral("192.168.10.252"), false, false, false),
            makeProbe(QStringLiteral("office-proxy-gw"), QStringLiteral("192.168.6.252"), true, true, true, true, QStringLiteral("以太网")),
        };
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, probes);
        NET_ASSERT_MSG(d.sceneName == QLatin1String("office"), d.sceneName);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("L1"), d.proxyTier);
        NET_ASSERT(d.meshShouldStandby);
        NET_ASSERT(!d.meshShouldRun);
        NET_ASSERT(d.matchedAnchorHost == QLatin1String("192.168.6.252"));
    }

    // 4. Same-subnet side-router (not default gateway) -> L2 + EasyTier standby
    {
        mh::PhysicalInterfaceInfo nic;
        nic.ifIndex = 12;
        nic.friendlyName = QStringLiteral("WLAN");
        nic.localIpv4 = QStringLiteral("192.168.10.166");
        nic.prefixLength = 24;
        nic.gatewayIpv4 = QStringLiteral("192.168.10.1");
        nic.isDefaultRoute = true;

        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {nic};
        const QList<mh::SideRouterProbeResult> probes = {
            makeProbe(QStringLiteral("proxy-gw"), QStringLiteral("192.168.10.252"), true, false, true, true, QStringLiteral("WLAN")),
            makeProbe(QStringLiteral("office-proxy-gw"), QStringLiteral("192.168.6.252"), false, false, false),
        };
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, probes);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("L2"), d.proxyTier);
        NET_ASSERT(d.meshShouldStandby);
        NET_ASSERT(!d.meshShouldRun);
        NET_ASSERT(d.matchedAnchorHost == QLatin1String("192.168.10.252"));
    }

    // 5. External network (even with reachable anchor over EasyTier loopback!) -> L3 + EasyTier run
    {
        mh::PhysicalInterfaceInfo nic;
        nic.ifIndex = 15;
        nic.friendlyName = QStringLiteral("WLAN");
        nic.localIpv4 = QStringLiteral("192.168.43.4");
        nic.prefixLength = 24;
        nic.gatewayIpv4 = QStringLiteral("192.168.43.1");
        nic.isDefaultRoute = true;

        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {nic};
        const QList<mh::SideRouterProbeResult> probes = {
            makeProbe(QStringLiteral("proxy-gw"), QStringLiteral("192.168.10.252"), false, false, true, true, QStringLiteral("WLAN")),
            makeProbe(QStringLiteral("office-proxy-gw"), QStringLiteral("192.168.6.252"), false, false, false),
        };
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, probes);
        NET_ASSERT_MSG(d.sceneName == QLatin1String("external"), d.sceneName);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("L3"), d.proxyTier);
        NET_ASSERT(!d.meshShouldStandby);
        NET_ASSERT(d.meshShouldRun);
    }

    // 5b. Multi-NIC WWAN default route + secondary WLAN on office subnet -> L3 + EasyTier run
    {
        mh::PhysicalInterfaceInfo wwan;
        wwan.ifIndex = 20;
        wwan.friendlyName = QStringLiteral("蜂窝网络");
        wwan.localIpv4 = QStringLiteral("10.7.52.56");
        wwan.prefixLength = 24;
        wwan.gatewayIpv4 = QStringLiteral("10.7.52.1");
        wwan.isWwan = true;
        wwan.isDefaultRoute = true;
        wwan.metric = 266;

        mh::PhysicalInterfaceInfo wlan;
        wlan.ifIndex = 33;
        wlan.friendlyName = QStringLiteral("WLAN");
        wlan.localIpv4 = QStringLiteral("192.168.6.166");
        wlan.prefixLength = 24;
        wlan.gatewayIpv4 = QStringLiteral("192.168.6.252");
        wlan.gatewayMac = QStringLiteral("cc:d8:43:c7:5d:8d");
        wlan.ssid = QStringLiteral("Lab-5G");
        wlan.isWifi = true;
        wlan.isDefaultRoute = false;
        wlan.metric = 501;

        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {wwan, wlan};
        const QList<mh::SideRouterProbeResult> probes = {
            makeProbe(QStringLiteral("proxy-gw"), QStringLiteral("192.168.10.252"), false, false, false),
            makeProbe(QStringLiteral("office-proxy-gw"), QStringLiteral("192.168.6.252"), true, true, true, true, QStringLiteral("WLAN")),
        };
        const net::SceneDecision d = net::SceneEngine::evaluate(cfg, env, probes);
        NET_ASSERT_MSG(d.sceneName == QLatin1String("external"), d.sceneName);
        NET_ASSERT_MSG(d.proxyTier == QLatin1String("L3"), d.proxyTier);
        NET_ASSERT(!d.meshShouldStandby);
        NET_ASSERT(d.meshShouldRun);
    }

    // 6. Manual overrides
    {
        mh::PhysicalInterfaceInfo nic;
        nic.ifIndex = 15;
        nic.friendlyName = QStringLiteral("WLAN");
        nic.localIpv4 = QStringLiteral("192.168.43.4");
        nic.prefixLength = 24;
        nic.gatewayIpv4 = QStringLiteral("192.168.43.1");
        nic.isDefaultRoute = true;
        mh::NetworkEnvironmentSnapshot env;
        env.interfaces = {nic};

        net::UnifiedSceneSettings proxyOnly = cfg;
        proxyOnly.globalOverride = QStringLiteral("proxy_only");
        const auto dProxy = net::SceneEngine::evaluate(proxyOnly, env, {});
        NET_ASSERT(dProxy.sceneName == QLatin1String("manual"));
        NET_ASSERT(dProxy.proxyTier == QLatin1String("L3"));
        NET_ASSERT(dProxy.meshShouldStandby && !dProxy.meshShouldRun);

        net::UnifiedSceneSettings meshOnly = cfg;
        meshOnly.globalOverride = QStringLiteral("mesh_only");
        const auto dMesh = net::SceneEngine::evaluate(meshOnly, env, {});
        NET_ASSERT(dMesh.sceneName == QLatin1String("manual"));
        NET_ASSERT(dMesh.proxyTier == QLatin1String("standby"));
        NET_ASSERT(!dMesh.meshShouldStandby && dMesh.meshShouldRun);

        net::UnifiedSceneSettings standby = cfg;
        standby.globalOverride = QStringLiteral("standby");
        const auto dOff = net::SceneEngine::evaluate(standby, env, {});
        NET_ASSERT(dOff.sceneName == QLatin1String("manual"));
        NET_ASSERT(dOff.proxyTier == QLatin1String("standby"));
        NET_ASSERT(dOff.meshShouldStandby && !dOff.meshShouldRun);
    }

    // 7. extractDynamicMeshCidrs extraction & deduplication
    {
        et::NetworkProfile activeProf = et::defaultProfile(QStringLiteral("mesh-main"));
        activeProf.desiredEnabled = true;
        activeProf.dhcp = false;
        activeProf.ipv4 = QStringLiteral("10.66.66.166");
        activeProf.networkLength = 24;
        activeProf.proxyCidrs = {
            QStringLiteral("192.168.10.0/24"),
            QStringLiteral("10.88.88.0/24->10.88.0.0/24"),
        };

        activeProf.peerUrls = {
            QStringLiteral("tcp://123.56.73.217:11010"),
            QStringLiteral("udp://192.168.43.1:11010"),
        };

        et::NetworkProfile disabledProf = et::defaultProfile(QStringLiteral("mesh-off"));
        disabledProf.desiredEnabled = false;
        disabledProf.dhcp = false;
        disabledProf.ipv4 = QStringLiteral("10.99.99.5");
        disabledProf.networkLength = 24;
        disabledProf.proxyCidrs = {QStringLiteral("172.31.0.0/16")};

        et::NetworkRuntimeInfo rt;
        rt.instanceName = QStringLiteral("mesh-main");
        rt.running = true;
        rt.virtualIpv4 = QStringLiteral("10.66.66.166/24");
        rt.proxyCidrs = {QStringLiteral("192.168.10.0/24")};

        et::PeerRuntimeInfo peer;
        peer.ipv4 = QStringLiteral("10.66.66.101/24");
        peer.proxyCidrs = {QStringLiteral("172.20.0.0/16"), QStringLiteral("192.168.10.0/24")};
        peer.remoteEndpoints = {
            QStringLiteral("182.200.225.166"),
            QStringLiteral("udp://39.144.54.56:11010"),
            QStringLiteral("udp://198.18.0.14:3478"),
            QStringLiteral("udp://10.66.66.102:11010"),
            QStringLiteral("udp://[240e:30f:cc2:7d00::1]:11010"),
        };
        rt.peers = {peer};

        et::RemoteConfigServerSettings remoteCfg;
        remoteCfg.enabled = true;
        remoteCfg.serverUrl = QStringLiteral("udp://123.56.73.217:22020/libo");

        QMap<QString, et::NetworkRuntimeInfo> runtimes;
        runtimes.insert(activeProf.instanceId, rt);

        const QStringList observedOuter = {
            QStringLiteral("182.200.225.166"),
            QStringLiteral("106.12.251.193"),
            QStringLiteral("198.18.0.14"),
        };
        const QStringList cidrs = net::SceneEngine::extractDynamicMeshCidrs(
            {activeProf, disabledProf}, runtimes, remoteCfg, observedOuter);
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("10.66.66.0/24")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("192.168.10.0/24")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("10.88.88.0/24")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("172.20.0.0/16")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("123.56.73.217/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("182.200.225.166/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("39.144.54.56/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(cidrs.contains(QStringLiteral("106.12.251.193/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(!cidrs.contains(QStringLiteral("198.18.0.14/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(!cidrs.contains(QStringLiteral("192.168.43.1/32")), cidrs.join(QLatin1Char(',')));
        NET_ASSERT_MSG(!cidrs.contains(QStringLiteral("172.31.0.0/16")), cidrs.join(QLatin1Char(',')));

        const QSet<QString> uniqueSet(cidrs.begin(), cidrs.end());
        NET_ASSERT(uniqueSet.size() == cidrs.size());
    }
}

void testYamlMergerWithDynamicMeshCidrs()
{
    const mh::AdaptiveSettings defaults = mh::AdaptiveSettings::defaults();

    mh::RuntimeConfigRequest req;
    req.kind = QStringLiteral("l3_full");
    req.controllerListen = QStringLiteral("127.0.0.1:19090");
    req.controllerSecret = QStringLiteral("net-secret-01");
    req.mixedPort = 7890;
    req.mode = QStringLiteral("rule");
    req.enableTun = true;
    req.tunStack = QStringLiteral("mixed");
    req.easytierCoexist = true;
    req.excludeCidrs = {
        QStringLiteral("10.66.66.0/24"),
        QStringLiteral("10.88.88.0/24"),
        QStringLiteral("172.20.0.0/16"),
    };
    req.bypassProcesses = {
        QStringLiteral("NetPlugin.exe"),
        QStringLiteral("EasyTierWorker.exe"),
    };
    req.fakeIpFilters = defaults.fakeIpFilters;

    const QString baseProfile = QStringLiteral(R"(port: 7890
ipv6: true
proxies:
- name: "HK-01"
  type: vless
  server: hk.example.com
  port: 443
proxy-groups:
- name: "PROXY"
  type: select
  proxies:
  - "HK-01"
  - DIRECT
rules:
- MATCH,PROXY
)");

    NET_ASSERT(mh::countProxiesInYaml(baseProfile) == 1);
    const QList<mh::ProxyGroupInfo> groups = mh::parseProfileProxiesFromYaml(baseProfile);
    NET_ASSERT(groups.size() == 1 && groups.at(0).nodes.size() == 2);

    const QString merged = mh::mergeL3RuntimeConfig(baseProfile, req);
    NET_ASSERT(merged.contains(QStringLiteral("unified-delay: true")));
    NET_ASSERT(merged.contains(QStringLiteral("tcp-concurrent: true")));
    NET_ASSERT(merged.contains(QStringLiteral("ipv6: false")));
    NET_ASSERT(merged.contains(QStringLiteral("geodata-loader: memconservative")));
    NET_ASSERT(merged.contains(QStringLiteral("store-fake-ip: false")));
    NET_ASSERT(merged.contains(QStringLiteral("endpoint-independent-nat: true")));
    NET_ASSERT(merged.contains(QStringLiteral("+.stun.*.*")));
    NET_ASSERT(merged.contains(QStringLiteral("+.stun.*.*.*")));
    NET_ASSERT(merged.contains(QStringLiteral("+.easytier.cn")));
    NET_ASSERT(merged.contains(QStringLiteral("10.66.66.0/24")));
    NET_ASSERT(merged.contains(QStringLiteral("10.88.88.0/24")));
    NET_ASSERT(merged.contains(QStringLiteral("172.20.0.0/16")));
    NET_ASSERT(merged.contains(QStringLiteral("EasyTierWorker.exe")));
    NET_ASSERT(merged.contains(QStringLiteral("HK-01")));
    NET_ASSERT(merged.contains(QStringLiteral("proxy-groups:")));
}

void testMigrationHelper()
{
    QTemporaryDir tmp;
    NET_ASSERT(tmp.isValid());
    const QDir root(tmp.path());

    const QString netDataDir = root.filePath(QStringLiteral("libo0118.net.data"));
    const QString mihomoDir = root.filePath(QStringLiteral("libo0118.mihomo.data"));
    const QString easytierDir = root.filePath(QStringLiteral("libo0118.easytier.data"));
    QDir().mkpath(netDataDir);
    QDir().mkpath(mihomoDir + QStringLiteral("/profiles"));
    QDir().mkpath(easytierDir);

    // Seed legacy Mihomo data
    {
        QFile fYaml(mihomoDir + QStringLiteral("/profiles/sub-1.yaml"));
        NET_ASSERT(fYaml.open(QIODevice::WriteOnly));
        fYaml.write("proxies:\n- name: \"Node-1\"\n  type: ss\n  server: a.example.com\n  port: 443\n");
        fYaml.close();

        mh::ProfileEntry pe;
        pe.id = QStringLiteral("sub-1");
        pe.name = QStringLiteral("Legacy Sub");
        pe.sourceType = QStringLiteral("remote");
        pe.subscriptionUrl = QStringLiteral("https://example.com/sub");
        pe.fileName = QStringLiteral("sub-1.yaml");
        pe.proxyCount = 1;

        QFile fProf(mihomoDir + QStringLiteral("/profiles.json"));
        NET_ASSERT(fProf.open(QIODevice::WriteOnly));
        fProf.write(QJsonDocument(QJsonObject{
            {QStringLiteral("selectedProfileId"), QStringLiteral("sub-1")},
            {QStringLiteral("profiles"), mh::profilesToJsonArray({pe})},
        }).toJson(QJsonDocument::Indented));
        fProf.close();

        mh::AdaptiveSettings ad = mh::AdaptiveSettings::defaults();
        ad.sideRouters[0].apiSecret = QStringLiteral("legacy-gw-secret");
        ad.trustedGatewayMacs = {QStringLiteral("cc:d8:43:c7:5d:8d")};
        ad.trustedSsids = {QStringLiteral("LegacyWifi")};
        QFile fAd(mihomoDir + QStringLiteral("/adaptive.json"));
        NET_ASSERT(fAd.open(QIODevice::WriteOnly));
        fAd.write(QJsonDocument(ad.toJson()).toJson(QJsonDocument::Indented));
        fAd.close();
    }

    // Seed legacy EasyTier data
    {
        et::NetworkProfile netProf = et::defaultProfile(QStringLiteral("migrated-mesh"));
        netProf.desiredEnabled = true;
        QFile fNet(easytierDir + QStringLiteral("/networks.json"));
        NET_ASSERT(fNet.open(QIODevice::WriteOnly));
        fNet.write(QJsonDocument(QJsonObject{
            {QStringLiteral("version"), 1},
            {QStringLiteral("networks"), et::profilesToJsonArray({netProf})},
        }).toJson(QJsonDocument::Indented));
        fNet.close();

        et::RemoteConfigServerSettings rem;
        rem.enabled = false;
        rem.serverUrl = QStringLiteral("udp://127.0.0.1:22020/team");
        QFile fRem(easytierDir + QStringLiteral("/remote.json"));
        NET_ASSERT(fRem.open(QIODevice::WriteOnly));
        fRem.write(QJsonDocument(rem.toJson()).toJson(QJsonDocument::Indented));
        fRem.close();
    }

    const net::LegacyDataDetection det = net::MigrationHelper::detect(netDataDir, false);
    NET_ASSERT(det.mihomoDataFound);
    NET_ASSERT(det.easytierDataFound);
    NET_ASSERT(det.mihomoProfileCount >= 1);
    NET_ASSERT(det.easytierNetworkCount >= 1);

    const net::MigrationReport rep = net::MigrationHelper::migrate(netDataDir, false);
    NET_ASSERT_MSG(rep.ok, rep.summary);
    NET_ASSERT(rep.anythingMigrated);
    NET_ASSERT(rep.importedProfiles >= 1);
    NET_ASSERT(rep.importedNetworks >= 1);
    NET_ASSERT(QFile::exists(netDataDir + QStringLiteral("/profiles.json")));
    NET_ASSERT(QFile::exists(netDataDir + QStringLiteral("/profiles/sub-1.yaml")));
    NET_ASSERT(QFile::exists(netDataDir + QStringLiteral("/networks.json")));
    NET_ASSERT(QFile::exists(netDataDir + QStringLiteral("/scene.json")));
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    testUnifiedTheme();
    testSceneEngineAndDynamicCidrs();
    testYamlMergerWithDynamicMeshCidrs();
    testMigrationHelper();

    if (g_failures > 0) {
        std::cerr << "CoreTests FAILED with " << g_failures << " failure(s).\n";
        return EXIT_FAILURE;
    }
    std::cout << "CoreTests PASSED (all test suites succeeded).\n";
    return EXIT_SUCCESS;
}
