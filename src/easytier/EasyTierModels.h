#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

namespace et {

struct PortForwardEntry {
    QString proto = QStringLiteral("tcp");
    QString bindAddr;
    QString dstAddr;

    bool operator==(const PortForwardEntry&) const = default;

    QJsonObject toJson() const;
    static PortForwardEntry fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static PortForwardEntry fromVariantMap(const QVariantMap& map);
};

struct NetworkProfile {
    QString instanceId;
    QString instanceName = QStringLiteral("default");
    bool desiredEnabled = false;
    bool rawTomlMode = false;
    QString rawToml;

    // "public" | "manual" | "standalone"
    QString networkingMethod = QStringLiteral("public");
    QString networkName = QStringLiteral("easytier");
    QString networkSecret;
    QString credentialFile;
    bool useCredentialMode = false;

    QString hostname;
    bool dhcp = true;
    QString ipv4;
    int networkLength = 24;

    QString publicServerUrl = QStringLiteral("tcp://public.easytier.cn:11010");
    QStringList peerUrls;
    QStringList listenerUrls;
    QStringList mappedListeners;
    QStringList proxyCidrs;

    bool enableManualRoutes = false;
    QStringList routes;
    QStringList exitNodes;

    bool enableSocks5 = false;
    QString socks5Proxy = QStringLiteral("socks5://0.0.0.0:1080");
    QString devName;

    bool enableVpnPortal = false;
    QString vpnPortalListen = QStringLiteral("0.0.0.0:22022");
    QString vpnPortalClientNetwork = QStringLiteral("10.14.14.2/24");

    QList<PortForwardEntry> portForwards;

    int mtu = 1380;
    QString defaultProtocol = QStringLiteral("tcp");
    QString encryptionAlgorithm = QStringLiteral("aes-gcm");
    bool enableEncryption = true;
    bool enableIpv6 = true;
    bool latencyFirst = false;
    bool enableExitNode = false;
    bool noTun = false;
    bool useSmoltcp = false;
    QString relayNetworkWhitelist = QStringLiteral("*");
    bool disableP2p = false;
    bool p2pOnly = false;
    bool relayAllPeerRpc = false;
    bool disableUdpHolePunching = false;
    bool disableTcpHolePunching = false;
    bool disableSymHolePunching = false;
    bool multiThread = true;
    bool bindDevice = true;
    bool enableKcpProxy = false;
    bool enableQuicProxy = false;
    bool acceptDns = false;
    bool privateMode = false;
    bool proxyForwardBySystem = false;
    bool enableUdpFec = false;
    QString dataCompressAlgo = QStringLiteral("None");

    bool operator==(const NetworkProfile&) const = default;

    QJsonObject toJson() const;
    static NetworkProfile fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static NetworkProfile fromVariantMap(const QVariantMap& map);
};

NetworkProfile defaultProfile(const QString& instanceName = QStringLiteral("default"));
QJsonArray profilesToJsonArray(const QList<NetworkProfile>& profiles);
QList<NetworkProfile> profilesFromJsonArray(const QJsonArray& arr);

struct RemoteConfigServerSettings {
    bool enabled = false;
    QString serverUrl;
    QString hostname;
    QString machineId;
    bool secureMode = true;

    bool operator==(const RemoteConfigServerSettings&) const = default;

    QJsonObject toJson() const;
    static RemoteConfigServerSettings fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static RemoteConfigServerSettings fromVariantMap(const QVariantMap& map);
};

struct PeerRuntimeInfo {
    quint32 peerId = 0;
    bool isSelf = false;
    bool isPublicServer = false;
    bool avoidRelayData = false;
    QString ipv4;
    QString hostname;
    QString version;
    int cost = 0;
    QString routeType;
    QString tunnelProto;
    double latencyMs = -1.0;
    QString latencyText;
    double lossRate = -1.0;
    QString lossRateText;
    quint64 txBytes = 0;
    quint64 rxBytes = 0;
    QString txText;
    QString rxText;
    QString natType;
    QString natTypeRaw;
    QStringList proxyCidrs;
    QStringList remoteEndpoints;
    QString instId;

    QVariantMap toVariantMap() const;
};

struct EventLogItem {
    QString timeText;
    QString rawTime;
    QString eventType;
    QString title;
    QString summary;
    QString rawJson;
    QString severity = QStringLiteral("info");

    QVariantMap toVariantMap() const;
};

struct VpnPortalClientSummary {
    QString name;
    QString virtualIp;
    QStringList groups;
    QString state;
    QString stateRaw;
    quint32 peerId = 0;
    bool hasPeerId = false;
    QString endpoint;
    QString tunnelIp;
    QString clientConfig;
    QString error;

    QVariantMap toVariantMap() const;
};

struct VpnPortalSummary {
    bool available = false;
    QString vpnType;
    QString listener;
    QString clientConfig;
    QStringList connectedClients;
    QList<VpnPortalClientSummary> clients;
    QString errorMsg;

    QVariantMap toVariantMap() const;
};

struct NetworkRuntimeInfo {
    QString instanceName;
    bool running = false;
    QString errorMsg;
    QString devName;
    quint32 myPeerId = 0;
    QString virtualIpv4;
    QString hostname;
    QString version;
    QString natType;
    QStringList listeners;
    QStringList proxyCidrs;
    QList<PeerRuntimeInfo> peers;
    QList<EventLogItem> events;
    quint64 totalTxBytes = 0;
    quint64 totalRxBytes = 0;

    QVariantMap toVariantMap() const;
};

QString generateTomlFromProfile(const NetworkProfile& profile, bool ignoreRawTomlMode = false);
bool parseProfileFromToml(const QString& tomlText, NetworkProfile* outProfile, QString* outError = nullptr);
NetworkRuntimeInfo parseRunningInfoJson(const QString& instanceName, const QString& jsonStr);
VpnPortalSummary parseVpnPortalInfoJson(const QString& jsonStr);
QString natTypeToChinese(const QString& rawNatType);
QString formatHumanBytes(quint64 bytes);

struct PhysicalInterfaceInfo {
    quint32 ifIndex = 0;
    QString friendlyName;
    QString description;
    QString localIpv4;
    QString gatewayIpv4;
    QString gatewayMac;
    QString ssid;
    bool isWifi = false;

    bool operator==(const PhysicalInterfaceInfo&) const = default;
    QVariantMap toVariantMap() const;
};

struct AnchorProbeResult {
    QString target;
    bool reachable = false;
    QString viaInterface;
    int latencyMs = -1;

    bool operator==(const AnchorProbeResult&) const = default;
    QVariantMap toVariantMap() const;
};

struct NetworkEnvironmentSnapshot {
    QList<PhysicalInterfaceInfo> interfaces;
    QList<AnchorProbeResult> probeResults;
    QString checkedAt;

    QVariantMap toVariantMap() const;
};

struct AutoBypassSettings {
    bool enabled = false;
    bool probeAllAnchors = true;
    int probeTimeoutMs = 500;
    int debounceMs = 1500;
    QStringList probeTargets;
    QStringList trustedGatewayMacs;
    QStringList trustedSsids;

    bool operator==(const AutoBypassSettings&) const = default;

    QJsonObject toJson() const;
    static AutoBypassSettings fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
    static AutoBypassSettings fromVariantMap(const QVariantMap& map);
};

enum class AutoBypassAction {
    None,
    Standby,
    Active,
};

struct AutoBypassEvaluation {
    AutoBypassAction action = AutoBypassAction::None;
    QString state = QStringLiteral("disabled");
    QString reason;
    QString matchedDetail;
};

QString normalizeMacAddress(const QString& raw);
bool parseHostPortTarget(const QString& raw, QString* outHost, quint16* outPort);
QStringList parseFlexibleStringList(const QString& text);
AutoBypassEvaluation evaluateAutoBypassDecision(
    const AutoBypassSettings& settings,
    const QString& overrideMode,
    const NetworkEnvironmentSnapshot& env);

} // namespace et
