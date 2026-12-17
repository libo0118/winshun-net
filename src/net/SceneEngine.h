#pragma once

#include "easytier/EasyTierModels.h"
#include "mihomo/MihomoModels.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace net {

struct UnifiedSceneSettings {
    bool enabled = true;
    bool autoSyncMeshRoutes = true;
    // "auto" | "proxy_only" | "mesh_only" | "standby"
    QString globalOverride = QStringLiteral("auto");
    // "tun" | "system_proxy"
    QString l2RelayMode = QStringLiteral("tun");
    int probeTimeoutMs = 1000;
    int debounceMs = 1500;
    QList<mh::SideRouterAnchor> anchors;
    QStringList trustedGatewayMacs;
    QStringList trustedSsids;
    QStringList extraProbeTargets;

    bool operator==(const UnifiedSceneSettings&) const = default;

    static UnifiedSceneSettings defaults();
    QJsonObject toJson() const;
    static UnifiedSceneSettings fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static UnifiedSceneSettings fromVariantMap(const QVariantMap& map);
};

struct SceneDecision {
    // "home" | "office" | "lan_trusted" | "external" | "no_network" | "manual"
    QString sceneName = QStringLiteral("external");
    QString sceneLabel = QStringLiteral("外出网络");
    QString reason;
    // "L1" | "L2" | "L3" | "standby"
    QString proxyTier = QStringLiteral("L3");
    QString matchedAnchorName;
    QString matchedAnchorHost;
    int matchedAnchorPort = 0;      // Side-router Clash/Mihomo API port (e.g. 9090)
    QString matchedAnchorSecret;
    int matchedAnchorProxyPort = 0; // Side-router HTTP/mixed proxy port (e.g. 7890)
    bool meshShouldStandby = false;
    bool meshShouldRun = true;

    bool operator==(const SceneDecision&) const = default;

    QVariantMap toVariantMap() const;
};

class SceneEngine {
public:
    static SceneDecision evaluate(
        const UnifiedSceneSettings& cfg,
        const mh::NetworkEnvironmentSnapshot& env,
        const QList<mh::SideRouterProbeResult>& anchorProbes,
        const QList<bool>& extraHits = {});

    static SceneDecision evaluate(
        const UnifiedSceneSettings& cfg,
        const mh::NetworkEnvironmentSnapshot& env);

    static QStringList normalizeOuterIpv4Cidrs(
        const QStringList& rawIpsOrUrls,
        int maxCount = 32);

    static QStringList extractDynamicMeshCidrs(
        const QList<et::NetworkProfile>& profiles,
        const QMap<QString, et::NetworkRuntimeInfo>& runtimes,
        const et::RemoteConfigServerSettings& remoteConfig = {},
        const QStringList& observedOuterCidrs = {});

    static mh::AdaptiveSettings toProbeAdaptiveSettings(const UnifiedSceneSettings& cfg);

    static QList<bool> probeExtraTargets(
        const UnifiedSceneSettings& cfg,
        const mh::NetworkEnvironmentSnapshot& env);
};

} // namespace net
