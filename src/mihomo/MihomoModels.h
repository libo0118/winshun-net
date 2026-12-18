#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>

namespace mh {

struct SubscriptionUsage {
    quint64 uploadBytes = 0;
    quint64 downloadBytes = 0;
    quint64 totalBytes = 0;
    qint64 expireEpoch = 0;
    bool valid = false;

    bool operator==(const SubscriptionUsage&) const = default;
    QJsonObject toJson() const;
    static SubscriptionUsage fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
};

struct ProfileEntry {
    QString id;
    QString name;
    QString sourceType = QStringLiteral("local"); // "remote" | "local"
    QString subscriptionUrl;
    QString fileName; // relative to dataDir/profiles/
    QString lastUpdatedUtc;
    int updateIntervalHours = 24;
    int proxyCount = 0;
    QString lastError;
    SubscriptionUsage usage;

    bool operator==(const ProfileEntry&) const = default;
    QJsonObject toJson() const;
    static ProfileEntry fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
};

struct SideRouterAnchor {
    QString name;
    QString host;
    int proxyPort = 7890;
    int apiPort = 9090;
    QString apiSecret;
    QString gatewayMac;
    QString ssid;
    bool enabled = true;

    bool operator==(const SideRouterAnchor&) const = default;
    QJsonObject toJson() const;
    static SideRouterAnchor fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static SideRouterAnchor fromVariantMap(const QVariantMap& map);
};

struct AdaptiveSettings {
    bool enabled = true;
    // L2 action when side-router is on same physical subnet but not default gateway:
    // "relay_tun" (recommended for Antigravity) | "system_proxy" | "standby"
    QString l2Action = QStringLiteral("relay_tun");
    // L3 (external network) local mihomo options
    bool l3TunEnabled = true;
    bool l3SystemProxy = false;
    QString tunStack = QStringLiteral("mixed"); // "mixed" | "gvisor" | "system"
    QString proxyMode = QStringLiteral("rule"); // "rule" | "global" | "direct"
    int mixedPort = 7890;
    int apiPort = 19090;
    bool allowLan = false;
    int probeTimeoutMs = 500;
    int debounceMs = 1500;
    bool flushDnsOnSwitch = true;
    bool easytierCoexist = true;
    QList<SideRouterAnchor> sideRouters;
    QStringList trustedGatewayMacs;
    QStringList trustedSsids;
    QStringList excludeCidrs;
    QStringList bypassProcesses;
    QStringList fakeIpFilters;
    QString customOverrideYaml;

    bool operator==(const AdaptiveSettings&) const = default;
    static AdaptiveSettings defaults();
    QJsonObject toJson() const;
    static AdaptiveSettings fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static AdaptiveSettings fromVariantMap(const QVariantMap& map);
};

struct PhysicalInterfaceInfo {
    quint32 ifIndex = 0;
    QString friendlyName;
    QString description;
    QString localIpv4;
    int prefixLength = 24;
    QString gatewayIpv4;
    QString gatewayMac;
    QString ssid;
    bool isWifi = false;
    bool isWwan = false;
    bool isDefaultRoute = false;
    quint32 metric = 0;

    bool operator==(const PhysicalInterfaceInfo&) const = default;
    QVariantMap toVariantMap() const;
};

struct SideRouterProbeResult {
    QString anchorName;
    QString host;
    int proxyPort = 7890;
    int apiPort = 9090;
    bool sameSubnet = false;
    bool isDefaultGateway = false;
    bool proxyReachable = false;
    bool apiReachable = false;
    QString viaInterface;
    int latencyMs = -1;

    bool operator==(const SideRouterProbeResult&) const = default;
    QVariantMap toVariantMap() const;
};

struct NetworkEnvironmentSnapshot {
    QList<PhysicalInterfaceInfo> interfaces;
    QList<SideRouterProbeResult> probes;
    QString checkedAt;

    QVariantMap toVariantMap() const;
};

struct AdaptiveDecision {
    // "l1_gateway_standby" | "l2_lan_relay_tun" | "l2_lan_system_proxy" | "l2_lan_standby"
    // | "l3_local_tun" | "l3_local_proxy" | "forced_local_tun" | "forced_standby"
    // | "no_network" | "disabled"
    QString tier = QStringLiteral("disabled");
    QString tierBadge = QStringLiteral("未启用");
    QString reason;
    QString activeAnchorName;
    QString activeAnchorHost;
    int activeAnchorPort = 0;
    bool needLocalCore = false;
    QString coreConfigKind = QStringLiteral("none"); // "none" | "l2_relay" | "l3_full"
    bool needTun = false;
    bool needSystemProxy = false;
    QString systemProxyServer;

    bool operator==(const AdaptiveDecision&) const = default;
    QVariantMap toVariantMap() const;
};

struct ProxyNodeInfo {
    QString name;
    QString type;
    int delayMs = -1; // -1 = untested, 0 = timeout/error, >0 = latency
    bool alive = true;
    bool selected = false;

    QVariantMap toVariantMap() const;
};

struct ProxyGroupInfo {
    QString name;
    QString type; // Selector | URLTest | Fallback | LoadBalance
    QString current;
    bool selectable = false;
    QList<ProxyNodeInfo> nodes;

    QVariantMap toVariantMap() const;
};

struct ConnectionItem {
    QString id;
    QString host;
    QString network;
    QString rule;
    QString chains;
    QString processName;
    quint64 uploadBytes = 0;
    quint64 downloadBytes = 0;
    QString startTime;

    QVariantMap toVariantMap() const;
};

struct LogEntry {
    QString timeText;
    QString level = QStringLiteral("info"); // "info" | "warn" | "error" | "debug"
    QString source;
    QString message;

    QVariantMap toVariantMap() const;
};

struct TrafficSample {
    quint64 upBytesPerSec = 0;
    quint64 downBytesPerSec = 0;
    quint64 totalUpBytes = 0;
    quint64 totalDownBytes = 0;
};

QString formatHumanBytes(quint64 bytes);
QString formatHumanSpeed(quint64 bytesPerSec);
SubscriptionUsage parseSubscriptionUserinfo(const QString& headerValue);
QStringList splitLineTokens(const QString& text);
QJsonArray profilesToJsonArray(const QList<ProfileEntry>& profiles);
QList<ProfileEntry> profilesFromJsonArray(const QJsonArray& arr);

} // namespace mh
