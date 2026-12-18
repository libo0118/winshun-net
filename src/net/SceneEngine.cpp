#include "net/SceneEngine.h"
#include "mihomo/LanDetector.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#endif

#include <QJsonArray>
#include <QSet>
#include <QUrl>
#include <QVariantList>

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace net {

namespace {

QString normalizeMac(const QString& raw)
{
    QString s = raw.trimmed().toUpper();
    s.replace(QLatin1Char('-'), QLatin1Char(':'));
    return s;
}

QString normalizeOverride(const QString& raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QStringLiteral("proxy_only")
        || s == QStringLiteral("mesh_only")
        || s == QStringLiteral("standby")) {
        return s;
    }
    return QStringLiteral("auto");
}

QString normalizeL2Mode(const QString& raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QStringLiteral("system_proxy")) {
        return s;
    }
    return QStringLiteral("tun");
}

QStringList dedupStrings(const QStringList& src, bool caseInsensitive)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString& raw : src) {
        const QString s = raw.trimmed();
        if (s.isEmpty()) {
            continue;
        }
        const QString key = caseInsensitive ? s.toLower() : s;
        if (!seen.contains(key)) {
            seen.insert(key);
            out.append(s);
        }
    }
    return out;
}

QStringList parseStringListValue(const QVariant& val)
{
    if (val.canConvert<QStringList>() && val.metaType().id() != QMetaType::QString) {
        return val.toStringList();
    }
    if (val.metaType().id() == QMetaType::QVariantList) {
        QStringList out;
        const QVariantList list = val.toList();
        for (const QVariant& v : list) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty()) {
                out.append(s);
            }
        }
        return out;
    }
    return mh::splitLineTokens(val.toString());
}

bool parseIpv4Octets(const QString& ipStr, quint32* outIp)
{
    const QStringList parts = ipStr.trimmed().split(QLatin1Char('.'));
    if (parts.size() != 4) {
        return false;
    }
    quint32 ip = 0;
    for (int i = 0; i < 4; ++i) {
        bool ok = false;
        const int octet = parts[i].toInt(&ok);
        if (!ok || octet < 0 || octet > 255) {
            return false;
        }
        ip = (ip << 8) | static_cast<quint32>(octet);
    }
    if (outIp) {
        *outIp = ip;
    }
    return true;
}

QString formatIpv4(quint32 ip)
{
    return QStringLiteral("%1.%2.%3.%4")
        .arg((ip >> 24) & 0xFF)
        .arg((ip >> 16) & 0xFF)
        .arg((ip >> 8) & 0xFF)
        .arg(ip & 0xFF);
}

QString normalizeCidr(const QString& raw, int defaultPrefix = 24)
{
    QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    // EasyTier proxy_network supports CIDR mapping syntax "real_cidr->mapped_cidr"
    const qsizetype arrow = trimmed.indexOf(QStringLiteral("->"));
    if (arrow >= 0) {
        trimmed = trimmed.left(arrow).trimmed();
        if (trimmed.isEmpty()) {
            return {};
        }
    }
    const qsizetype slash = trimmed.indexOf(QLatin1Char('/'));
    QString ipPart = trimmed;
    int prefix = defaultPrefix;
    if (slash >= 0) {
        ipPart = trimmed.left(slash).trimmed();
        bool ok = false;
        prefix = trimmed.mid(slash + 1).trimmed().toInt(&ok);
        if (!ok || prefix < 1 || prefix > 32) {
            return {};
        }
    }
    quint32 ip = 0;
    if (!parseIpv4Octets(ipPart, &ip)) {
        return {};
    }
    // Reject unspecified 0.0.0.0 or loopback 127.0.0.0/8
    if (ip == 0 || ((ip >> 24) & 0xFF) == 127) {
        return {};
    }
    const quint32 mask = (prefix == 32) ? 0xFFFFFFFFu : (~0u << (32 - prefix));
    const quint32 network = ip & mask;
    return formatIpv4(network) + QLatin1Char('/') + QString::number(prefix);
}

QString deriveSlash24FromIpv4(const QString& rawIp)
{
    const QString trimmed = rawIp.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const qsizetype slash = trimmed.indexOf(QLatin1Char('/'));
    const QString ipPart = (slash >= 0) ? trimmed.left(slash).trimmed() : trimmed;
    return normalizeCidr(ipPart + QStringLiteral("/24"), 24);
}

void classifySceneForAnchor(const QString& anchorName, const QString& anchorHost, QString* outName, QString* outLabel)
{
    const QString lowerName = anchorName.trimmed().toLower();
    const QString host = anchorHost.trimmed();

    if (lowerName.contains(QStringLiteral("office"))
        || lowerName.contains(QStringLiteral("公司"))
        || host.startsWith(QStringLiteral("192.168.6."))) {
        if (outName) *outName = QStringLiteral("office");
        if (outLabel) *outLabel = QStringLiteral("公司局域网");
        return;
    }

    if (lowerName.contains(QStringLiteral("home"))
        || lowerName.contains(QStringLiteral("proxy-gw"))
        || lowerName.contains(QStringLiteral("家"))
        || host.startsWith(QStringLiteral("192.168.10."))) {
        if (outName) *outName = QStringLiteral("home");
        if (outLabel) *outLabel = QStringLiteral("在家局域网");
        return;
    }

    if (outName) *outName = QStringLiteral("lan_trusted");
    if (outLabel) *outLabel = QStringLiteral("信任内网");
}

const mh::PhysicalInterfaceInfo* findPrimaryDefaultInterface(const mh::NetworkEnvironmentSnapshot& env)
{
    for (const mh::PhysicalInterfaceInfo& iface : env.interfaces) {
        if (iface.isDefaultRoute) {
            return &iface;
        }
    }
    return nullptr;
}

QList<mh::PhysicalInterfaceInfo> activeSceneInterfaces(const mh::NetworkEnvironmentSnapshot& env)
{
    if (const mh::PhysicalInterfaceInfo* defIface = findPrimaryDefaultInterface(env)) {
        return {*defIface};
    }
    return env.interfaces;
}

bool probeMatchesDefaultInterface(const mh::PhysicalInterfaceInfo* defIface, const mh::SideRouterProbeResult& probe)
{
    if (!defIface) {
        return true;
    }
    const QString via = probe.viaInterface.trimmed();
    const QString defName = defIface->friendlyName.trimmed();
    if (!via.isEmpty() && !defName.isEmpty() && via.compare(defName, Qt::CaseInsensitive) != 0) {
        return false;
    }
    return true;
}

const mh::SideRouterAnchor* findAnchorForProbe(
    const QList<mh::SideRouterAnchor>& anchors,
    const mh::SideRouterProbeResult& probe)
{
    for (const mh::SideRouterAnchor& a : anchors) {
        if (!a.enabled) {
            continue;
        }
        if (a.host.trimmed().compare(probe.host.trimmed(), Qt::CaseInsensitive) == 0) {
            if (probe.anchorName.isEmpty()
                || a.name.trimmed().compare(probe.anchorName.trimmed(), Qt::CaseInsensitive) == 0) {
                return &a;
            }
        }
    }
    for (const mh::SideRouterAnchor& a : anchors) {
        if (a.enabled && a.host.trimmed().compare(probe.host.trimmed(), Qt::CaseInsensitive) == 0) {
            return &a;
        }
    }
    return nullptr;
}

#ifdef _WIN32
bool probeTcpViaInterface(
    const mh::PhysicalInterfaceInfo& iface,
    const QString& host,
    int port,
    int timeoutMs)
{
    if (host.trimmed().isEmpty() || port <= 0 || port > 65535 || iface.ifIndex == 0) {
        return false;
    }
    struct sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(static_cast<u_short>(port));
    const QByteArray hostBytes = host.trimmed().toLatin1();
    if (InetPtonA(AF_INET, hostBytes.constData(), &dst.sin_addr) != 1) {
        return false;
    }

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        return false;
    }

    DWORD ifIdxNet = htonl(iface.ifIndex);
    setsockopt(sock, IPPROTO_IP, IP_UNICAST_IF, reinterpret_cast<const char*>(&ifIdxNet), sizeof(ifIdxNet));

    if (!iface.localIpv4.trimmed().isEmpty()) {
        struct sockaddr_in localAddr{};
        localAddr.sin_family = AF_INET;
        localAddr.sin_port = 0;
        const QByteArray localBytes = iface.localIpv4.trimmed().toLatin1();
        if (InetPtonA(AF_INET, localBytes.constData(), &localAddr.sin_addr) == 1) {
            bind(sock, reinterpret_cast<struct sockaddr*>(&localAddr), sizeof(localAddr));
        }
    }

    u_long nonBlocking = 1;
    ioctlsocket(sock, FIONBIO, &nonBlocking);

    const int rc = connect(sock, reinterpret_cast<struct sockaddr*>(&dst), sizeof(dst));
    bool reachable = false;
    if (rc == 0) {
        reachable = true;
    } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(sock, &writeSet);
        struct timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        if (select(0, nullptr, &writeSet, nullptr, &tv) > 0 && FD_ISSET(sock, &writeSet)) {
            int soErr = 0;
            int soLen = sizeof(soErr);
            if (getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soLen) == 0 && soErr == 0) {
                reachable = true;
            }
        }
    }
    closesocket(sock);
    return reachable;
}
#endif

} // namespace

UnifiedSceneSettings UnifiedSceneSettings::defaults()
{
    UnifiedSceneSettings s;
    s.enabled = true;
    s.autoSyncMeshRoutes = true;
    s.globalOverride = QStringLiteral("auto");
    s.l2RelayMode = QStringLiteral("tun");
    s.probeTimeoutMs = 1000;
    s.debounceMs = 1500;

    mh::SideRouterAnchor home;
    home.name = QStringLiteral("proxy-gw");
    home.host = QStringLiteral("192.168.10.252");
    home.proxyPort = 7890;
    home.apiPort = 9090;
    home.enabled = true;

    mh::SideRouterAnchor office;
    office.name = QStringLiteral("office-proxy-gw");
    office.host = QStringLiteral("192.168.6.252");
    office.proxyPort = 7890;
    office.apiPort = 9090;
    office.enabled = true;

    s.anchors = {home, office};
    return s;
}

QJsonObject UnifiedSceneSettings::toJson() const
{
    QJsonArray anchorArr;
    for (const mh::SideRouterAnchor& a : anchors) {
        anchorArr.append(a.toJson());
    }
    QJsonArray macArr;
    for (const QString& m : trustedGatewayMacs) {
        macArr.append(m);
    }
    QJsonArray ssidArr;
    for (const QString& s : trustedSsids) {
        ssidArr.append(s);
    }
    QJsonArray extraArr;
    for (const QString& t : extraProbeTargets) {
        extraArr.append(t);
    }

    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("autoSyncMeshRoutes"), autoSyncMeshRoutes},
        {QStringLiteral("globalOverride"), normalizeOverride(globalOverride)},
        {QStringLiteral("l2RelayMode"), normalizeL2Mode(l2RelayMode)},
        {QStringLiteral("probeTimeoutMs"), std::clamp(probeTimeoutMs, 150, 10000)},
        {QStringLiteral("debounceMs"), std::clamp(debounceMs, 200, 15000)},
        {QStringLiteral("anchors"), anchorArr},
        {QStringLiteral("trustedGatewayMacs"), macArr},
        {QStringLiteral("trustedSsids"), ssidArr},
        {QStringLiteral("extraProbeTargets"), extraArr},
    };
}

UnifiedSceneSettings UnifiedSceneSettings::fromJson(const QJsonObject& obj)
{
    UnifiedSceneSettings s = defaults();
    if (obj.isEmpty()) {
        return s;
    }
    s.enabled = obj.value(QStringLiteral("enabled")).toBool(s.enabled);
    s.autoSyncMeshRoutes = obj.value(QStringLiteral("autoSyncMeshRoutes")).toBool(s.autoSyncMeshRoutes);
    s.globalOverride = normalizeOverride(obj.value(QStringLiteral("globalOverride")).toString(s.globalOverride));
    s.l2RelayMode = normalizeL2Mode(obj.value(QStringLiteral("l2RelayMode")).toString(s.l2RelayMode));
    s.probeTimeoutMs = std::clamp(obj.value(QStringLiteral("probeTimeoutMs")).toInt(s.probeTimeoutMs), 150, 10000);
    s.debounceMs = std::clamp(obj.value(QStringLiteral("debounceMs")).toInt(s.debounceMs), 200, 15000);

    if (obj.contains(QStringLiteral("anchors")) && obj.value(QStringLiteral("anchors")).isArray()) {
        s.anchors.clear();
        const QJsonArray arr = obj.value(QStringLiteral("anchors")).toArray();
        for (const QJsonValue& v : arr) {
            if (v.isObject()) {
                mh::SideRouterAnchor a = mh::SideRouterAnchor::fromJson(v.toObject());
                if (!a.host.trimmed().isEmpty()) {
                    s.anchors.append(std::move(a));
                }
            }
        }
    }

    if (obj.contains(QStringLiteral("trustedGatewayMacs"))) {
        QStringList macs;
        for (const QJsonValue& v : obj.value(QStringLiteral("trustedGatewayMacs")).toArray()) {
            const QString m = v.toString().trimmed();
            if (!m.isEmpty()) macs.append(m);
        }
        s.trustedGatewayMacs = dedupStrings(macs, true);
    }

    if (obj.contains(QStringLiteral("trustedSsids"))) {
        QStringList ssids;
        for (const QJsonValue& v : obj.value(QStringLiteral("trustedSsids")).toArray()) {
            const QString t = v.toString().trimmed();
            if (!t.isEmpty()) ssids.append(t);
        }
        s.trustedSsids = dedupStrings(ssids, true);
    }

    if (obj.contains(QStringLiteral("extraProbeTargets"))) {
        QStringList targets;
        for (const QJsonValue& v : obj.value(QStringLiteral("extraProbeTargets")).toArray()) {
            const QString t = v.toString().trimmed();
            if (!t.isEmpty()) targets.append(t);
        }
        s.extraProbeTargets = dedupStrings(targets, true);
    }

    return s;
}

QVariantMap UnifiedSceneSettings::toVariantMap() const
{
    QVariantList anchorList;
    for (const mh::SideRouterAnchor& a : anchors) {
        anchorList.append(a.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("autoSyncMeshRoutes"), autoSyncMeshRoutes},
        {QStringLiteral("globalOverride"), normalizeOverride(globalOverride)},
        {QStringLiteral("l2RelayMode"), normalizeL2Mode(l2RelayMode)},
        {QStringLiteral("probeTimeoutMs"), std::clamp(probeTimeoutMs, 150, 10000)},
        {QStringLiteral("debounceMs"), std::clamp(debounceMs, 200, 15000)},
        {QStringLiteral("anchors"), anchorList},
        {QStringLiteral("trustedGatewayMacs"), trustedGatewayMacs},
        {QStringLiteral("trustedSsids"), trustedSsids},
        {QStringLiteral("extraProbeTargets"), extraProbeTargets},
        {QStringLiteral("trustedGatewayMacsText"), trustedGatewayMacs.join(QLatin1Char('\n'))},
        {QStringLiteral("trustedSsidsText"), trustedSsids.join(QLatin1Char('\n'))},
        {QStringLiteral("extraProbeTargetsText"), extraProbeTargets.join(QLatin1Char('\n'))},
    };
}

UnifiedSceneSettings UnifiedSceneSettings::fromVariantMap(const QVariantMap& map)
{
    UnifiedSceneSettings s = defaults();
    if (map.isEmpty()) {
        return s;
    }
    if (map.contains(QStringLiteral("enabled"))) {
        s.enabled = map.value(QStringLiteral("enabled")).toBool();
    }
    if (map.contains(QStringLiteral("autoSyncMeshRoutes"))) {
        s.autoSyncMeshRoutes = map.value(QStringLiteral("autoSyncMeshRoutes")).toBool();
    }
    if (map.contains(QStringLiteral("globalOverride"))) {
        s.globalOverride = normalizeOverride(map.value(QStringLiteral("globalOverride")).toString());
    }
    if (map.contains(QStringLiteral("l2RelayMode"))) {
        s.l2RelayMode = normalizeL2Mode(map.value(QStringLiteral("l2RelayMode")).toString());
    }
    if (map.contains(QStringLiteral("probeTimeoutMs"))) {
        bool ok = false;
        const int v = map.value(QStringLiteral("probeTimeoutMs")).toInt(&ok);
        if (ok) {
            s.probeTimeoutMs = std::clamp(v, 150, 10000);
        }
    }
    if (map.contains(QStringLiteral("debounceMs"))) {
        bool ok = false;
        const int v = map.value(QStringLiteral("debounceMs")).toInt(&ok);
        if (ok) {
            s.debounceMs = std::clamp(v, 200, 15000);
        }
    }

    if (map.contains(QStringLiteral("anchors"))) {
        s.anchors.clear();
        const QVariantList list = map.value(QStringLiteral("anchors")).toList();
        for (const QVariant& v : list) {
            mh::SideRouterAnchor a = mh::SideRouterAnchor::fromVariantMap(v.toMap());
            if (!a.host.trimmed().isEmpty()) {
                s.anchors.append(std::move(a));
            }
        }
    }

    if (map.contains(QStringLiteral("trustedGatewayMacsText"))) {
        s.trustedGatewayMacs = dedupStrings(
            mh::splitLineTokens(map.value(QStringLiteral("trustedGatewayMacsText")).toString()), true);
    } else if (map.contains(QStringLiteral("trustedGatewayMacs"))) {
        s.trustedGatewayMacs = dedupStrings(
            parseStringListValue(map.value(QStringLiteral("trustedGatewayMacs"))), true);
    }

    if (map.contains(QStringLiteral("trustedSsidsText"))) {
        s.trustedSsids = dedupStrings(mh::splitLineTokens(map.value(QStringLiteral("trustedSsidsText")).toString()), true);
    } else if (map.contains(QStringLiteral("trustedSsids"))) {
        s.trustedSsids = dedupStrings(parseStringListValue(map.value(QStringLiteral("trustedSsids"))), true);
    }

    if (map.contains(QStringLiteral("extraProbeTargetsText"))) {
        s.extraProbeTargets = dedupStrings(mh::splitLineTokens(map.value(QStringLiteral("extraProbeTargetsText")).toString()), true);
    } else if (map.contains(QStringLiteral("extraProbeTargets"))) {
        s.extraProbeTargets = dedupStrings(parseStringListValue(map.value(QStringLiteral("extraProbeTargets"))), true);
    }

    return s;
}

QVariantMap SceneDecision::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("sceneName"), sceneName},
        {QStringLiteral("sceneLabel"), sceneLabel},
        {QStringLiteral("reason"), reason},
        {QStringLiteral("proxyTier"), proxyTier},
        {QStringLiteral("matchedAnchorName"), matchedAnchorName},
        {QStringLiteral("matchedAnchorHost"), matchedAnchorHost},
        {QStringLiteral("matchedAnchorPort"), matchedAnchorPort},
        {QStringLiteral("matchedAnchorSecret"), matchedAnchorSecret},
        {QStringLiteral("matchedAnchorProxyPort"), matchedAnchorProxyPort},
        {QStringLiteral("meshShouldStandby"), meshShouldStandby},
        {QStringLiteral("meshShouldRun"), meshShouldRun},
    };
}

SceneDecision SceneEngine::evaluate(
    const UnifiedSceneSettings& cfg,
    const mh::NetworkEnvironmentSnapshot& env)
{
    return evaluate(cfg, env, env.probes, {});
}

SceneDecision SceneEngine::evaluate(
    const UnifiedSceneSettings& cfg,
    const mh::NetworkEnvironmentSnapshot& env,
    const QList<mh::SideRouterProbeResult>& anchorProbes,
    const QList<bool>& extraHits)
{
    SceneDecision d;

    // 1. Manual global override takes highest priority
    const QString overrideMode = normalizeOverride(cfg.globalOverride);
    if (overrideMode == QStringLiteral("standby")) {
        d.sceneName = QStringLiteral("manual");
        d.sceneLabel = QStringLiteral("手动全待机");
        d.reason = QStringLiteral("已手动切换为全待机模式，代理与组网均暂停");
        d.proxyTier = QStringLiteral("standby");
        d.meshShouldStandby = true;
        d.meshShouldRun = false;
        return d;
    }
    if (overrideMode == QStringLiteral("proxy_only")) {
        d.sceneName = QStringLiteral("manual");
        d.sceneLabel = QStringLiteral("仅代理模式");
        d.reason = QStringLiteral("已手动锁定为仅代理模式，组网子进程进入待机");
        d.proxyTier = QStringLiteral("L3");
        d.meshShouldStandby = true;
        d.meshShouldRun = false;
        return d;
    }
    if (overrideMode == QStringLiteral("mesh_only")) {
        d.sceneName = QStringLiteral("manual");
        d.sceneLabel = QStringLiteral("仅组网模式");
        d.reason = QStringLiteral("已手动锁定为仅组网模式，本机代理待机");
        d.proxyTier = QStringLiteral("standby");
        d.meshShouldStandby = false;
        d.meshShouldRun = true;
        return d;
    }

    // 2. Scene engine disabled
    if (!cfg.enabled) {
        d.sceneName = QStringLiteral("manual");
        d.sceneLabel = QStringLiteral("自动场景已关闭");
        d.reason = QStringLiteral("智能场景引擎已关闭，按手动开关运行");
        d.proxyTier = QStringLiteral("L3");
        d.meshShouldStandby = false;
        d.meshShouldRun = true;
        return d;
    }

    // 3. No active physical network interface
    if (env.interfaces.isEmpty()) {
        d.sceneName = QStringLiteral("no_network");
        d.sceneLabel = QStringLiteral("等待网络");
        d.reason = QStringLiteral("未检测到活动物理网卡，代理与组网暂缓启动");
        d.proxyTier = QStringLiteral("standby");
        d.meshShouldStandby = true;
        d.meshShouldRun = false;
        return d;
    }

    const mh::PhysicalInterfaceInfo* defIface = findPrimaryDefaultInterface(env);

    // 4. L1: Default gateway on the active default-route interface is a reachable enabled side-router anchor
    for (const mh::SideRouterProbeResult& probe : anchorProbes) {
        if (!probe.isDefaultGateway || (!probe.proxyReachable && !probe.apiReachable)) {
            continue;
        }
        if (!probeMatchesDefaultInterface(defIface, probe)) {
            continue;
        }
        const mh::SideRouterAnchor* anchor = findAnchorForProbe(cfg.anchors, probe);
        if (!anchor) {
            continue;
        }
        if (defIface && !defIface->gatewayIpv4.trimmed().isEmpty()
            && defIface->gatewayIpv4.trimmed().compare(anchor->host.trimmed(), Qt::CaseInsensitive) != 0) {
            continue;
        }
        classifySceneForAnchor(anchor->name, anchor->host, &d.sceneName, &d.sceneLabel);
        d.proxyTier = QStringLiteral("L1");
        d.matchedAnchorName = anchor->name;
        d.matchedAnchorHost = anchor->host;
        d.matchedAnchorPort = anchor->apiPort > 0 ? anchor->apiPort : probe.apiPort;
        d.matchedAnchorSecret = anchor->apiSecret;
        d.matchedAnchorProxyPort = anchor->proxyPort > 0 ? anchor->proxyPort : probe.proxyPort;
        d.meshShouldStandby = true;
        d.meshShouldRun = false;
        d.reason = QStringLiteral("默认网关指向旁路由 %1 (%2)，进入 L1 待机并接管远程面板，组网待机释放内存")
            .arg(d.matchedAnchorName, d.matchedAnchorHost);
        return d;
    }

    // 5. L2: Same physical subnet on the active default-route interface (prevents secondary NIC / EasyTier hijacking)
    for (const mh::SideRouterProbeResult& probe : anchorProbes) {
        if (!probe.sameSubnet || (!probe.proxyReachable && !probe.apiReachable)) {
            continue;
        }
        if (!probeMatchesDefaultInterface(defIface, probe)) {
            continue;
        }
        const mh::SideRouterAnchor* anchor = findAnchorForProbe(cfg.anchors, probe);
        if (!anchor) {
            continue;
        }
        if (defIface && !defIface->localIpv4.trimmed().isEmpty()
            && !mh::isIpInSameSubnet(defIface->localIpv4, defIface->prefixLength, anchor->host)) {
            continue;
        }
        classifySceneForAnchor(anchor->name, anchor->host, &d.sceneName, &d.sceneLabel);
        d.proxyTier = QStringLiteral("L2");
        d.matchedAnchorName = anchor->name;
        d.matchedAnchorHost = anchor->host;
        d.matchedAnchorPort = anchor->apiPort > 0 ? anchor->apiPort : probe.apiPort;
        d.matchedAnchorSecret = anchor->apiSecret;
        d.matchedAnchorProxyPort = anchor->proxyPort > 0 ? anchor->proxyPort : probe.proxyPort;
        d.meshShouldStandby = true;
        d.meshShouldRun = false;
        const QString relayText = (normalizeL2Mode(cfg.l2RelayMode) == QStringLiteral("system_proxy"))
            ? QStringLiteral("系统代理")
            : QStringLiteral("TUN 接力");
        d.reason = QStringLiteral("同网段探测到旁路由 %1 (%2)，启用 L2 %3 并停用异地组网")
            .arg(d.matchedAnchorName, d.matchedAnchorHost, relayText);
        return d;
    }

    // 6. Trusted Gateway MAC / Wi-Fi SSID match on active default-route physical interface
    QSet<QString> trustedMacs;
    for (const QString& m : cfg.trustedGatewayMacs) {
        const QString nm = normalizeMac(m);
        if (!nm.isEmpty()) trustedMacs.insert(nm);
    }
    QSet<QString> trustedSsids;
    for (const QString& s : cfg.trustedSsids) {
        const QString ns = s.trimmed().toLower();
        if (!ns.isEmpty()) trustedSsids.insert(ns);
    }
    for (const mh::SideRouterAnchor& a : cfg.anchors) {
        if (!a.enabled) continue;
        if (!a.gatewayMac.trimmed().isEmpty()) trustedMacs.insert(normalizeMac(a.gatewayMac));
        if (!a.ssid.trimmed().isEmpty()) trustedSsids.insert(a.ssid.trimmed().toLower());
    }

    const QList<mh::PhysicalInterfaceInfo> checkIfaces = activeSceneInterfaces(env);
    for (const mh::PhysicalInterfaceInfo& iface : checkIfaces) {
        const QString mac = normalizeMac(iface.gatewayMac);
        const QString ssid = iface.ssid.trimmed().toLower();
        if (!mac.isEmpty() && trustedMacs.contains(mac)) {
            d.sceneName = QStringLiteral("lan_trusted");
            d.sceneLabel = QStringLiteral("信任内网");
            d.proxyTier = QStringLiteral("L1");
            d.meshShouldStandby = true;
            d.meshShouldRun = false;
            d.reason = QStringLiteral("物理网卡 %1 命中信任网关 MAC (%2)，代理与组网进入待机")
                .arg(iface.friendlyName, iface.gatewayMac);
            return d;
        }
        if (!ssid.isEmpty() && trustedSsids.contains(ssid)) {
            d.sceneName = QStringLiteral("lan_trusted");
            d.sceneLabel = QStringLiteral("信任内网");
            d.proxyTier = QStringLiteral("L1");
            d.meshShouldStandby = true;
            d.meshShouldRun = false;
            d.reason = QStringLiteral("当前 Wi-Fi (%1) 命中信任规则，代理与组网进入待机")
                .arg(iface.ssid);
            return d;
        }
    }

    // 7. Extra probe target hits (internal service reachable -> LAN trusted for mesh standby)
    for (int i = 0; i < extraHits.size(); ++i) {
        if (extraHits[i]) {
            const QString target = (i < cfg.extraProbeTargets.size())
                ? cfg.extraProbeTargets[i]
                : QStringLiteral("#%1").arg(i + 1);
            d.sceneName = QStringLiteral("lan_trusted");
            d.sceneLabel = QStringLiteral("信任内网");
            d.proxyTier = QStringLiteral("L3");
            d.meshShouldStandby = true;
            d.meshShouldRun = false;
            d.reason = QStringLiteral("额外内网锚点 %1 可达，组网自动待机，未发现旁路由故代理保持 L3")
                .arg(target);
            return d;
        }
    }

    // 8. External network -> L3 local proxy + EasyTier mesh active
    d.sceneName = QStringLiteral("external");
    d.sceneLabel = QStringLiteral("外出网络");
    d.proxyTier = QStringLiteral("L3");
    d.meshShouldStandby = false;
    d.meshShouldRun = true;
    d.reason = QStringLiteral("未发现同网段旁路由或信任内网，启用 L3 本机代理与异地组网");
    return d;
}

QString extractPublicIpv4Slash32(const QString& rawUrlOrIp)
{
    QString s = rawUrlOrIp.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    QString host;
    if (s.contains(QStringLiteral("://"))) {
        const QUrl u(s);
        host = u.host().trimmed();
    } else {
        const qsizetype slash = s.indexOf(QLatin1Char('/'));
        if (slash >= 0) {
            s = s.left(slash).trimmed();
        }
        if (s.startsWith(QLatin1Char('[')) || s.count(QLatin1Char(':')) > 1) {
            return {};
        }
        const qsizetype colon = s.indexOf(QLatin1Char(':'));
        host = (colon >= 0) ? s.left(colon).trimmed() : s;
    }

    const QStringList parts = host.split(QLatin1Char('.'));
    if (parts.size() != 4) {
        return {};
    }
    int o[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) {
        const QString& seg = parts[i];
        if (seg.isEmpty() || seg.size() > 3) {
            return {};
        }
        for (const QChar ch : seg) {
            if (!ch.isDigit()) {
                return {};
            }
        }
        bool ok = false;
        const int v = seg.toInt(&ok);
        if (!ok || v < 0 || v > 255) {
            return {};
        }
        o[i] = v;
    }

    // Reject non-public / private / CGNAT / loopback / link-local / fake-ip / multicast ranges
    if (o[0] == 0 || o[0] == 10 || o[0] == 127 || o[0] >= 224) {
        return {};
    }
    if (o[0] == 100 && o[1] >= 64 && o[1] <= 127) {
        return {};
    }
    if (o[0] == 169 && o[1] == 254) {
        return {};
    }
    if (o[0] == 172 && o[1] >= 16 && o[1] <= 31) {
        return {};
    }
    if (o[0] == 192 && o[1] == 168) {
        return {};
    }
    if (o[0] == 198 && (o[1] == 18 || o[1] == 19)) {
        return {};
    }

    return QStringLiteral("%1.%2.%3.%4/32").arg(o[0]).arg(o[1]).arg(o[2]).arg(o[3]);
}

QStringList SceneEngine::normalizeOuterIpv4Cidrs(
    const QStringList& rawIpsOrUrls,
    int maxCount)
{
    QSet<QString> uniqueSet;
    for (const QString& raw : rawIpsOrUrls) {
        const QString host32 = extractPublicIpv4Slash32(raw);
        if (!host32.isEmpty()) {
            uniqueSet.insert(host32);
        }
    }
    QStringList sorted = uniqueSet.values();
    sorted.sort();
    if (maxCount >= 0 && sorted.size() > maxCount) {
        sorted = sorted.mid(0, maxCount);
    }
    return sorted;
}

QStringList SceneEngine::extractDynamicMeshCidrs(
    const QList<et::NetworkProfile>& profiles,
    const QMap<QString, et::NetworkRuntimeInfo>& runtimes,
    const et::RemoteConfigServerSettings& remoteConfig,
    const QStringList& observedOuterCidrs)
{
    QSet<QString> cidrSet;
    QSet<QString> peerOuterSet;

    auto addCidr = [&cidrSet](const QString& raw) {
        const QString norm = normalizeCidr(raw);
        if (!norm.isEmpty()) {
            cidrSet.insert(norm);
        }
    };

    auto addIpSlash24 = [&cidrSet](const QString& rawIp) {
        const QString norm = deriveSlash24FromIpv4(rawIp);
        if (!norm.isEmpty()) {
            cidrSet.insert(norm);
        }
    };

    auto addControlOuterIp = [&cidrSet](const QString& rawEndpoint) {
        const QString host32 = extractPublicIpv4Slash32(rawEndpoint);
        if (!host32.isEmpty()) {
            cidrSet.insert(host32);
        }
    };

    // 0. Remote config server outer IPv4 (always bypass TUN from cold start)
    if (remoteConfig.enabled && !remoteConfig.serverUrl.trimmed().isEmpty()) {
        addControlOuterIp(remoteConfig.serverUrl);
    }

    // 1. Active runtimes: local virtualIpv4 (/24), local proxyCidrs, and every peer's ipv4 (/24), proxyCidrs & outer IPv4s
    for (auto it = runtimes.cbegin(); it != runtimes.cend(); ++it) {
        const et::NetworkRuntimeInfo& rt = it.value();
        if (!rt.running && rt.virtualIpv4.trimmed().isEmpty() && rt.peers.isEmpty() && rt.proxyCidrs.isEmpty()) {
            continue;
        }
        addIpSlash24(rt.virtualIpv4);
        for (const QString& cidr : rt.proxyCidrs) {
            addCidr(cidr);
        }
        for (const et::PeerRuntimeInfo& peer : rt.peers) {
            addIpSlash24(peer.ipv4);
            for (const QString& cidr : peer.proxyCidrs) {
                addCidr(cidr);
            }
            if (!peer.isSelf) {
                for (const QString& ep : peer.remoteEndpoints) {
                    const QString host32 = extractPublicIpv4Slash32(ep);
                    if (!host32.isEmpty()) {
                        peerOuterSet.insert(host32);
                    }
                }
            }
        }
    }

    // 2. Active configured profiles: configured proxyCidrs + static virtual IPv4 subnet + configured peer server IPs
    for (const et::NetworkProfile& prof : profiles) {
        const bool isActiveProfile = prof.desiredEnabled
            || (runtimes.contains(prof.instanceId) && runtimes.value(prof.instanceId).running)
            || (runtimes.contains(prof.instanceName) && runtimes.value(prof.instanceName).running);
        if (!isActiveProfile) {
            continue;
        }
        for (const QString& cidr : prof.proxyCidrs) {
            addCidr(cidr);
        }
        for (const QString& peerUrl : prof.peerUrls) {
            addControlOuterIp(peerUrl);
        }
        if (prof.networkingMethod == QLatin1String("public")) {
            addControlOuterIp(prof.publicServerUrl);
        }
        if (!prof.dhcp && !prof.ipv4.trimmed().isEmpty()) {
            const int prefix = (prof.networkLength >= 1 && prof.networkLength <= 32) ? prof.networkLength : 24;
            if (prefix == 24) {
                addIpSlash24(prof.ipv4);
            } else {
                addCidr(prof.ipv4.trimmed() + QLatin1Char('/') + QString::number(prefix));
            }
        }
    }

    // Cap runtime-discovered peer/observed outer WAN /32s deterministically to avoid bloating Windows routing table
    for (const QString& obs : observedOuterCidrs) {
        const QString host32 = extractPublicIpv4Slash32(obs);
        if (!host32.isEmpty()) {
            peerOuterSet.insert(host32);
        }
    }
    constexpr int kMaxRuntimeOuterPeerCidrs = 32;
    QStringList sortedPeerOuter = peerOuterSet.values();
    sortedPeerOuter.sort();
    for (int i = 0; i < sortedPeerOuter.size() && i < kMaxRuntimeOuterPeerCidrs; ++i) {
        cidrSet.insert(sortedPeerOuter[i]);
    }

    QStringList out = cidrSet.values();
    out.sort();
    return out;
}

mh::AdaptiveSettings SceneEngine::toProbeAdaptiveSettings(const UnifiedSceneSettings& cfg)
{
    mh::AdaptiveSettings s = mh::AdaptiveSettings::defaults();
    s.enabled = cfg.enabled;
    s.probeTimeoutMs = std::clamp(cfg.probeTimeoutMs, 150, 10000);
    s.debounceMs = std::clamp(cfg.debounceMs, 200, 15000);
    s.sideRouters = cfg.anchors;
    s.trustedGatewayMacs = cfg.trustedGatewayMacs;
    s.trustedSsids = cfg.trustedSsids;
    s.l2Action = (normalizeL2Mode(cfg.l2RelayMode) == QStringLiteral("system_proxy"))
        ? QStringLiteral("system_proxy")
        : QStringLiteral("relay_tun");
    return s;
}

QList<bool> SceneEngine::probeExtraTargets(
    const UnifiedSceneSettings& cfg,
    const mh::NetworkEnvironmentSnapshot& env)
{
    QList<bool> hits;
    hits.reserve(cfg.extraProbeTargets.size());
    const int timeoutMs = std::clamp(cfg.probeTimeoutMs, 150, 10000);
    const QList<mh::PhysicalInterfaceInfo> probeIfaces = activeSceneInterfaces(env);

    for (const QString& rawTarget : cfg.extraProbeTargets) {
        bool reachable = false;
#ifdef _WIN32
        const QString trimmed = rawTarget.trimmed();
        const qsizetype colon = trimmed.lastIndexOf(QLatin1Char(':'));
        if (colon > 0 && !probeIfaces.isEmpty()) {
            const QString host = trimmed.left(colon).trimmed();
            bool okPort = false;
            const int port = trimmed.mid(colon + 1).trimmed().toInt(&okPort);
            if (okPort && port > 0 && port <= 65535) {
                for (const mh::PhysicalInterfaceInfo& iface : probeIfaces) {
                    if (probeTcpViaInterface(iface, host, port, timeoutMs)) {
                        reachable = true;
                        break;
                    }
                }
            }
        }
#else
        Q_UNUSED(rawTarget);
        Q_UNUSED(env);
        Q_UNUSED(timeoutMs);
#endif
        hits.append(reachable);
    }
    return hits;
}

} // namespace net
