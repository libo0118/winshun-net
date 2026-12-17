#include "easytier/EasyTierModels.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonValue>
#include <QMap>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QVariantList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace et {
namespace {

QJsonValue fieldValue(const QJsonObject& obj, const QString& primary, const QString& fallback = {})
{
    if (obj.contains(primary)) {
        return obj.value(primary);
    }
    if (!fallback.isEmpty() && obj.contains(fallback)) {
        return obj.value(fallback);
    }
    return QJsonValue(QJsonValue::Undefined);
}

QString readString(const QJsonObject& obj, const QString& primary, const QString& fallback = {},
                   const QString& def = {})
{
    const QJsonValue v = fieldValue(obj, primary, fallback);
    if (v.isString()) {
        return v.toString();
    }
    if (v.isDouble()) {
        return QString::number(v.toDouble());
    }
    return def;
}

bool readBool(const QJsonObject& obj, const QString& primary, bool def,
              const QString& fallback = {})
{
    const QJsonValue v = fieldValue(obj, primary, fallback);
    if (v.isBool()) {
        return v.toBool();
    }
    if (v.isString()) {
        const QString lower = v.toString().trimmed().toLower();
        if (lower == QLatin1String("true") || lower == QLatin1String("1")) {
            return true;
        }
        if (lower == QLatin1String("false") || lower == QLatin1String("0")) {
            return false;
        }
    }
    if (v.isDouble()) {
        return v.toDouble() != 0.0;
    }
    return def;
}

int readInt(const QJsonObject& obj, const QString& primary, int def, const QString& fallback = {})
{
    const QJsonValue v = fieldValue(obj, primary, fallback);
    if (v.isDouble()) {
        return v.toInt(def);
    }
    if (v.isString()) {
        bool ok = false;
        const int parsed = v.toString().trimmed().toInt(&ok);
        if (ok) {
            return parsed;
        }
    }
    return def;
}

std::optional<quint64> parseJsonUInt64(const QJsonValue& v)
{
    if (v.isDouble()) {
        const double d = v.toDouble(-1.0);
        if (d >= 0.0 && std::isfinite(d)) {
            return static_cast<quint64>(d);
        }
        return std::nullopt;
    }
    if (v.isString()) {
        bool ok = false;
        const quint64 parsed = v.toString().trimmed().toULongLong(&ok);
        if (ok) {
            return parsed;
        }
    }
    return std::nullopt;
}

std::optional<double> parseJsonDouble(const QJsonValue& v)
{
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (std::isfinite(d)) {
            return d;
        }
        return std::nullopt;
    }
    if (v.isString()) {
        bool ok = false;
        const double parsed = v.toString().trimmed().toDouble(&ok);
        if (ok && std::isfinite(parsed)) {
            return parsed;
        }
    }
    return std::nullopt;
}

QJsonArray stringListToJson(const QStringList& list)
{
    QJsonArray arr;
    for (const QString& item : list) {
        arr.append(item);
    }
    return arr;
}

QStringList readStringList(const QJsonObject& obj, const QString& primary,
                           const QString& fallback = {})
{
    const QJsonValue v = fieldValue(obj, primary, fallback);
    QStringList out;
    if (!v.isArray()) {
        return out;
    }
    const QJsonArray arr = v.toArray();
    out.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (item.isString()) {
            out.append(item.toString());
        } else if (item.isObject()) {
            const QString url = item.toObject().value(QStringLiteral("url")).toString();
            if (!url.isEmpty()) {
                out.append(url);
            }
        }
    }
    return out;
}

QString formatIpv4U32(quint32 addr)
{
    return QStringLiteral("%1.%2.%3.%4")
        .arg((addr >> 24) & 0xFFu)
        .arg((addr >> 16) & 0xFFu)
        .arg((addr >> 8) & 0xFFu)
        .arg(addr & 0xFFu);
}

QString formatIpv4InetValue(const QJsonValue& val)
{
    if (val.isString()) {
        return val.toString().trimmed();
    }
    if (!val.isObject()) {
        return {};
    }
    const QJsonObject obj = val.toObject();
    const QJsonValue addrVal = obj.value(QStringLiteral("address"));
    std::optional<quint64> rawAddr;
    if (addrVal.isObject()) {
        rawAddr = parseJsonUInt64(addrVal.toObject().value(QStringLiteral("addr")));
    } else if (addrVal.isString()) {
        const QString ipStr = addrVal.toString().trimmed();
        if (!ipStr.isEmpty()) {
            const int netLen = readInt(obj, QStringLiteral("network_length"), 24,
                                       QStringLiteral("networkLength"));
            return ipStr.contains(QLatin1Char('/')) ? ipStr
                                                    : QStringLiteral("%1/%2").arg(ipStr).arg(netLen);
        }
    } else {
        rawAddr = parseJsonUInt64(addrVal);
    }
    if (!rawAddr.has_value() || *rawAddr == 0) {
        return {};
    }
    const QString ip = formatIpv4U32(static_cast<quint32>(*rawAddr & 0xFFFFFFFFull));
    const int netLen = readInt(obj, QStringLiteral("network_length"), 0,
                               QStringLiteral("networkLength"));
    if (netLen > 0 && netLen <= 32) {
        return QStringLiteral("%1/%2").arg(ip).arg(netLen);
    }
    return ip;
}

QString formatCommonUuid(const QJsonValue& val)
{
    if (val.isString()) {
        return val.toString().trimmed();
    }
    if (!val.isObject()) {
        return {};
    }
    const QJsonObject obj = val.toObject();
    const quint32 p1 = static_cast<quint32>(parseJsonUInt64(obj.value(QStringLiteral("part1"))).value_or(0));
    const quint32 p2 = static_cast<quint32>(parseJsonUInt64(obj.value(QStringLiteral("part2"))).value_or(0));
    const quint32 p3 = static_cast<quint32>(parseJsonUInt64(obj.value(QStringLiteral("part3"))).value_or(0));
    const quint32 p4 = static_cast<quint32>(parseJsonUInt64(obj.value(QStringLiteral("part4"))).value_or(0));
    if (p1 == 0 && p2 == 0 && p3 == 0 && p4 == 0) {
        return {};
    }
    const QString h1 = QStringLiteral("%1").arg(p1, 8, 16, QLatin1Char('0'));
    const QString h2 = QStringLiteral("%1").arg(p2, 8, 16, QLatin1Char('0'));
    const QString h3 = QStringLiteral("%1").arg(p3, 8, 16, QLatin1Char('0'));
    const QString h4 = QStringLiteral("%1").arg(p4, 8, 16, QLatin1Char('0'));
    return QStringLiteral("%1-%2-%3-%4-%5%6")
        .arg(h1, h2.left(4), h2.mid(4, 4), h3.left(4), h3.mid(4, 4), h4);
}

QString tomlEscapeString(const QString& input)
{
    QString out;
    out.reserve(input.size() + 8);
    out.append(QLatin1Char('"'));
    for (const QChar ch : input) {
        const ushort u = ch.unicode();
        switch (u) {
        case '\\': out.append(QStringLiteral("\\\\")); break;
        case '"':  out.append(QStringLiteral("\\\"")); break;
        case '\b': out.append(QStringLiteral("\\b")); break;
        case '\t': out.append(QStringLiteral("\\t")); break;
        case '\n': out.append(QStringLiteral("\\n")); break;
        case '\f': out.append(QStringLiteral("\\f")); break;
        case '\r': out.append(QStringLiteral("\\r")); break;
        default:
            if (u < 0x20 || u == 0x7F) {
                out.append(QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0')));
            } else {
                out.append(ch);
            }
            break;
        }
    }
    out.append(QLatin1Char('"'));
    return out;
}

QString tomlStringArray(const QStringList& items)
{
    QStringList encoded;
    encoded.reserve(items.size());
    for (const QString& item : items) {
        const QString trimmed = item.trimmed();
        if (!trimmed.isEmpty()) {
            encoded.append(tomlEscapeString(trimmed));
        }
    }
    return QStringLiteral("[") + encoded.join(QStringLiteral(", ")) + QStringLiteral("]");
}

QString normalizeSocks5Url(const QString& raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.contains(QStringLiteral("://"))) {
        return trimmed;
    }
    bool isPortOnly = false;
    const int port = trimmed.toInt(&isPortOnly);
    if (isPortOnly && port > 0 && port <= 65535) {
        return QStringLiteral("socks5://0.0.0.0:%1").arg(port);
    }
    return QStringLiteral("socks5://") + trimmed;
}

QString normalizeVpnPortalListen(const QString& raw)
{
    QString s = raw.trimmed();
    if (s.startsWith(QStringLiteral("wg://"), Qt::CaseInsensitive)) {
        s = s.mid(5);
    } else if (s.startsWith(QStringLiteral("udp://"), Qt::CaseInsensitive)) {
        s = s.mid(6);
    }
    while (s.endsWith(QLatin1Char('/'))) {
        s.chop(1);
    }
    return s.isEmpty() ? QStringLiteral("0.0.0.0:22022") : s;
}

QString vpnPortalStateToChinese(const QString& raw)
{
    const QString s = raw.trimmed();
    if (s == QLatin1String("3") || s.compare(QStringLiteral("VPN_PORTAL_CLIENT_STATE_ONLINE"), Qt::CaseInsensitive) == 0
        || s.compare(QStringLiteral("Online"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("在线");
    }
    if (s == QLatin1String("2") || s.compare(QStringLiteral("VPN_PORTAL_CLIENT_STATE_CONNECTING"), Qt::CaseInsensitive) == 0
        || s.compare(QStringLiteral("Connecting"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("连接中");
    }
    if (s == QLatin1String("1") || s.compare(QStringLiteral("VPN_PORTAL_CLIENT_STATE_OFFLINE"), Qt::CaseInsensitive) == 0
        || s.compare(QStringLiteral("Offline"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("离线");
    }
    if (s == QLatin1String("4") || s.compare(QStringLiteral("VPN_PORTAL_CLIENT_STATE_ERROR"), Qt::CaseInsensitive) == 0
        || s.compare(QStringLiteral("Error"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("错误");
    }
    return QStringLiteral("未知");
}

} // namespace

QString natTypeToChinese(const QString& rawNatType)
{
    const QString s = rawNatType.trimmed();
    if (s.isEmpty() || s == QLatin1String("0") || s.compare(QStringLiteral("Unknown"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("未知");
    }
    if (s == QLatin1String("1") || s.compare(QStringLiteral("OpenInternet"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("开放公网");
    }
    if (s == QLatin1String("2") || s.compare(QStringLiteral("NoPAT"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("无端口转换");
    }
    if (s == QLatin1String("3") || s.compare(QStringLiteral("FullCone"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("完全锥形");
    }
    if (s == QLatin1String("4") || s.compare(QStringLiteral("Restricted"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("受限锥形");
    }
    if (s == QLatin1String("5") || s.compare(QStringLiteral("PortRestricted"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("端口受限锥形");
    }
    if (s == QLatin1String("6") || s.compare(QStringLiteral("Symmetric"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("对称型");
    }
    if (s == QLatin1String("7") || s.compare(QStringLiteral("SymUdpFirewall"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("对称 UDP 防火墙");
    }
    if (s == QLatin1String("8") || s.compare(QStringLiteral("SymmetricEasyInc"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("递增对称型");
    }
    if (s == QLatin1String("9") || s.compare(QStringLiteral("SymmetricEasyDec"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("递减对称型");
    }
    return s;
}

QString formatHumanBytes(quint64 bytes)
{
    if (bytes < 1024ull) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    static constexpr const char* kUnits[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double value = static_cast<double>(bytes);
    int unitIndex = -1;
    while (value >= 1024.0 && unitIndex < 5) {
        value /= 1024.0;
        ++unitIndex;
    }
    return QStringLiteral("%1 %2")
        .arg(QString::number(value, 'f', 1), QLatin1String(kUnits[unitIndex]));
}

QJsonObject PortForwardEntry::toJson() const
{
    return QJsonObject{
        {QStringLiteral("proto"), proto.isEmpty() ? QStringLiteral("tcp") : proto},
        {QStringLiteral("bindAddr"), bindAddr},
        {QStringLiteral("dstAddr"), dstAddr},
    };
}

PortForwardEntry PortForwardEntry::fromJson(const QJsonObject& obj)
{
    PortForwardEntry entry;
    entry.proto = readString(obj, QStringLiteral("proto"), {}, QStringLiteral("tcp")).trimmed().toLower();
    if (entry.proto.isEmpty()) {
        entry.proto = QStringLiteral("tcp");
    }
    entry.bindAddr = readString(obj, QStringLiteral("bindAddr"), QStringLiteral("bind_addr")).trimmed();
    entry.dstAddr = readString(obj, QStringLiteral("dstAddr"), QStringLiteral("dst_addr")).trimmed();
    return entry;
}

QVariantMap PortForwardEntry::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("proto"), proto.isEmpty() ? QStringLiteral("tcp") : proto},
        {QStringLiteral("bindAddr"), bindAddr},
        {QStringLiteral("dstAddr"), dstAddr},
    };
}

PortForwardEntry PortForwardEntry::fromVariantMap(const QVariantMap& map)
{
    return fromJson(QJsonObject::fromVariantMap(map));
}

QJsonObject NetworkProfile::toJson() const
{
    QJsonArray pfArr;
    for (const PortForwardEntry& pf : portForwards) {
        pfArr.append(pf.toJson());
    }
    return QJsonObject{
        {QStringLiteral("instanceId"), instanceId},
        {QStringLiteral("instanceName"), instanceName},
        {QStringLiteral("desiredEnabled"), desiredEnabled},
        {QStringLiteral("rawTomlMode"), rawTomlMode},
        {QStringLiteral("rawToml"), rawToml},
        {QStringLiteral("networkingMethod"), networkingMethod},
        {QStringLiteral("networkName"), networkName},
        {QStringLiteral("networkSecret"), networkSecret},
        {QStringLiteral("credentialFile"), credentialFile},
        {QStringLiteral("useCredentialMode"), useCredentialMode},
        {QStringLiteral("hostname"), hostname},
        {QStringLiteral("dhcp"), dhcp},
        {QStringLiteral("ipv4"), ipv4},
        {QStringLiteral("networkLength"), networkLength},
        {QStringLiteral("publicServerUrl"), publicServerUrl},
        {QStringLiteral("peerUrls"), stringListToJson(peerUrls)},
        {QStringLiteral("listenerUrls"), stringListToJson(listenerUrls)},
        {QStringLiteral("mappedListeners"), stringListToJson(mappedListeners)},
        {QStringLiteral("proxyCidrs"), stringListToJson(proxyCidrs)},
        {QStringLiteral("enableManualRoutes"), enableManualRoutes},
        {QStringLiteral("routes"), stringListToJson(routes)},
        {QStringLiteral("exitNodes"), stringListToJson(exitNodes)},
        {QStringLiteral("enableSocks5"), enableSocks5},
        {QStringLiteral("socks5Proxy"), socks5Proxy},
        {QStringLiteral("devName"), devName},
        {QStringLiteral("enableVpnPortal"), enableVpnPortal},
        {QStringLiteral("vpnPortalListen"), vpnPortalListen},
        {QStringLiteral("vpnPortalClientNetwork"), vpnPortalClientNetwork},
        {QStringLiteral("portForwards"), pfArr},
        {QStringLiteral("mtu"), mtu},
        {QStringLiteral("defaultProtocol"), defaultProtocol},
        {QStringLiteral("encryptionAlgorithm"), encryptionAlgorithm},
        {QStringLiteral("enableEncryption"), enableEncryption},
        {QStringLiteral("enableIpv6"), enableIpv6},
        {QStringLiteral("latencyFirst"), latencyFirst},
        {QStringLiteral("enableExitNode"), enableExitNode},
        {QStringLiteral("noTun"), noTun},
        {QStringLiteral("useSmoltcp"), useSmoltcp},
        {QStringLiteral("relayNetworkWhitelist"), relayNetworkWhitelist},
        {QStringLiteral("disableP2p"), disableP2p},
        {QStringLiteral("p2pOnly"), p2pOnly},
        {QStringLiteral("relayAllPeerRpc"), relayAllPeerRpc},
        {QStringLiteral("disableUdpHolePunching"), disableUdpHolePunching},
        {QStringLiteral("disableTcpHolePunching"), disableTcpHolePunching},
        {QStringLiteral("disableSymHolePunching"), disableSymHolePunching},
        {QStringLiteral("multiThread"), multiThread},
        {QStringLiteral("bindDevice"), bindDevice},
        {QStringLiteral("enableKcpProxy"), enableKcpProxy},
        {QStringLiteral("enableQuicProxy"), enableQuicProxy},
        {QStringLiteral("acceptDns"), acceptDns},
        {QStringLiteral("privateMode"), privateMode},
        {QStringLiteral("proxyForwardBySystem"), proxyForwardBySystem},
        {QStringLiteral("enableUdpFec"), enableUdpFec},
        {QStringLiteral("dataCompressAlgo"), dataCompressAlgo},
    };
}

NetworkProfile NetworkProfile::fromJson(const QJsonObject& obj)
{
    NetworkProfile p;
    p.instanceId = readString(obj, QStringLiteral("instanceId"), QStringLiteral("instance_id"));
    if (p.instanceId.trimmed().isEmpty()) {
        p.instanceId = readString(obj, QStringLiteral("id"));
    }
    p.instanceName = readString(obj, QStringLiteral("instanceName"), QStringLiteral("instance_name"));
    if (p.instanceName.trimmed().isEmpty()) {
        p.instanceName = readString(obj, QStringLiteral("name"), {}, QStringLiteral("default"));
    }
    p.desiredEnabled = readBool(obj, QStringLiteral("desiredEnabled"), false);
    p.rawTomlMode = readBool(obj, QStringLiteral("rawTomlMode"), false, QStringLiteral("useRawToml"));
    p.rawToml = readString(obj, QStringLiteral("rawToml"));
    const QString fallbackMethod = (obj.contains(QStringLiteral("peers")) || obj.contains(QStringLiteral("peerUrls")))
                                       ? QStringLiteral("manual")
                                       : QStringLiteral("public");
    p.networkingMethod = readString(obj, QStringLiteral("networkingMethod"),
                                    QStringLiteral("networking_method"), fallbackMethod);
    p.networkName = readString(obj, QStringLiteral("networkName"), QStringLiteral("network_name"),
                               QStringLiteral("easytier"));
    p.networkSecret = readString(obj, QStringLiteral("networkSecret"), QStringLiteral("network_secret"));
    p.credentialFile = readString(obj, QStringLiteral("credentialFile"), QStringLiteral("credential_file"));
    p.useCredentialMode = readBool(obj, QStringLiteral("useCredentialMode"), false);
    p.hostname = readString(obj, QStringLiteral("hostname"));
    p.dhcp = readBool(obj, QStringLiteral("dhcp"), true);
    p.ipv4 = readString(obj, QStringLiteral("ipv4"), QStringLiteral("virtual_ipv4"));
    p.networkLength = std::clamp(readInt(obj, QStringLiteral("networkLength"), 24,
                                         QStringLiteral("network_length")), 1, 32);
    p.publicServerUrl = readString(obj, QStringLiteral("publicServerUrl"),
                                   QStringLiteral("public_server_url"),
                                   QStringLiteral("tcp://public.easytier.cn:11010"));
    p.peerUrls = readStringList(obj, QStringLiteral("peerUrls"), QStringLiteral("peer_urls"));
    if (p.peerUrls.isEmpty() && obj.contains(QStringLiteral("peers"))) {
        p.peerUrls = readStringList(obj, QStringLiteral("peers"));
    }
    p.listenerUrls = readStringList(obj, QStringLiteral("listenerUrls"), QStringLiteral("listener_urls"));
    if (!obj.contains(QStringLiteral("listenerUrls")) && !obj.contains(QStringLiteral("listener_urls"))
        && obj.contains(QStringLiteral("listeners"))) {
        p.listenerUrls = readStringList(obj, QStringLiteral("listeners"));
    }
    p.mappedListeners = readStringList(obj, QStringLiteral("mappedListeners"), QStringLiteral("mapped_listeners"));
    p.proxyCidrs = readStringList(obj, QStringLiteral("proxyCidrs"), QStringLiteral("proxy_cidrs"));
    p.enableManualRoutes = readBool(obj, QStringLiteral("enableManualRoutes"), false);
    p.routes = readStringList(obj, QStringLiteral("routes"));
    p.exitNodes = readStringList(obj, QStringLiteral("exitNodes"), QStringLiteral("exit_nodes"));
    p.enableSocks5 = readBool(obj, QStringLiteral("enableSocks5"), false);
    p.socks5Proxy = readString(obj, QStringLiteral("socks5Proxy"), QStringLiteral("socks5_proxy"),
                               QStringLiteral("socks5://0.0.0.0:1080"));
    p.devName = readString(obj, QStringLiteral("devName"), QStringLiteral("dev_name"));
    p.enableVpnPortal = readBool(obj, QStringLiteral("enableVpnPortal"), false);
    p.vpnPortalListen = readString(obj, QStringLiteral("vpnPortalListen"), {},
                                   QStringLiteral("0.0.0.0:22022"));
    p.vpnPortalClientNetwork = readString(obj, QStringLiteral("vpnPortalClientNetwork"), {},
                                          QStringLiteral("10.14.14.2/24"));
    const QJsonValue pfVal = fieldValue(obj, QStringLiteral("portForwards"), QStringLiteral("port_forwards"));
    if (pfVal.isArray()) {
        for (const QJsonValue& item : pfVal.toArray()) {
            if (item.isObject()) {
                p.portForwards.append(PortForwardEntry::fromJson(item.toObject()));
            }
        }
    }
    p.mtu = readInt(obj, QStringLiteral("mtu"), 1380);
    p.defaultProtocol = readString(obj, QStringLiteral("defaultProtocol"),
                                   QStringLiteral("default_protocol"), QStringLiteral("tcp"));
    p.encryptionAlgorithm = readString(obj, QStringLiteral("encryptionAlgorithm"),
                                       QStringLiteral("encryption_algorithm"), QStringLiteral("aes-gcm"));
    p.enableEncryption = readBool(obj, QStringLiteral("enableEncryption"), true,
                                  QStringLiteral("enable_encryption"));
    p.enableIpv6 = readBool(obj, QStringLiteral("enableIpv6"), true, QStringLiteral("enable_ipv6"));
    p.latencyFirst = readBool(obj, QStringLiteral("latencyFirst"), false, QStringLiteral("latency_first"));
    p.enableExitNode = readBool(obj, QStringLiteral("enableExitNode"), false, QStringLiteral("enable_exit_node"));
    p.noTun = readBool(obj, QStringLiteral("noTun"), false, QStringLiteral("no_tun"));
    p.useSmoltcp = readBool(obj, QStringLiteral("useSmoltcp"), false, QStringLiteral("use_smoltcp"));
    p.relayNetworkWhitelist = readString(obj, QStringLiteral("relayNetworkWhitelist"),
                                         QStringLiteral("relay_network_whitelist"), QStringLiteral("*"));
    p.disableP2p = readBool(obj, QStringLiteral("disableP2p"), false, QStringLiteral("disable_p2p"));
    p.p2pOnly = readBool(obj, QStringLiteral("p2pOnly"), false, QStringLiteral("p2p_only"));
    p.relayAllPeerRpc = readBool(obj, QStringLiteral("relayAllPeerRpc"), false,
                                 QStringLiteral("relay_all_peer_rpc"));
    p.disableUdpHolePunching = readBool(obj, QStringLiteral("disableUdpHolePunching"), false,
                                        QStringLiteral("disable_udp_hole_punching"));
    p.disableTcpHolePunching = readBool(obj, QStringLiteral("disableTcpHolePunching"), false,
                                        QStringLiteral("disable_tcp_hole_punching"));
    p.disableSymHolePunching = readBool(obj, QStringLiteral("disableSymHolePunching"), false,
                                        QStringLiteral("disable_sym_hole_punching"));
    p.multiThread = readBool(obj, QStringLiteral("multiThread"), true, QStringLiteral("multi_thread"));
    p.bindDevice = readBool(obj, QStringLiteral("bindDevice"), true, QStringLiteral("bind_device"));
    p.enableKcpProxy = readBool(obj, QStringLiteral("enableKcpProxy"), false, QStringLiteral("enable_kcp_proxy"));
    p.enableQuicProxy = readBool(obj, QStringLiteral("enableQuicProxy"), false, QStringLiteral("enable_quic_proxy"));
    p.acceptDns = readBool(obj, QStringLiteral("acceptDns"), false, QStringLiteral("accept_dns"));
    p.privateMode = readBool(obj, QStringLiteral("privateMode"), false, QStringLiteral("private_mode"));
    p.proxyForwardBySystem = readBool(obj, QStringLiteral("proxyForwardBySystem"), false,
                                      QStringLiteral("proxy_forward_by_system"));
    p.enableUdpFec = readBool(obj, QStringLiteral("enableUdpFec"), false, QStringLiteral("enable_udp_fec"));
    p.dataCompressAlgo = readString(obj, QStringLiteral("dataCompressAlgo"),
                                    QStringLiteral("data_compress_algo"), QStringLiteral("None"));
    return p;
}

QVariantMap NetworkProfile::toVariantMap() const
{
    QVariantMap m = toJson().toVariantMap();
    m.insert(QStringLiteral("peerUrls"), peerUrls);
    m.insert(QStringLiteral("listenerUrls"), listenerUrls);
    m.insert(QStringLiteral("mappedListeners"), mappedListeners);
    m.insert(QStringLiteral("proxyCidrs"), proxyCidrs);
    m.insert(QStringLiteral("routes"), routes);
    m.insert(QStringLiteral("exitNodes"), exitNodes);
    QVariantList pfList;
    pfList.reserve(portForwards.size());
    for (const PortForwardEntry& pf : portForwards) {
        pfList.append(pf.toVariantMap());
    }
    m.insert(QStringLiteral("portForwards"), pfList);
    return m;
}

NetworkProfile NetworkProfile::fromVariantMap(const QVariantMap& map)
{
    return fromJson(QJsonObject::fromVariantMap(map));
}

NetworkProfile defaultProfile(const QString& instanceName)
{
    NetworkProfile p;
    p.instanceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.instanceName = instanceName.trimmed().isEmpty() ? QStringLiteral("default") : instanceName.trimmed();
    p.listenerUrls = {
        QStringLiteral("tcp://0.0.0.0:11010"),
        QStringLiteral("udp://0.0.0.0:11010"),
        QStringLiteral("wg://0.0.0.0:11011"),
    };
    return p;
}

QJsonArray profilesToJsonArray(const QList<NetworkProfile>& profiles)
{
    QJsonArray arr;
    for (const NetworkProfile& profile : profiles) {
        arr.append(profile.toJson());
    }
    return arr;
}

QList<NetworkProfile> profilesFromJsonArray(const QJsonArray& arr)
{
    QList<NetworkProfile> out;
    out.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (item.isObject()) {
            out.append(NetworkProfile::fromJson(item.toObject()));
        }
    }
    return out;
}

QJsonObject RemoteConfigServerSettings::toJson() const
{
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("serverUrl"), serverUrl},
        {QStringLiteral("hostname"), hostname},
        {QStringLiteral("machineId"), machineId},
        {QStringLiteral("secureMode"), secureMode},
    };
}

RemoteConfigServerSettings RemoteConfigServerSettings::fromJson(const QJsonObject& obj)
{
    RemoteConfigServerSettings s;
    s.enabled = readBool(obj, QStringLiteral("enabled"), false);
    s.serverUrl = readString(obj, QStringLiteral("serverUrl"), QStringLiteral("server_url"));
    s.hostname = readString(obj, QStringLiteral("hostname"));
    s.machineId = readString(obj, QStringLiteral("machineId"), QStringLiteral("machine_id"));
    s.secureMode = readBool(obj, QStringLiteral("secureMode"), true, QStringLiteral("secure_mode"));
    return s;
}

QVariantMap RemoteConfigServerSettings::toVariantMap() const
{
    return toJson().toVariantMap();
}

RemoteConfigServerSettings RemoteConfigServerSettings::fromVariantMap(const QVariantMap& map)
{
    return fromJson(QJsonObject::fromVariantMap(map));
}

QVariantMap PeerRuntimeInfo::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("peerId"), static_cast<qulonglong>(peerId)},
        {QStringLiteral("isSelf"), isSelf},
        {QStringLiteral("isPublicServer"), isPublicServer},
        {QStringLiteral("avoidRelayData"), avoidRelayData},
        {QStringLiteral("ipv4"), ipv4},
        {QStringLiteral("hostname"), hostname},
        {QStringLiteral("version"), version},
        {QStringLiteral("cost"), cost},
        {QStringLiteral("routeType"), routeType},
        {QStringLiteral("tunnelProto"), tunnelProto},
        {QStringLiteral("latencyMs"), latencyMs},
        {QStringLiteral("latencyText"), latencyText},
        {QStringLiteral("lossRate"), lossRate},
        {QStringLiteral("lossRateText"), lossRateText},
        {QStringLiteral("txBytes"), static_cast<qulonglong>(txBytes)},
        {QStringLiteral("rxBytes"), static_cast<qulonglong>(rxBytes)},
        {QStringLiteral("txText"), txText},
        {QStringLiteral("rxText"), rxText},
        {QStringLiteral("natType"), natType},
        {QStringLiteral("natTypeRaw"), natTypeRaw},
        {QStringLiteral("proxyCidrs"), proxyCidrs},
        {QStringLiteral("instId"), instId},
    };
}

QVariantMap EventLogItem::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("timeText"), timeText},
        {QStringLiteral("rawTime"), rawTime},
        {QStringLiteral("eventType"), eventType},
        {QStringLiteral("title"), title},
        {QStringLiteral("summary"), summary},
        {QStringLiteral("rawJson"), rawJson},
        {QStringLiteral("severity"), severity},
    };
}

QVariantMap VpnPortalClientSummary::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("virtualIp"), virtualIp},
        {QStringLiteral("groups"), groups},
        {QStringLiteral("state"), state},
        {QStringLiteral("stateRaw"), stateRaw},
        {QStringLiteral("peerId"), static_cast<qulonglong>(peerId)},
        {QStringLiteral("hasPeerId"), hasPeerId},
        {QStringLiteral("endpoint"), endpoint},
        {QStringLiteral("tunnelIp"), tunnelIp},
        {QStringLiteral("clientConfig"), clientConfig},
        {QStringLiteral("error"), error},
    };
}

QVariantMap VpnPortalSummary::toVariantMap() const
{
    QVariantList clientList;
    clientList.reserve(clients.size());
    for (const VpnPortalClientSummary& c : clients) {
        clientList.append(c.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("available"), available},
        {QStringLiteral("vpnType"), vpnType},
        {QStringLiteral("listener"), listener},
        {QStringLiteral("clientConfig"), clientConfig},
        {QStringLiteral("connectedClients"), connectedClients},
        {QStringLiteral("clients"), clientList},
        {QStringLiteral("errorMsg"), errorMsg},
    };
}

QVariantMap NetworkRuntimeInfo::toVariantMap() const
{
    QVariantList peerList;
    peerList.reserve(peers.size());
    for (const PeerRuntimeInfo& peer : peers) {
        peerList.append(peer.toVariantMap());
    }
    QVariantList eventList;
    eventList.reserve(events.size());
    for (const EventLogItem& ev : events) {
        eventList.append(ev.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("instanceName"), instanceName},
        {QStringLiteral("running"), running},
        {QStringLiteral("errorMsg"), errorMsg},
        {QStringLiteral("devName"), devName},
        {QStringLiteral("myPeerId"), static_cast<qulonglong>(myPeerId)},
        {QStringLiteral("virtualIpv4"), virtualIpv4},
        {QStringLiteral("hostname"), hostname},
        {QStringLiteral("version"), version},
        {QStringLiteral("natType"), natType},
        {QStringLiteral("listeners"), listeners},
        {QStringLiteral("proxyCidrs"), proxyCidrs},
        {QStringLiteral("peers"), peerList},
        {QStringLiteral("events"), eventList},
        {QStringLiteral("totalTxBytes"), static_cast<qulonglong>(totalTxBytes)},
        {QStringLiteral("totalRxBytes"), static_cast<qulonglong>(totalRxBytes)},
        {QStringLiteral("totalTxText"), formatHumanBytes(totalTxBytes)},
        {QStringLiteral("totalRxText"), formatHumanBytes(totalRxBytes)},
    };
}

QString generateTomlFromProfile(const NetworkProfile& profile, bool ignoreRawTomlMode)
{
    if (!ignoreRawTomlMode && profile.rawTomlMode && !profile.rawToml.trimmed().isEmpty()) {
        return profile.rawToml;
    }

    QStringList lines;
    const QString instName = profile.instanceName.trimmed().isEmpty()
                                 ? QStringLiteral("default")
                                 : profile.instanceName.trimmed();
    lines.append(QStringLiteral("instance_name = %1").arg(tomlEscapeString(instName)));

    const QUuid parsedId = QUuid::fromString(profile.instanceId.trimmed());
    if (!parsedId.isNull()) {
        lines.append(QStringLiteral("instance_id = %1")
                         .arg(tomlEscapeString(parsedId.toString(QUuid::WithoutBraces))));
    }

    if (!profile.hostname.trimmed().isEmpty()) {
        lines.append(QStringLiteral("hostname = %1")
                         .arg(tomlEscapeString(profile.hostname.trimmed())));
    }

    lines.append(QStringLiteral("dhcp = %1")
                     .arg(profile.dhcp ? QStringLiteral("true") : QStringLiteral("false")));

    if (!profile.dhcp && !profile.ipv4.trimmed().isEmpty()) {
        QString ipv4 = profile.ipv4.trimmed();
        if (!ipv4.contains(QLatin1Char('/'))) {
            const int prefix = std::clamp(profile.networkLength, 1, 32);
            ipv4 = QStringLiteral("%1/%2").arg(ipv4).arg(prefix);
        }
        lines.append(QStringLiteral("ipv4 = %1").arg(tomlEscapeString(ipv4)));
    }

    lines.append(QStringLiteral("listeners = %1").arg(tomlStringArray(profile.listenerUrls)));

    auto hasNonEmpty = [](const QStringList& list) {
        for (const QString& s : list) {
            if (!s.trimmed().isEmpty()) {
                return true;
            }
        }
        return false;
    };

    if (hasNonEmpty(profile.mappedListeners)) {
        lines.append(QStringLiteral("mapped_listeners = %1")
                         .arg(tomlStringArray(profile.mappedListeners)));
    }
    if (profile.enableManualRoutes) {
        lines.append(QStringLiteral("routes = %1").arg(tomlStringArray(profile.routes)));
    }
    if (hasNonEmpty(profile.exitNodes)) {
        lines.append(QStringLiteral("exit_nodes = %1").arg(tomlStringArray(profile.exitNodes)));
    }
    if (profile.enableSocks5) {
        const QString socksUrl = normalizeSocks5Url(profile.socks5Proxy);
        if (!socksUrl.isEmpty()) {
            lines.append(QStringLiteral("socks5_proxy = %1").arg(tomlEscapeString(socksUrl)));
        }
    }
    if (!profile.credentialFile.trimmed().isEmpty()) {
        lines.append(QStringLiteral("credential_file = %1")
                         .arg(tomlEscapeString(profile.credentialFile.trimmed())));
    }

    lines.append(QString());
    lines.append(QStringLiteral("[network_identity]"));
    lines.append(QStringLiteral("network_name = %1").arg(tomlEscapeString(profile.networkName)));
    if (!profile.useCredentialMode) {
        lines.append(QStringLiteral("network_secret = %1")
                         .arg(tomlEscapeString(profile.networkSecret)));
    } else {
        lines.append(QString());
        lines.append(QStringLiteral("[secure_mode]"));
        lines.append(QStringLiteral("enabled = true"));
    }

    const QString method = profile.networkingMethod.trimmed().toLower();
    QStringList activePeers;
    if (method == QLatin1String("public")) {
        if (!profile.publicServerUrl.trimmed().isEmpty()) {
            activePeers.append(profile.publicServerUrl.trimmed());
        }
    } else if (method == QLatin1String("manual")) {
        for (const QString& url : profile.peerUrls) {
            if (!url.trimmed().isEmpty()) {
                activePeers.append(url.trimmed());
            }
        }
    }
    for (const QString& peerUri : activePeers) {
        lines.append(QString());
        lines.append(QStringLiteral("[[peer]]"));
        lines.append(QStringLiteral("uri = %1").arg(tomlEscapeString(peerUri)));
    }

    for (const QString& rawProxy : profile.proxyCidrs) {
        const QString trimmed = rawProxy.trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        QString cidr = trimmed;
        QString mapped;
        qsizetype sepIdx = trimmed.indexOf(QStringLiteral("->"));
        if (sepIdx < 0) {
            sepIdx = trimmed.indexOf(QStringLiteral("=>"));
        }
        if (sepIdx > 0) {
            cidr = trimmed.left(sepIdx).trimmed();
            mapped = trimmed.mid(sepIdx + 2).trimmed();
        }
        if (cidr.isEmpty()) {
            continue;
        }
        lines.append(QString());
        lines.append(QStringLiteral("[[proxy_network]]"));
        lines.append(QStringLiteral("cidr = %1").arg(tomlEscapeString(cidr)));
        if (!mapped.isEmpty()) {
            lines.append(QStringLiteral("mapped_cidr = %1").arg(tomlEscapeString(mapped)));
        }
    }

    for (const PortForwardEntry& pf : profile.portForwards) {
        const QString bindAddr = pf.bindAddr.trimmed();
        const QString dstAddr = pf.dstAddr.trimmed();
        if (bindAddr.isEmpty() || dstAddr.isEmpty()) {
            continue;
        }
        const QString proto = pf.proto.trimmed().isEmpty()
                                  ? QStringLiteral("tcp")
                                  : pf.proto.trimmed().toLower();
        lines.append(QString());
        lines.append(QStringLiteral("[[port_forward]]"));
        lines.append(QStringLiteral("proto = %1").arg(tomlEscapeString(proto)));
        lines.append(QStringLiteral("bind_addr = %1").arg(tomlEscapeString(bindAddr)));
        lines.append(QStringLiteral("dst_addr = %1").arg(tomlEscapeString(dstAddr)));
    }

    if (profile.enableVpnPortal) {
        lines.append(QString());
        lines.append(QStringLiteral("[vpn_portal_config]"));
        lines.append(QStringLiteral("enabled = true"));
        lines.append(QStringLiteral("wireguard_listen = %1")
                         .arg(tomlEscapeString(normalizeVpnPortalListen(profile.vpnPortalListen))));
        const QString clientNet = profile.vpnPortalClientNetwork.trimmed();
        if (!clientNet.isEmpty()) {
            const QString virtualIp = clientNet.contains(QLatin1Char('/'))
                                          ? clientNet
                                          : (clientNet + QStringLiteral("/24"));
            lines.append(QString());
            lines.append(QStringLiteral("[[vpn_portal_config.clients]]"));
            lines.append(QStringLiteral("name = \"client-1\""));
            lines.append(QStringLiteral("virtual_ip = %1").arg(tomlEscapeString(virtualIp)));
        }
    }

    QStringList flagLines;
    auto addBoolFlag = [&](const char* key, bool value, bool defaultValue) {
        if (value != defaultValue) {
            flagLines.append(QStringLiteral("%1 = %2")
                                 .arg(QLatin1String(key),
                                      value ? QStringLiteral("true") : QStringLiteral("false")));
        }
    };

    if (!profile.devName.trimmed().isEmpty()) {
        flagLines.append(QStringLiteral("dev_name = %1")
                             .arg(tomlEscapeString(profile.devName.trimmed())));
    }
    const QString defProto = profile.defaultProtocol.trimmed().toLower();
    if (!defProto.isEmpty() && defProto != QLatin1String("tcp")) {
        flagLines.append(QStringLiteral("default_protocol = %1").arg(tomlEscapeString(defProto)));
    }
    const QString encAlgo = profile.encryptionAlgorithm.trimmed().toLower();
    if (!encAlgo.isEmpty() && encAlgo != QLatin1String("aes-gcm")) {
        flagLines.append(QStringLiteral("encryption_algorithm = %1")
                             .arg(tomlEscapeString(encAlgo)));
    }
    if (profile.mtu > 0 && profile.mtu != 1380) {
        flagLines.append(QStringLiteral("mtu = %1").arg(profile.mtu));
    }
    if (profile.relayNetworkWhitelist != QLatin1String("*")) {
        flagLines.append(QStringLiteral("relay_network_whitelist = %1")
                             .arg(tomlEscapeString(profile.relayNetworkWhitelist)));
    }

    QString compress = profile.dataCompressAlgo.trimmed();
    if (compress.compare(QStringLiteral("zstd"), Qt::CaseInsensitive) == 0) {
        compress = QStringLiteral("Zstd");
    } else if (compress.compare(QStringLiteral("lzo"), Qt::CaseInsensitive) == 0) {
        compress = QStringLiteral("Lzo");
    } else if (compress.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) {
        compress = QStringLiteral("None");
    }
    if (!compress.isEmpty() && compress != QLatin1String("None")) {
        flagLines.append(QStringLiteral("data_compress_algo = %1").arg(tomlEscapeString(compress)));
    }

    addBoolFlag("enable_encryption", profile.enableEncryption, true);
    addBoolFlag("enable_ipv6", profile.enableIpv6, true);
    addBoolFlag("latency_first", profile.latencyFirst, false);
    addBoolFlag("enable_exit_node", profile.enableExitNode, false);
    addBoolFlag("no_tun", profile.noTun, false);
    addBoolFlag("use_smoltcp", profile.useSmoltcp, false);
    addBoolFlag("disable_p2p", profile.disableP2p, false);
    addBoolFlag("p2p_only", profile.p2pOnly, false);
    addBoolFlag("relay_all_peer_rpc", profile.relayAllPeerRpc, false);
    addBoolFlag("disable_udp_hole_punching", profile.disableUdpHolePunching, false);
    addBoolFlag("disable_tcp_hole_punching", profile.disableTcpHolePunching, false);
    addBoolFlag("disable_sym_hole_punching", profile.disableSymHolePunching, false);
    addBoolFlag("multi_thread", profile.multiThread, true);
    addBoolFlag("bind_device", profile.bindDevice, true);
    addBoolFlag("enable_kcp_proxy", profile.enableKcpProxy, false);
    addBoolFlag("enable_quic_proxy", profile.enableQuicProxy, false);
    addBoolFlag("accept_dns", profile.acceptDns, false);
    addBoolFlag("private_mode", profile.privateMode, false);
    addBoolFlag("proxy_forward_by_system", profile.proxyForwardBySystem, false);
    addBoolFlag("enable_udp_fec", profile.enableUdpFec, false);

    if (!flagLines.isEmpty()) {
        lines.append(QString());
        lines.append(QStringLiteral("[flags]"));
        lines.append(flagLines);
    }

    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

namespace {

struct TomlValue {
    enum class Kind { String, Bool, Int, StringArray, Other };
    Kind kind = Kind::Other;
    QString strVal;
    bool boolVal = false;
    qint64 intVal = 0;
    QStringList arrVal;
};

struct TomlSection {
    QString name;
    bool isArray = false;
    QList<QPair<QString, TomlValue>> entries;
};

class TomlParser {
public:
    explicit TomlParser(const QString& text) : m_src(text) {}

    bool parse(QList<TomlSection>& outSections, QString& outError)
    {
        outSections.clear();
        TomlSection root;
        root.name = QString();
        outSections.append(root);

        while (true) {
            skipWhitespaceAndComments(true);
            if (eof()) {
                return true;
            }
            if (peek() == QLatin1Char('[')) {
                TomlSection sec;
                if (!parseHeader(sec, outError)) {
                    return false;
                }
                outSections.append(sec);
            } else {
                QString key;
                if (!parseKey(key, outError)) {
                    return false;
                }
                skipInlineSpaces();
                if (eof() || peek() != QLatin1Char('=')) {
                    outError = QStringLiteral("第 %1 行缺少 '='").arg(m_line);
                    return false;
                }
                advance();
                skipInlineSpaces();
                TomlValue val;
                if (!parseValue(val, outError)) {
                    return false;
                }
                skipInlineSpaces();
                if (!eof() && peek() == QLatin1Char('#')) {
                    skipToEol();
                }
                if (!eof() && peek() != QLatin1Char('\n') && peek() != QLatin1Char('\r')) {
                    outError = QStringLiteral("第 %1 行存在多余内容").arg(m_line);
                    return false;
                }
                outSections.last().entries.append({key, val});
            }
        }
    }

private:
    bool eof() const { return m_pos >= m_src.size(); }
    QChar peek(qsizetype offset = 0) const
    {
        return (m_pos + offset < m_src.size()) ? m_src.at(m_pos + offset) : QChar();
    }
    QChar advance()
    {
        const QChar c = m_src.at(m_pos++);
        if (c == QLatin1Char('\n')) {
            ++m_line;
        }
        return c;
    }
    void skipInlineSpaces()
    {
        while (!eof() && (peek() == QLatin1Char(' ') || peek() == QLatin1Char('\t'))) {
            advance();
        }
    }
    void skipToEol()
    {
        while (!eof() && peek() != QLatin1Char('\n')) {
            advance();
        }
    }
    void skipWhitespaceAndComments(bool allowNewlines)
    {
        while (!eof()) {
            const QChar c = peek();
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t')
                || (allowNewlines && (c == QLatin1Char('\n') || c == QLatin1Char('\r')))) {
                advance();
            } else if (c == QLatin1Char('#')) {
                skipToEol();
            } else {
                break;
            }
        }
    }

    static bool isBareKeyChar(QChar c)
    {
        return (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            || (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            || c == QLatin1Char('_') || c == QLatin1Char('-');
    }

    bool parseKeySegment(QString& outSeg, QString& outError)
    {
        skipInlineSpaces();
        if (eof()) {
            outError = QStringLiteral("第 %1 行意外结束，期望键名").arg(m_line);
            return false;
        }
        if (peek() == QLatin1Char('"')) {
            return parseBasicString(outSeg, outError);
        }
        if (peek() == QLatin1Char('\'')) {
            return parseLiteralString(outSeg, outError);
        }
        const qsizetype start = m_pos;
        while (!eof() && isBareKeyChar(peek())) {
            advance();
        }
        if (m_pos == start) {
            outError = QStringLiteral("第 %1 行存在非法键名字符").arg(m_line);
            return false;
        }
        outSeg = m_src.mid(start, m_pos - start);
        return true;
    }

    bool parseKey(QString& outKey, QString& outError)
    {
        QStringList parts;
        while (true) {
            QString seg;
            if (!parseKeySegment(seg, outError)) {
                return false;
            }
            parts.append(seg);
            skipInlineSpaces();
            if (!eof() && peek() == QLatin1Char('.')) {
                advance();
                continue;
            }
            break;
        }
        outKey = parts.join(QLatin1Char('.'));
        return true;
    }

    bool parseHeader(TomlSection& outSec, QString& outError)
    {
        advance(); // first '['
        if (!eof() && peek() == QLatin1Char('[')) {
            outSec.isArray = true;
            advance();
        }
        skipInlineSpaces();
        if (!parseKey(outSec.name, outError)) {
            return false;
        }
        skipInlineSpaces();
        if (eof() || peek() != QLatin1Char(']')) {
            outError = QStringLiteral("第 %1 行节标题缺少 ']'").arg(m_line);
            return false;
        }
        advance();
        if (outSec.isArray) {
            if (eof() || peek() != QLatin1Char(']')) {
                outError = QStringLiteral("第 %1 行数组节标题缺少 ']]'").arg(m_line);
                return false;
            }
            advance();
        }
        skipInlineSpaces();
        if (!eof() && peek() == QLatin1Char('#')) {
            skipToEol();
        }
        if (!eof() && peek() != QLatin1Char('\n') && peek() != QLatin1Char('\r')) {
            outError = QStringLiteral("第 %1 行节标题后存在多余内容").arg(m_line);
            return false;
        }
        return true;
    }

    bool parseBasicString(QString& outStr, QString& outError)
    {
        advance(); // opening '"'
        const bool multi = (peek() == QLatin1Char('"') && peek(1) == QLatin1Char('"'));
        if (multi) {
            advance();
            advance();
            if (peek() == QLatin1Char('\r') && peek(1) == QLatin1Char('\n')) {
                advance();
                advance();
            } else if (peek() == QLatin1Char('\n')) {
                advance();
            }
        }
        outStr.clear();
        while (!eof()) {
            const QChar c = advance();
            if (c == QLatin1Char('"')) {
                if (!multi) {
                    return true;
                }
                if (peek() == QLatin1Char('"') && peek(1) == QLatin1Char('"')) {
                    advance();
                    advance();
                    return true;
                }
                outStr.append(c);
                continue;
            }
            if (!multi && (c == QLatin1Char('\n') || c == QLatin1Char('\r'))) {
                outError = QStringLiteral("第 %1 行字符串未闭合").arg(m_line);
                return false;
            }
            if (c == QLatin1Char('\\')) {
                if (eof()) {
                    outError = QStringLiteral("第 %1 行转义序列未结束").arg(m_line);
                    return false;
                }
                const QChar esc = advance();
                switch (esc.unicode()) {
                case 'b': outStr.append(QLatin1Char('\b')); break;
                case 't': outStr.append(QLatin1Char('\t')); break;
                case 'n': outStr.append(QLatin1Char('\n')); break;
                case 'f': outStr.append(QLatin1Char('\f')); break;
                case 'r': outStr.append(QLatin1Char('\r')); break;
                case '"': outStr.append(QLatin1Char('"')); break;
                case '\\': outStr.append(QLatin1Char('\\')); break;
                case 'u':
                case 'U': {
                    const int digits = (esc == QLatin1Char('u')) ? 4 : 8;
                    if (m_pos + digits > m_src.size()) {
                        outError = QStringLiteral("第 %1 行 Unicode 转义不完整").arg(m_line);
                        return false;
                    }
                    bool ok = false;
                    const uint cp = m_src.mid(m_pos, digits).toUInt(&ok, 16);
                    if (!ok) {
                        outError = QStringLiteral("第 %1 行非法 Unicode 转义").arg(m_line);
                        return false;
                    }
                    m_pos += digits;
                    const char32_t ucs = static_cast<char32_t>(cp);
                    outStr.append(QString::fromUcs4(&ucs, 1));
                    break;
                }
                default:
                    if (multi && (esc == QLatin1Char('\n') || esc == QLatin1Char('\r')
                                  || esc == QLatin1Char(' ') || esc == QLatin1Char('\t'))) {
                        while (!eof() && (peek() == QLatin1Char(' ') || peek() == QLatin1Char('\t')
                                          || peek() == QLatin1Char('\n') || peek() == QLatin1Char('\r'))) {
                            advance();
                        }
                    } else {
                        outError = QStringLiteral("第 %1 行未知转义字符 '\\%2'").arg(m_line).arg(esc);
                        return false;
                    }
                    break;
                }
            } else {
                outStr.append(c);
            }
        }
        outError = QStringLiteral("第 %1 行字符串未闭合").arg(m_line);
        return false;
    }

    bool parseLiteralString(QString& outStr, QString& outError)
    {
        advance(); // opening '\''
        const bool multi = (peek() == QLatin1Char('\'') && peek(1) == QLatin1Char('\''));
        if (multi) {
            advance();
            advance();
            if (peek() == QLatin1Char('\r') && peek(1) == QLatin1Char('\n')) {
                advance();
                advance();
            } else if (peek() == QLatin1Char('\n')) {
                advance();
            }
        }
        outStr.clear();
        while (!eof()) {
            const QChar c = advance();
            if (c == QLatin1Char('\'')) {
                if (!multi) {
                    return true;
                }
                if (peek() == QLatin1Char('\'') && peek(1) == QLatin1Char('\'')) {
                    advance();
                    advance();
                    return true;
                }
                outStr.append(c);
                continue;
            }
            if (!multi && (c == QLatin1Char('\n') || c == QLatin1Char('\r'))) {
                outError = QStringLiteral("第 %1 行字面量字符串未闭合").arg(m_line);
                return false;
            }
            outStr.append(c);
        }
        outError = QStringLiteral("第 %1 行字面量字符串未闭合").arg(m_line);
        return false;
    }

    bool parseInlineTable(QString& outError)
    {
        advance(); // '{'
        while (true) {
            skipInlineSpaces();
            if (eof()) {
                outError = QStringLiteral("第 %1 行内联表未闭合").arg(m_line);
                return false;
            }
            if (peek() == QLatin1Char('}')) {
                advance();
                return true;
            }
            QString k;
            if (!parseKey(k, outError)) {
                return false;
            }
            skipInlineSpaces();
            if (eof() || peek() != QLatin1Char('=')) {
                outError = QStringLiteral("第 %1 行内联表缺少 '='").arg(m_line);
                return false;
            }
            advance();
            skipInlineSpaces();
            TomlValue ignored;
            if (!parseValue(ignored, outError)) {
                return false;
            }
            skipInlineSpaces();
            if (!eof() && peek() == QLatin1Char(',')) {
                advance();
                continue;
            }
            if (!eof() && peek() == QLatin1Char('}')) {
                advance();
                return true;
            }
            outError = QStringLiteral("第 %1 行内联表缺少 ',' 或 '}'").arg(m_line);
            return false;
        }
    }

    bool parseArray(TomlValue& outVal, QString& outError)
    {
        advance(); // '['
        outVal.kind = TomlValue::Kind::StringArray;
        outVal.arrVal.clear();
        bool allStrings = true;
        while (true) {
            skipWhitespaceAndComments(true);
            if (eof()) {
                outError = QStringLiteral("第 %1 行数组缺少 ']'").arg(m_line);
                return false;
            }
            if (peek() == QLatin1Char(']')) {
                advance();
                if (!allStrings) {
                    outVal.kind = TomlValue::Kind::Other;
                }
                return true;
            }
            TomlValue elem;
            if (!parseValue(elem, outError)) {
                return false;
            }
            if (elem.kind == TomlValue::Kind::String) {
                outVal.arrVal.append(elem.strVal);
            } else {
                allStrings = false;
            }
            skipWhitespaceAndComments(true);
            if (!eof() && peek() == QLatin1Char(',')) {
                advance();
                continue;
            }
            if (!eof() && peek() == QLatin1Char(']')) {
                advance();
                if (!allStrings) {
                    outVal.kind = TomlValue::Kind::Other;
                }
                return true;
            }
            outError = QStringLiteral("第 %1 行数组缺少 ',' 或 ']'").arg(m_line);
            return false;
        }
    }

    bool parseValue(TomlValue& outVal, QString& outError)
    {
        if (eof()) {
            outError = QStringLiteral("第 %1 行缺少值").arg(m_line);
            return false;
        }
        const QChar c = peek();
        if (c == QLatin1Char('"')) {
            outVal.kind = TomlValue::Kind::String;
            return parseBasicString(outVal.strVal, outError);
        }
        if (c == QLatin1Char('\'')) {
            outVal.kind = TomlValue::Kind::String;
            return parseLiteralString(outVal.strVal, outError);
        }
        if (c == QLatin1Char('[')) {
            return parseArray(outVal, outError);
        }
        if (c == QLatin1Char('{')) {
            outVal.kind = TomlValue::Kind::Other;
            return parseInlineTable(outError);
        }
        const qsizetype start = m_pos;
        while (!eof()) {
            const QChar ch = peek();
            if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t') || ch == QLatin1Char('\n')
                || ch == QLatin1Char('\r') || ch == QLatin1Char('#') || ch == QLatin1Char(',')
                || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
                break;
            }
            advance();
        }
        const QString token = m_src.mid(start, m_pos - start);
        if (token.isEmpty()) {
            outError = QStringLiteral("第 %1 行无效值").arg(m_line);
            return false;
        }
        if (token == QLatin1String("true")) {
            outVal.kind = TomlValue::Kind::Bool;
            outVal.boolVal = true;
            return true;
        }
        if (token == QLatin1String("false")) {
            outVal.kind = TomlValue::Kind::Bool;
            outVal.boolVal = false;
            return true;
        }
        QString cleaned = token;
        cleaned.remove(QLatin1Char('_'));
        bool okInt = false;
        const qint64 num = cleaned.toLongLong(&okInt, 0);
        if (okInt) {
            outVal.kind = TomlValue::Kind::Int;
            outVal.intVal = num;
            return true;
        }
        bool okDouble = false;
        cleaned.toDouble(&okDouble);
        if (okDouble) {
            outVal.kind = TomlValue::Kind::Other;
            outVal.strVal = token;
            return true;
        }
        outError = QStringLiteral("第 %1 行无法解析字面量 '%2'").arg(m_line).arg(token);
        return false;
    }

    QString m_src;
    qsizetype m_pos = 0;
    int m_line = 1;
};

std::optional<qint64> tomlAsInt(const TomlValue& v)
{
    if (v.kind == TomlValue::Kind::Int) {
        return v.intVal;
    }
    if (v.kind == TomlValue::Kind::String) {
        bool ok = false;
        const qint64 parsed = v.strVal.trimmed().toLongLong(&ok);
        if (ok) {
            return parsed;
        }
    }
    return std::nullopt;
}

QString normalizeCompressAlgo(const TomlValue& v)
{
    if (v.kind == TomlValue::Kind::Int) {
        if (v.intVal == 2) return QStringLiteral("Zstd");
        if (v.intVal == 3) return QStringLiteral("Lzo");
        return QStringLiteral("None");
    }
    if (v.kind == TomlValue::Kind::String) {
        const QString s = v.strVal.trimmed();
        if (s.compare(QStringLiteral("zstd"), Qt::CaseInsensitive) == 0 || s == QLatin1String("2")) {
            return QStringLiteral("Zstd");
        }
        if (s.compare(QStringLiteral("lzo"), Qt::CaseInsensitive) == 0 || s == QLatin1String("3")) {
            return QStringLiteral("Lzo");
        }
        return QStringLiteral("None");
    }
    return QStringLiteral("None");
}

} // namespace

bool parseProfileFromToml(const QString& tomlText, NetworkProfile* outProfile, QString* outError)
{
    if (!outProfile) {
        if (outError) {
            *outError = QStringLiteral("输出参数 outProfile 为空");
        }
        return false;
    }

    QList<TomlSection> sections;
    QString parseErr;
    TomlParser parser(tomlText);
    if (!parser.parse(sections, parseErr)) {
        if (outError) {
            *outError = parseErr;
        }
        return false;
    }

    NetworkProfile p = defaultProfile();
    p.listenerUrls.clear();
    p.dhcp = false;
    p.networkingMethod = QStringLiteral("standalone");

    bool hasUnmapped = false;
    bool secureModeEnabled = false;
    bool networkSecretNonEmpty = false;
    QStringList collectedPeers;
    int vpnPortalClientCount = 0;

    for (const TomlSection& sec : sections) {
        if (sec.name.isEmpty()) {
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("instance_id") && v.kind == TomlValue::Kind::String) {
                    const QUuid u = QUuid::fromString(v.strVal.trimmed());
                    p.instanceId = u.isNull() ? v.strVal.trimmed() : u.toString(QUuid::WithoutBraces);
                } else if ((k == QLatin1String("instance_name") || k == QLatin1String("inst_name"))
                           && v.kind == TomlValue::Kind::String) {
                    p.instanceName = v.strVal;
                } else if (k == QLatin1String("hostname") && v.kind == TomlValue::Kind::String) {
                    p.hostname = v.strVal;
                } else if (k == QLatin1String("ipv4") && v.kind == TomlValue::Kind::String) {
                    const QString raw = v.strVal.trimmed();
                    const qsizetype slash = raw.indexOf(QLatin1Char('/'));
                    if (slash > 0) {
                        p.ipv4 = raw.left(slash).trimmed();
                        bool ok = false;
                        const int len = raw.mid(slash + 1).trimmed().toInt(&ok);
                        p.networkLength = ok ? std::clamp(len, 1, 32) : 24;
                    } else {
                        p.ipv4 = raw;
                        p.networkLength = 24;
                    }
                } else if (k == QLatin1String("dhcp")) {
                    if (v.kind == TomlValue::Kind::Bool) {
                        p.dhcp = v.boolVal;
                    } else if (v.kind == TomlValue::Kind::String) {
                        p.dhcp = true;
                        hasUnmapped = true;
                    } else {
                        hasUnmapped = true;
                    }
                } else if (k == QLatin1String("listeners") && v.kind == TomlValue::Kind::StringArray) {
                    p.listenerUrls = v.arrVal;
                } else if (k == QLatin1String("mapped_listeners") && v.kind == TomlValue::Kind::StringArray) {
                    p.mappedListeners = v.arrVal;
                } else if (k == QLatin1String("routes") && v.kind == TomlValue::Kind::StringArray) {
                    p.enableManualRoutes = true;
                    p.routes = v.arrVal;
                } else if (k == QLatin1String("exit_nodes") && v.kind == TomlValue::Kind::StringArray) {
                    p.exitNodes = v.arrVal;
                } else if (k == QLatin1String("socks5_proxy") && v.kind == TomlValue::Kind::String) {
                    p.enableSocks5 = true;
                    p.socks5Proxy = v.strVal;
                } else if (k == QLatin1String("credential_file") && v.kind == TomlValue::Kind::String) {
                    p.credentialFile = v.strVal;
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("network_identity")) {
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("network_name") && v.kind == TomlValue::Kind::String) {
                    p.networkName = v.strVal;
                } else if (k == QLatin1String("network_secret") && v.kind == TomlValue::Kind::String) {
                    p.networkSecret = v.strVal;
                    networkSecretNonEmpty = !v.strVal.isEmpty();
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("secure_mode")) {
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("enabled") && v.kind == TomlValue::Kind::Bool) {
                    secureModeEnabled = v.boolVal;
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("peer")) {
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("uri") && v.kind == TomlValue::Kind::String) {
                    if (!v.strVal.trimmed().isEmpty()) {
                        collectedPeers.append(v.strVal.trimmed());
                    }
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("proxy_network")) {
            QString cidr;
            QString mapped;
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("cidr") && v.kind == TomlValue::Kind::String) {
                    cidr = v.strVal.trimmed();
                } else if (k == QLatin1String("mapped_cidr") && v.kind == TomlValue::Kind::String) {
                    mapped = v.strVal.trimmed();
                } else {
                    hasUnmapped = true;
                }
            }
            if (!cidr.isEmpty()) {
                p.proxyCidrs.append(mapped.isEmpty() ? cidr : (cidr + QStringLiteral("->") + mapped));
            }
        } else if (sec.name == QLatin1String("port_forward")) {
            PortForwardEntry pf;
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("proto") && v.kind == TomlValue::Kind::String) {
                    pf.proto = v.strVal.trimmed().toLower();
                } else if (k == QLatin1String("bind_addr") && v.kind == TomlValue::Kind::String) {
                    pf.bindAddr = v.strVal.trimmed();
                } else if (k == QLatin1String("dst_addr") && v.kind == TomlValue::Kind::String) {
                    pf.dstAddr = v.strVal.trimmed();
                } else {
                    hasUnmapped = true;
                }
            }
            if (!pf.bindAddr.isEmpty() || !pf.dstAddr.isEmpty()) {
                if (pf.proto.isEmpty()) {
                    pf.proto = QStringLiteral("tcp");
                }
                p.portForwards.append(pf);
            }
        } else if (sec.name == QLatin1String("vpn_portal_config")) {
            p.enableVpnPortal = true;
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("enabled") && v.kind == TomlValue::Kind::Bool) {
                    p.enableVpnPortal = v.boolVal;
                } else if (k == QLatin1String("wireguard_listen") && v.kind == TomlValue::Kind::String) {
                    p.vpnPortalListen = v.strVal.trimmed();
                } else if (k == QLatin1String("client_cidr") && v.kind == TomlValue::Kind::String) {
                    p.vpnPortalClientNetwork = v.strVal.trimmed();
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("vpn_portal_config.clients")) {
            ++vpnPortalClientCount;
            if (vpnPortalClientCount > 1) {
                hasUnmapped = true;
            }
            for (const auto& [k, v] : sec.entries) {
                if (k == QLatin1String("virtual_ip") && v.kind == TomlValue::Kind::String) {
                    if (vpnPortalClientCount == 1) {
                        p.vpnPortalClientNetwork = v.strVal.trimmed();
                    }
                } else if (k == QLatin1String("name") && v.kind == TomlValue::Kind::String) {
                    // accepted standard client name
                } else if (k == QLatin1String("groups") && v.kind == TomlValue::Kind::StringArray) {
                    if (!v.arrVal.isEmpty()) {
                        hasUnmapped = true;
                    }
                } else {
                    hasUnmapped = true;
                }
            }
        } else if (sec.name == QLatin1String("flags")) {
            for (const auto& [k, v] : sec.entries) {
                if ((k == QLatin1String("dev_name") || k == QLatin1String("devName"))
                    && v.kind == TomlValue::Kind::String) {
                    p.devName = v.strVal;
                } else if ((k == QLatin1String("default_protocol") || k == QLatin1String("defaultProtocol"))
                           && v.kind == TomlValue::Kind::String) {
                    p.defaultProtocol = v.strVal;
                } else if ((k == QLatin1String("encryption_algorithm") || k == QLatin1String("encryptionAlgorithm"))
                           && v.kind == TomlValue::Kind::String) {
                    p.encryptionAlgorithm = v.strVal;
                } else if (k == QLatin1String("mtu")) {
                    if (const auto m = tomlAsInt(v)) {
                        p.mtu = static_cast<int>(*m);
                    } else {
                        hasUnmapped = true;
                    }
                } else if ((k == QLatin1String("relay_network_whitelist") || k == QLatin1String("relayNetworkWhitelist"))
                           && v.kind == TomlValue::Kind::String) {
                    p.relayNetworkWhitelist = v.strVal;
                } else if (k == QLatin1String("data_compress_algo") || k == QLatin1String("dataCompressAlgo")) {
                    p.dataCompressAlgo = normalizeCompressAlgo(v);
                } else if ((k == QLatin1String("enable_encryption") || k == QLatin1String("enableEncryption"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableEncryption = v.boolVal;
                } else if ((k == QLatin1String("enable_ipv6") || k == QLatin1String("enableIpv6"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableIpv6 = v.boolVal;
                } else if ((k == QLatin1String("latency_first") || k == QLatin1String("latencyFirst"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.latencyFirst = v.boolVal;
                } else if ((k == QLatin1String("enable_exit_node") || k == QLatin1String("enableExitNode"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableExitNode = v.boolVal;
                } else if ((k == QLatin1String("no_tun") || k == QLatin1String("noTun"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.noTun = v.boolVal;
                } else if ((k == QLatin1String("use_smoltcp") || k == QLatin1String("useSmoltcp"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.useSmoltcp = v.boolVal;
                } else if ((k == QLatin1String("disable_p2p") || k == QLatin1String("disableP2p"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.disableP2p = v.boolVal;
                } else if ((k == QLatin1String("p2p_only") || k == QLatin1String("p2pOnly"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.p2pOnly = v.boolVal;
                } else if ((k == QLatin1String("relay_all_peer_rpc") || k == QLatin1String("relayAllPeerRpc"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.relayAllPeerRpc = v.boolVal;
                } else if ((k == QLatin1String("disable_udp_hole_punching") || k == QLatin1String("disableUdpHolePunching"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.disableUdpHolePunching = v.boolVal;
                } else if ((k == QLatin1String("disable_tcp_hole_punching") || k == QLatin1String("disableTcpHolePunching"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.disableTcpHolePunching = v.boolVal;
                } else if ((k == QLatin1String("disable_sym_hole_punching") || k == QLatin1String("disableSymHolePunching"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.disableSymHolePunching = v.boolVal;
                } else if ((k == QLatin1String("multi_thread") || k == QLatin1String("multiThread"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.multiThread = v.boolVal;
                } else if ((k == QLatin1String("bind_device") || k == QLatin1String("bindDevice"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.bindDevice = v.boolVal;
                } else if ((k == QLatin1String("enable_kcp_proxy") || k == QLatin1String("enableKcpProxy"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableKcpProxy = v.boolVal;
                } else if ((k == QLatin1String("enable_quic_proxy") || k == QLatin1String("enableQuicProxy"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableQuicProxy = v.boolVal;
                } else if ((k == QLatin1String("accept_dns") || k == QLatin1String("acceptDns"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.acceptDns = v.boolVal;
                } else if ((k == QLatin1String("private_mode") || k == QLatin1String("privateMode"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.privateMode = v.boolVal;
                } else if ((k == QLatin1String("proxy_forward_by_system") || k == QLatin1String("proxyForwardBySystem"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.proxyForwardBySystem = v.boolVal;
                } else if ((k == QLatin1String("enable_udp_fec") || k == QLatin1String("enableUdpFec"))
                           && v.kind == TomlValue::Kind::Bool) {
                    p.enableUdpFec = v.boolVal;
                } else {
                    hasUnmapped = true;
                }
            }
        } else {
            hasUnmapped = true;
        }
    }

    if (secureModeEnabled && !networkSecretNonEmpty) {
        p.useCredentialMode = true;
    } else if (secureModeEnabled) {
        hasUnmapped = true;
    }

    if (collectedPeers.isEmpty()) {
        p.networkingMethod = QStringLiteral("standalone");
    } else if (collectedPeers.size() == 1
               && collectedPeers.first().compare(p.publicServerUrl, Qt::CaseInsensitive) == 0) {
        p.networkingMethod = QStringLiteral("public");
        p.publicServerUrl = collectedPeers.first();
    } else {
        p.networkingMethod = QStringLiteral("manual");
        p.peerUrls = collectedPeers;
    }

    if (hasUnmapped) {
        p.rawTomlMode = true;
        p.rawToml = tomlText;
    } else {
        p.rawTomlMode = false;
        p.rawToml.clear();
    }

    *outProfile = p;
    if (outError) {
        outError->clear();
    }
    return true;
}

namespace {

QString formatEventTime(const QString& isoTime)
{
    const QString trimmed = isoTime.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (!dt.isValid()) {
        return trimmed;
    }
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString jsonValueBrief(const QJsonValue& val)
{
    if (val.isString()) {
        return val.toString();
    }
    if (val.isBool()) {
        return val.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    if (val.isDouble()) {
        return QString::number(val.toDouble());
    }
    if (val.isNull() || val.isUndefined()) {
        return QStringLiteral("-");
    }
    if (val.isArray()) {
        QStringList parts;
        for (const QJsonValue& elem : val.toArray()) {
            parts.append(jsonValueBrief(elem));
        }
        return parts.join(QStringLiteral(", "));
    }
    if (val.isObject()) {
        return QString::fromUtf8(QJsonDocument(val.toObject()).toJson(QJsonDocument::Compact));
    }
    return {};
}

EventLogItem parseSingleEventItem(const QJsonValue& elem)
{
    EventLogItem item;
    QJsonObject rootObj;
    if (elem.isString()) {
        item.rawJson = elem.toString();
        const QJsonDocument doc = QJsonDocument::fromJson(item.rawJson.toUtf8());
        if (doc.isObject()) {
            rootObj = doc.object();
        } else {
            item.eventType = QStringLiteral("Unknown");
            item.title = QStringLiteral("系统事件");
            item.summary = item.rawJson;
            return item;
        }
    } else if (elem.isObject()) {
        rootObj = elem.toObject();
        item.rawJson = QString::fromUtf8(QJsonDocument(rootObj).toJson(QJsonDocument::Compact));
    } else {
        return item;
    }

    item.rawTime = readString(rootObj, QStringLiteral("time"));
    item.timeText = formatEventTime(item.rawTime);

    const QJsonValue eventVal = rootObj.value(QStringLiteral("event"));
    QJsonValue payloadVal;
    if (eventVal.isObject()) {
        const QJsonObject evObj = eventVal.toObject();
        const QStringList keys = evObj.keys();
        if (!keys.isEmpty()) {
            item.eventType = keys.first();
            payloadVal = evObj.value(item.eventType);
        }
    } else if (eventVal.isString()) {
        item.eventType = eventVal.toString();
    }
    if (item.eventType.isEmpty()) {
        item.eventType = QStringLiteral("Unknown");
    }

    const QString& t = item.eventType;
    if (t == QLatin1String("TunDeviceReady")) {
        item.title = QStringLiteral("TUN 设备就绪");
        item.summary = QStringLiteral("网卡 %1 已就绪").arg(jsonValueBrief(payloadVal));
    } else if (t == QLatin1String("TunDeviceError")) {
        item.title = QStringLiteral("TUN 设备错误");
        item.severity = QStringLiteral("error");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("PeerAdded")) {
        item.title = QStringLiteral("对端节点加入");
        item.summary = QStringLiteral("节点 ID: %1").arg(jsonValueBrief(payloadVal));
    } else if (t == QLatin1String("PeerRemoved")) {
        item.title = QStringLiteral("对端节点离开");
        item.summary = QStringLiteral("节点 ID: %1").arg(jsonValueBrief(payloadVal));
    } else if (t == QLatin1String("PeerConnAdded")) {
        item.title = QStringLiteral("对端连接建立");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("PeerConnRemoved")) {
        item.title = QStringLiteral("对端连接断开");
        item.severity = QStringLiteral("warn");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ListenerAdded")) {
        item.title = QStringLiteral("监听器已启动");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ListenerAddFailed")) {
        item.title = QStringLiteral("监听器启动失败");
        item.severity = QStringLiteral("error");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ListenerAcceptFailed")) {
        item.title = QStringLiteral("监听器接收失败");
        item.severity = QStringLiteral("warn");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ConnectionAccepted")) {
        item.title = QStringLiteral("已接受传入连接");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ConnectionError")) {
        item.title = QStringLiteral("连接异常");
        item.severity = QStringLiteral("error");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("Connecting")) {
        item.title = QStringLiteral("正在连接节点");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ConnectError")) {
        item.title = QStringLiteral("连接节点失败");
        item.severity = QStringLiteral("error");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("VpnPortalStarted")) {
        item.title = QStringLiteral("VPN 门户已启动");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("VpnPortalClientConnected")) {
        item.title = QStringLiteral("VPN 门户客户端已连接");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("VpnPortalClientDisconnected")) {
        item.title = QStringLiteral("VPN 门户客户端已断开");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("DhcpIpv4Changed") || t == QLatin1String("DhcpIpv6Changed")) {
        item.title = (t == QLatin1String("DhcpIpv4Changed"))
                         ? QStringLiteral("DHCP IPv4 地址变更")
                         : QStringLiteral("DHCP IPv6 地址变更");
        if (payloadVal.isArray() && payloadVal.toArray().size() >= 2) {
            const QJsonArray a = payloadVal.toArray();
            item.summary = QStringLiteral("%1 -> %2")
                               .arg(jsonValueBrief(a.at(0)), jsonValueBrief(a.at(1)));
        } else {
            item.summary = jsonValueBrief(payloadVal);
        }
    } else if (t == QLatin1String("DhcpIpv4Conflicted") || t == QLatin1String("DhcpIpv6Conflicted")) {
        item.title = (t == QLatin1String("DhcpIpv4Conflicted"))
                         ? QStringLiteral("DHCP IPv4 地址冲突")
                         : QStringLiteral("DHCP IPv6 地址冲突");
        item.severity = QStringLiteral("warn");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("PortForwardAdded")) {
        item.title = QStringLiteral("端口转发已添加");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("ProxyCidrsUpdated")) {
        item.title = QStringLiteral("子网代理路由已更新");
        item.summary = jsonValueBrief(payloadVal);
    } else if (t == QLatin1String("UdpBroadcastRelayStartResult")) {
        item.title = QStringLiteral("UDP 广播中继");
        if (payloadVal.isObject() && !payloadVal.toObject().value(QStringLiteral("error")).toString().isEmpty()) {
            item.severity = QStringLiteral("error");
        }
        item.summary = jsonValueBrief(payloadVal);
    } else {
        item.title = QStringLiteral("未知事件 (%1)").arg(t);
        item.summary = jsonValueBrief(payloadVal);
    }
    return item;
}

QString extractTunnelAddrUrl(const QJsonValue& v)
{
    if (v.isString()) {
        return v.toString().trimmed();
    }
    if (v.isObject()) {
        return v.toObject().value(QStringLiteral("url")).toString().trimmed();
    }
    return {};
}

QString extractTunnelProto(const QJsonObject& tunnelObj)
{
    QString type = readString(tunnelObj, QStringLiteral("tunnel_type"), QStringLiteral("tunnelType")).trimmed();
    if (type.isEmpty()) {
        return {};
    }
    QString addrUrl = extractTunnelAddrUrl(fieldValue(tunnelObj, QStringLiteral("local_addr"), QStringLiteral("localAddr")));
    if (addrUrl.isEmpty()) {
        addrUrl = extractTunnelAddrUrl(fieldValue(tunnelObj, QStringLiteral("remote_addr"), QStringLiteral("remoteAddr")));
    }
    const bool isIpv6 = addrUrl.contains(QLatin1Char('[')) && addrUrl.contains(QLatin1Char(':'));
    if (isIpv6 && !type.endsWith(QLatin1Char('6'))) {
        type.append(QLatin1Char('6'));
    }
    return type;
}

QString formatLossPercent(double lossRate)
{
    if (lossRate < 0.0 || !std::isfinite(lossRate)) {
        return QStringLiteral("-");
    }
    const double pct = std::clamp(lossRate * 100.0, 0.0, 100.0);
    const double roundedInt = std::round(pct);
    if (std::abs(pct - roundedInt) < 0.05) {
        return QStringLiteral("%1%").arg(static_cast<int>(roundedInt));
    }
    return QStringLiteral("%1%").arg(QString::number(pct, 'f', 1));
}

QString extractStunNatRaw(const QJsonObject& stunObj)
{
    const QJsonValue v = fieldValue(stunObj, QStringLiteral("udp_nat_type"), QStringLiteral("udpNatType"));
    if (v.isString()) {
        return v.toString().trimmed();
    }
    if (v.isDouble()) {
        return QString::number(v.toInt(0));
    }
    return {};
}

PeerRuntimeInfo parsePeerRoutePair(const QJsonObject& routeObj, const QJsonObject& peerObj,
                                   quint32 myPeerId)
{
    PeerRuntimeInfo p;
    p.peerId = static_cast<quint32>(
        parseJsonUInt64(fieldValue(routeObj, QStringLiteral("peer_id"), QStringLiteral("peerId"))).value_or(0));
    if (p.peerId == 0 && !peerObj.isEmpty()) {
        p.peerId = static_cast<quint32>(
            parseJsonUInt64(fieldValue(peerObj, QStringLiteral("peer_id"), QStringLiteral("peerId"))).value_or(0));
    }
    p.ipv4 = formatIpv4InetValue(fieldValue(routeObj, QStringLiteral("ipv4_addr"), QStringLiteral("ipv4Addr")));
    p.hostname = readString(routeObj, QStringLiteral("hostname"));
    p.version = readString(routeObj, QStringLiteral("version"));
    p.cost = readInt(routeObj, QStringLiteral("cost"), 0);
    p.instId = readString(routeObj, QStringLiteral("inst_id"), QStringLiteral("instId"));
    p.proxyCidrs = readStringList(routeObj, QStringLiteral("proxy_cidrs"), QStringLiteral("proxyCidrs"));
    p.isSelf = (p.cost == 0) || (myPeerId != 0 && p.peerId == myPeerId);

    const QJsonValue flagVal = fieldValue(routeObj, QStringLiteral("feature_flag"), QStringLiteral("featureFlag"));
    if (flagVal.isObject()) {
        const QJsonObject flagObj = flagVal.toObject();
        p.isPublicServer = readBool(flagObj, QStringLiteral("is_public_server"), false,
                                    QStringLiteral("isPublicServer"));
        p.avoidRelayData = readBool(flagObj, QStringLiteral("avoid_relay_data"), false,
                                    QStringLiteral("avoidRelayData"));
    }

    const QJsonValue stunVal = fieldValue(routeObj, QStringLiteral("stun_info"), QStringLiteral("stunInfo"));
    if (stunVal.isObject()) {
        const QJsonObject stunObj = stunVal.toObject();
        p.natTypeRaw = extractStunNatRaw(stunObj);
        p.natType = natTypeToChinese(p.natTypeRaw);
        if (!p.isSelf) {
            const QJsonValue pubIpVal = fieldValue(stunObj, QStringLiteral("public_ip"), QStringLiteral("publicIp"));
            if (pubIpVal.isArray()) {
                for (const QJsonValue& item : pubIpVal.toArray()) {
                    const QString ep = item.toString().trimmed();
                    if (!ep.isEmpty() && !p.remoteEndpoints.contains(ep)) {
                        p.remoteEndpoints.append(ep);
                    }
                }
            } else if (pubIpVal.isString()) {
                const QString ep = pubIpVal.toString().trimmed();
                if (!ep.isEmpty() && !p.remoteEndpoints.contains(ep)) {
                    p.remoteEndpoints.append(ep);
                }
            }
        }
    } else {
        p.natType = QStringLiteral("未知");
    }

    if (p.isSelf) {
        p.routeType = QStringLiteral("本机");
    } else if (p.cost == 1) {
        p.routeType = QStringLiteral("P2P");
    } else {
        p.routeType = QStringLiteral("中转 (%1跳)").arg(p.cost);
    }

    const QString defaultConn = formatCommonUuid(
        fieldValue(peerObj, QStringLiteral("default_conn_id"), QStringLiteral("defaultConnId")));
    const QJsonValue connsVal = peerObj.value(QStringLiteral("conns"));
    QStringList protos;
    double bestLatencyUs = std::numeric_limits<double>::infinity();
    bool hasDefaultLatency = false;
    bool hasDefaultLoss = false;
    bool hasAnyLoss = false;
    double pickedLoss = 0.0;

    if (connsVal.isArray()) {
        for (const QJsonValue& connVal : connsVal.toArray()) {
            if (!connVal.isObject()) {
                continue;
            }
            const QJsonObject connObj = connVal.toObject();
            if (readBool(connObj, QStringLiteral("is_closed"), false, QStringLiteral("isClosed"))) {
                continue;
            }
            const QString connId = readString(connObj, QStringLiteral("conn_id"), QStringLiteral("connId"));
            const bool isDefault = !defaultConn.isEmpty() && connId == defaultConn;

            const QJsonValue tunnelVal = connObj.value(QStringLiteral("tunnel"));
            if (tunnelVal.isObject()) {
                const QJsonObject tunnelObj = tunnelVal.toObject();
                const QString proto = extractTunnelProto(tunnelObj);
                if (!proto.isEmpty() && !protos.contains(proto)) {
                    protos.append(proto);
                }
                if (!p.isSelf) {
                    const QString remoteAddr = extractTunnelAddrUrl(
                        fieldValue(tunnelObj, QStringLiteral("remote_addr"), QStringLiteral("remoteAddr")));
                    if (!remoteAddr.isEmpty() && !p.remoteEndpoints.contains(remoteAddr)) {
                        p.remoteEndpoints.append(remoteAddr);
                    }
                }
            }

            const QJsonValue statsVal = connObj.value(QStringLiteral("stats"));
            if (statsVal.isObject()) {
                const QJsonObject st = statsVal.toObject();
                p.txBytes += parseJsonUInt64(fieldValue(st, QStringLiteral("tx_bytes"), QStringLiteral("txBytes"))).value_or(0);
                p.rxBytes += parseJsonUInt64(fieldValue(st, QStringLiteral("rx_bytes"), QStringLiteral("rxBytes"))).value_or(0);
                if (const auto latUs = parseJsonDouble(fieldValue(st, QStringLiteral("latency_us"), QStringLiteral("latencyUs")))) {
                    if (isDefault) {
                        bestLatencyUs = *latUs;
                        hasDefaultLatency = true;
                    } else if (!hasDefaultLatency && *latUs < bestLatencyUs) {
                        bestLatencyUs = *latUs;
                    }
                }
            }

            if (const auto loss = parseJsonDouble(fieldValue(connObj, QStringLiteral("loss_rate"), QStringLiteral("lossRate")))) {
                if (isDefault) {
                    pickedLoss = *loss;
                    hasDefaultLoss = true;
                    hasAnyLoss = true;
                } else if (!hasDefaultLoss && !hasAnyLoss) {
                    pickedLoss = *loss;
                    hasAnyLoss = true;
                }
            }
        }
    }

    p.tunnelProto = protos.join(QLatin1Char(','));
    if (std::isfinite(bestLatencyUs)) {
        p.latencyMs = bestLatencyUs / 1000.0;
        p.latencyText = QStringLiteral("%1 ms").arg(QString::number(p.latencyMs, 'f', 1));
    } else {
        p.latencyMs = -1.0;
        p.latencyText = QStringLiteral("-");
    }
    if (hasAnyLoss) {
        p.lossRate = pickedLoss;
        p.lossRateText = formatLossPercent(pickedLoss);
    } else {
        p.lossRate = -1.0;
        p.lossRateText = QStringLiteral("-");
    }
    p.txText = formatHumanBytes(p.txBytes);
    p.rxText = formatHumanBytes(p.rxBytes);
    return p;
}

} // namespace

NetworkRuntimeInfo parseRunningInfoJson(const QString& instanceName, const QString& jsonStr)
{
    NetworkRuntimeInfo info;
    info.instanceName = instanceName;

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        info.errorMsg = parseErr.error != QJsonParseError::NoError
                            ? QStringLiteral("运行态 JSON 解析失败: %1").arg(parseErr.errorString())
                            : QStringLiteral("运行态 JSON 根节点不是对象");
        return info;
    }

    const QJsonObject root = doc.object();
    info.running = readBool(root, QStringLiteral("running"), false);
    info.errorMsg = readString(root, QStringLiteral("error_msg"), QStringLiteral("errorMsg"));
    info.devName = readString(root, QStringLiteral("dev_name"), QStringLiteral("devName"));

    const QJsonValue myNodeVal = fieldValue(root, QStringLiteral("my_node_info"), QStringLiteral("myNodeInfo"));
    if (myNodeVal.isObject()) {
        const QJsonObject node = myNodeVal.toObject();
        info.myPeerId = static_cast<quint32>(
            parseJsonUInt64(fieldValue(node, QStringLiteral("peer_id"), QStringLiteral("peerId"))).value_or(0));
        info.virtualIpv4 = formatIpv4InetValue(
            fieldValue(node, QStringLiteral("virtual_ipv4"), QStringLiteral("virtualIpv4")));
        info.hostname = readString(node, QStringLiteral("hostname"));
        info.version = readString(node, QStringLiteral("version"));
        info.listeners = readStringList(node, QStringLiteral("listeners"));
        info.proxyCidrs = readStringList(node, QStringLiteral("proxy_cidrs"), QStringLiteral("proxyCidrs"));
        const QJsonValue stunVal = fieldValue(node, QStringLiteral("stun_info"), QStringLiteral("stunInfo"));
        info.natType = stunVal.isObject() ? natTypeToChinese(extractStunNatRaw(stunVal.toObject()))
                                          : QStringLiteral("未知");
    }

    QSet<QString> seenCidrs(info.proxyCidrs.begin(), info.proxyCidrs.end());
    const QJsonValue pairsVal = fieldValue(root, QStringLiteral("peer_route_pairs"), QStringLiteral("peerRoutePairs"));
    if (pairsVal.isArray() && !pairsVal.toArray().isEmpty()) {
        for (const QJsonValue& item : pairsVal.toArray()) {
            if (!item.isObject()) {
                continue;
            }
            const QJsonObject obj = item.toObject();
            const QJsonObject routeObj = obj.value(QStringLiteral("route")).toObject();
            const QJsonObject peerObj = obj.value(QStringLiteral("peer")).toObject();
            PeerRuntimeInfo peer = parsePeerRoutePair(routeObj, peerObj, info.myPeerId);
            info.totalTxBytes += peer.txBytes;
            info.totalRxBytes += peer.rxBytes;
            for (const QString& cidr : peer.proxyCidrs) {
                if (!cidr.isEmpty() && !seenCidrs.contains(cidr)) {
                    seenCidrs.insert(cidr);
                    info.proxyCidrs.append(cidr);
                }
            }
            info.peers.append(std::move(peer));
        }
    } else if (root.value(QStringLiteral("routes")).isArray()) {
        QMap<quint32, QJsonObject> peerById;
        for (const QJsonValue& pv : root.value(QStringLiteral("peers")).toArray()) {
            if (pv.isObject()) {
                const QJsonObject po = pv.toObject();
                const quint32 pid = static_cast<quint32>(
                    parseJsonUInt64(fieldValue(po, QStringLiteral("peer_id"), QStringLiteral("peerId"))).value_or(0));
                peerById.insert(pid, po);
            }
        }
        for (const QJsonValue& rv : root.value(QStringLiteral("routes")).toArray()) {
            if (!rv.isObject()) {
                continue;
            }
            const QJsonObject ro = rv.toObject();
            const quint32 pid = static_cast<quint32>(
                parseJsonUInt64(fieldValue(ro, QStringLiteral("peer_id"), QStringLiteral("peerId"))).value_or(0));
            PeerRuntimeInfo peer = parsePeerRoutePair(ro, peerById.value(pid), info.myPeerId);
            info.totalTxBytes += peer.txBytes;
            info.totalRxBytes += peer.rxBytes;
            for (const QString& cidr : peer.proxyCidrs) {
                if (!cidr.isEmpty() && !seenCidrs.contains(cidr)) {
                    seenCidrs.insert(cidr);
                    info.proxyCidrs.append(cidr);
                }
            }
            info.peers.append(std::move(peer));
        }
    }

    const QJsonValue eventsVal = root.value(QStringLiteral("events"));
    if (eventsVal.isArray()) {
        for (const QJsonValue& ev : eventsVal.toArray()) {
            info.events.append(parseSingleEventItem(ev));
        }
    }
    return info;
}

VpnPortalSummary parseVpnPortalInfoJson(const QString& jsonStr)
{
    VpnPortalSummary summary;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        summary.errorMsg = parseErr.error != QJsonParseError::NoError
                               ? QStringLiteral("VPN 门户 JSON 解析失败: %1").arg(parseErr.errorString())
                               : QStringLiteral("VPN 门户响应格式无效");
        return summary;
    }

    const QJsonObject root = doc.object();
    const QJsonValue innerVal = fieldValue(root, QStringLiteral("vpn_portal_info"), QStringLiteral("vpnPortalInfo"));
    const QJsonObject portalObj = innerVal.isObject() ? innerVal.toObject() : root;

    summary.vpnType = readString(portalObj, QStringLiteral("vpn_type"), QStringLiteral("vpnType"));
    summary.listener = readString(portalObj, QStringLiteral("listener"));
    summary.clientConfig = readString(portalObj, QStringLiteral("client_config"), QStringLiteral("clientConfig"));
    summary.connectedClients = readStringList(portalObj, QStringLiteral("connected_clients"),
                                              QStringLiteral("connectedClients"));

    const QJsonValue clientsVal = portalObj.value(QStringLiteral("clients"));
    if (clientsVal.isArray()) {
        for (const QJsonValue& cv : clientsVal.toArray()) {
            if (!cv.isObject()) {
                continue;
            }
            const QJsonObject co = cv.toObject();
            VpnPortalClientSummary c;
            c.name = readString(co, QStringLiteral("name"));
            c.virtualIp = readString(co, QStringLiteral("virtual_ip"), QStringLiteral("virtualIp"));
            c.groups = readStringList(co, QStringLiteral("groups"));
            const QJsonValue stateVal = co.value(QStringLiteral("state"));
            c.stateRaw = stateVal.isDouble() ? QString::number(stateVal.toInt(0)) : stateVal.toString();
            c.state = vpnPortalStateToChinese(c.stateRaw);
            if (const auto pid = parseJsonUInt64(fieldValue(co, QStringLiteral("peer_id"), QStringLiteral("peerId")))) {
                c.peerId = static_cast<quint32>(*pid);
                c.hasPeerId = true;
            }
            c.endpoint = readString(co, QStringLiteral("endpoint"));
            c.tunnelIp = readString(co, QStringLiteral("tunnel_ip"), QStringLiteral("tunnelIp"));
            c.clientConfig = readString(co, QStringLiteral("client_config"), QStringLiteral("clientConfig"));
            c.error = readString(co, QStringLiteral("error"));
            if (summary.clientConfig.isEmpty() && !c.clientConfig.isEmpty()) {
                summary.clientConfig = c.clientConfig;
            }
            if (!c.endpoint.isEmpty() && c.state == QStringLiteral("在线")
                && !summary.connectedClients.contains(c.endpoint)) {
                summary.connectedClients.append(c.endpoint);
            }
            summary.clients.append(std::move(c));
        }
    }

    summary.available = !summary.vpnType.isEmpty() || !summary.listener.isEmpty()
                        || !summary.clientConfig.isEmpty() || !summary.clients.isEmpty();
    return summary;
}


QString normalizeMacAddress(const QString& raw)
{
    QString hex;
    hex.reserve(12);
    for (const QChar ch : raw.trimmed()) {
        if (ch == QLatin1Char(':') || ch == QLatin1Char('-') || ch == QLatin1Char('.') || ch.isSpace()) {
            continue;
        }
        const ushort u = ch.unicode();
        const bool isHex = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
        if (!isHex) {
            return {};
        }
        hex.append(ch.toLower());
    }
    if (hex.size() != 12 || hex == QLatin1String("000000000000") || hex == QLatin1String("ffffffffffff")) {
        return {};
    }
    return QStringLiteral("%1:%2:%3:%4:%5:%6")
        .arg(hex.mid(0, 2), hex.mid(2, 2), hex.mid(4, 2), hex.mid(6, 2), hex.mid(8, 2), hex.mid(10, 2));
}

bool parseHostPortTarget(const QString& raw, QString* outHost, quint16* outPort)
{
    const QString s = raw.trimmed();
    const int colon = s.lastIndexOf(QLatin1Char(':'));
    if (colon <= 0 || colon >= s.size() - 1) {
        return false;
    }
    const QString host = s.left(colon).trimmed();
    const QString portStr = s.mid(colon + 1).trimmed();
    bool portOk = false;
    const int port = portStr.toInt(&portOk);
    if (!portOk || port <= 0 || port > 65535) {
        return false;
    }
    const QStringList octets = host.split(QLatin1Char('.'));
    if (octets.size() != 4) {
        return false;
    }
    for (const QString& oct : octets) {
        if (oct.isEmpty() || oct.size() > 3) {
            return false;
        }
        bool octOk = false;
        const int v = oct.toInt(&octOk);
        if (!octOk || v < 0 || v > 255) {
            return false;
        }
    }
    if (outHost) {
        *outHost = host;
    }
    if (outPort) {
        *outPort = static_cast<quint16>(port);
    }
    return true;
}

QStringList parseFlexibleStringList(const QString& text)
{
    static const QRegularExpression kSep(QStringLiteral("[,;\\r\\n]+"));
    const QStringList parts = text.split(kSep, Qt::SkipEmptyParts);
    QStringList out;
    QSet<QString> seen;
    for (const QString& p : parts) {
        const QString t = p.trimmed();
        if (!t.isEmpty() && !seen.contains(t)) {
            seen.insert(t);
            out.append(t);
        }
    }
    return out;
}

QVariantMap PhysicalInterfaceInfo::toVariantMap() const
{
    return {
        {QStringLiteral("ifIndex"), static_cast<qulonglong>(ifIndex)},
        {QStringLiteral("friendlyName"), friendlyName},
        {QStringLiteral("description"), description},
        {QStringLiteral("localIpv4"), localIpv4},
        {QStringLiteral("gatewayIpv4"), gatewayIpv4},
        {QStringLiteral("gatewayMac"), gatewayMac},
        {QStringLiteral("ssid"), ssid},
        {QStringLiteral("isWifi"), isWifi},
    };
}

QVariantMap AnchorProbeResult::toVariantMap() const
{
    return {
        {QStringLiteral("target"), target},
        {QStringLiteral("reachable"), reachable},
        {QStringLiteral("viaInterface"), viaInterface},
        {QStringLiteral("latencyMs"), latencyMs},
    };
}

QVariantMap NetworkEnvironmentSnapshot::toVariantMap() const
{
    QVariantList ifaceList;
    ifaceList.reserve(interfaces.size());
    for (const PhysicalInterfaceInfo& iface : interfaces) {
        ifaceList.append(iface.toVariantMap());
    }
    QVariantList probeList;
    probeList.reserve(probeResults.size());
    for (const AnchorProbeResult& pr : probeResults) {
        probeList.append(pr.toVariantMap());
    }
    return {
        {QStringLiteral("interfaces"), ifaceList},
        {QStringLiteral("probeResults"), probeList},
        {QStringLiteral("checkedAt"), checkedAt},
    };
}

QJsonObject AutoBypassSettings::toJson() const
{
    QJsonArray probes;
    for (const QString& t : probeTargets) {
        const QString s = t.trimmed();
        if (!s.isEmpty()) {
            probes.append(s);
        }
    }
    QJsonArray macs;
    for (const QString& m : trustedGatewayMacs) {
        const QString norm = normalizeMacAddress(m);
        if (!norm.isEmpty()) {
            macs.append(norm);
        }
    }
    QJsonArray ssids;
    for (const QString& s : trustedSsids) {
        const QString t = s.trimmed();
        if (!t.isEmpty()) {
            ssids.append(t);
        }
    }
    return {
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("probeAllAnchors"), probeAllAnchors},
        {QStringLiteral("probeTimeoutMs"), qBound(200, probeTimeoutMs, 3000)},
        {QStringLiteral("debounceMs"), qBound(500, debounceMs, 10000)},
        {QStringLiteral("probeTargets"), probes},
        {QStringLiteral("trustedGatewayMacs"), macs},
        {QStringLiteral("trustedSsids"), ssids},
    };
}

AutoBypassSettings AutoBypassSettings::fromJson(const QJsonObject& obj)
{
    AutoBypassSettings s;
    s.enabled = obj.value(QStringLiteral("enabled")).toBool(false);
    s.probeAllAnchors = obj.value(QStringLiteral("probeAllAnchors")).toBool(true);
    s.probeTimeoutMs = qBound(200, obj.value(QStringLiteral("probeTimeoutMs")).toInt(500), 3000);
    s.debounceMs = qBound(500, obj.value(QStringLiteral("debounceMs")).toInt(1500), 10000);
    for (const QJsonValue& v : obj.value(QStringLiteral("probeTargets")).toArray()) {
        const QString t = v.toString().trimmed();
        if (!t.isEmpty() && !s.probeTargets.contains(t)) {
            s.probeTargets.append(t);
        }
    }
    for (const QJsonValue& v : obj.value(QStringLiteral("trustedGatewayMacs")).toArray()) {
        const QString norm = normalizeMacAddress(v.toString());
        if (!norm.isEmpty() && !s.trustedGatewayMacs.contains(norm)) {
            s.trustedGatewayMacs.append(norm);
        }
    }
    for (const QJsonValue& v : obj.value(QStringLiteral("trustedSsids")).toArray()) {
        const QString t = v.toString().trimmed();
        if (!t.isEmpty() && !s.trustedSsids.contains(t)) {
            s.trustedSsids.append(t);
        }
    }
    return s;
}

QVariantMap AutoBypassSettings::toVariantMap() const
{
    return {
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("probeAllAnchors"), probeAllAnchors},
        {QStringLiteral("probeTimeoutMs"), qBound(200, probeTimeoutMs, 3000)},
        {QStringLiteral("debounceMs"), qBound(500, debounceMs, 10000)},
        {QStringLiteral("probeTargets"), probeTargets},
        {QStringLiteral("probeTargetsText"), probeTargets.join(QStringLiteral(", "))},
        {QStringLiteral("trustedGatewayMacs"), trustedGatewayMacs},
        {QStringLiteral("trustedGatewayMacsText"), trustedGatewayMacs.join(QStringLiteral(", "))},
        {QStringLiteral("trustedSsids"), trustedSsids},
        {QStringLiteral("trustedSsidsText"), trustedSsids.join(QStringLiteral(", "))},
    };
}

AutoBypassSettings AutoBypassSettings::fromVariantMap(const QVariantMap& map)
{
    AutoBypassSettings s;
    s.enabled = map.value(QStringLiteral("enabled"), false).toBool();
    s.probeAllAnchors = map.value(QStringLiteral("probeAllAnchors"), true).toBool();
    s.probeTimeoutMs = qBound(200, map.value(QStringLiteral("probeTimeoutMs"), 500).toInt(), 3000);
    s.debounceMs = qBound(500, map.value(QStringLiteral("debounceMs"), 1500).toInt(), 10000);

    QStringList rawTargets;
    if (map.contains(QStringLiteral("probeTargetsText"))) {
        rawTargets = parseFlexibleStringList(map.value(QStringLiteral("probeTargetsText")).toString());
    } else {
        rawTargets = map.value(QStringLiteral("probeTargets")).toStringList();
    }
    for (const QString& t : rawTargets) {
        const QString trimmed = t.trimmed();
        if (!trimmed.isEmpty() && !s.probeTargets.contains(trimmed)) {
            s.probeTargets.append(trimmed);
        }
    }

    QStringList rawMacs;
    if (map.contains(QStringLiteral("trustedGatewayMacsText"))) {
        rawMacs = parseFlexibleStringList(map.value(QStringLiteral("trustedGatewayMacsText")).toString());
    } else {
        rawMacs = map.value(QStringLiteral("trustedGatewayMacs")).toStringList();
    }
    for (const QString& m : rawMacs) {
        const QString norm = normalizeMacAddress(m);
        if (!norm.isEmpty() && !s.trustedGatewayMacs.contains(norm)) {
            s.trustedGatewayMacs.append(norm);
        }
    }

    QStringList rawSsids;
    if (map.contains(QStringLiteral("trustedSsidsText"))) {
        rawSsids = parseFlexibleStringList(map.value(QStringLiteral("trustedSsidsText")).toString());
    } else {
        rawSsids = map.value(QStringLiteral("trustedSsids")).toStringList();
    }
    for (const QString& name : rawSsids) {
        const QString trimmed = name.trimmed();
        if (!trimmed.isEmpty() && !s.trustedSsids.contains(trimmed)) {
            s.trustedSsids.append(trimmed);
        }
    }
    return s;
}

AutoBypassEvaluation evaluateAutoBypassDecision(
    const AutoBypassSettings& settings,
    const QString& overrideMode,
    const NetworkEnvironmentSnapshot& env)
{
    AutoBypassEvaluation ev;
    const QString ov = overrideMode.trimmed().toLower();
    if (ov == QLatin1String("force_on")) {
        ev.action = AutoBypassAction::Active;
        ev.state = QStringLiteral("forced_on");
        ev.reason = QStringLiteral("已手动临时强制开启 EasyTier（覆盖自动避让）");
        return ev;
    }
    if (ov == QLatin1String("force_off")) {
        ev.action = AutoBypassAction::Standby;
        ev.state = QStringLiteral("forced_off");
        ev.reason = QStringLiteral("已手动临时强制待机（覆盖自动避让）");
        return ev;
    }
    if (!settings.enabled) {
        ev.action = AutoBypassAction::None;
        ev.state = QStringLiteral("disabled");
        ev.reason = QStringLiteral("未启用智能内网避让");
        return ev;
    }
    if (env.interfaces.isEmpty()) {
        ev.action = AutoBypassAction::None;
        ev.state = QStringLiteral("no_network");
        ev.reason = QStringLiteral("未检测到带默认网关的物理网卡，等待网络就绪…");
        return ev;
    }

    QSet<QString> trustedMacSet;
    for (const QString& m : settings.trustedGatewayMacs) {
        const QString norm = normalizeMacAddress(m);
        if (!norm.isEmpty()) {
            trustedMacSet.insert(norm);
        }
    }
    if (!trustedMacSet.isEmpty()) {
        for (const PhysicalInterfaceInfo& iface : env.interfaces) {
            const QString gwMac = normalizeMacAddress(iface.gatewayMac);
            if (!gwMac.isEmpty() && trustedMacSet.contains(gwMac)) {
                ev.action = AutoBypassAction::Standby;
                ev.state = QStringLiteral("standby");
                ev.matchedDetail = QStringLiteral("网关 MAC %1 (%2)").arg(gwMac, iface.friendlyName);
                ev.reason = QStringLiteral("命中信任网关 MAC %1（%2），上游局域网已覆盖 EasyTier，自动待机中")
                                .arg(gwMac, iface.friendlyName);
                return ev;
            }
        }
    }

    if (!settings.trustedSsids.isEmpty()) {
        for (const PhysicalInterfaceInfo& iface : env.interfaces) {
            if (iface.ssid.trimmed().isEmpty()) {
                continue;
            }
            for (const QString& trusted : settings.trustedSsids) {
                if (iface.ssid.compare(trusted.trimmed(), Qt::CaseInsensitive) == 0) {
                    ev.action = AutoBypassAction::Standby;
                    ev.state = QStringLiteral("standby");
                    ev.matchedDetail = QStringLiteral("Wi-Fi %1").arg(iface.ssid);
                    ev.reason = QStringLiteral("已连接信任 Wi-Fi「%1」，自动待机中").arg(iface.ssid);
                    return ev;
                }
            }
        }
    }

    QStringList validTargets;
    for (const QString& t : settings.probeTargets) {
        QString h;
        quint16 p = 0;
        if (parseHostPortTarget(t, &h, &p)) {
            validTargets.append(QStringLiteral("%1:%2").arg(h).arg(p));
        }
    }

    if (!validTargets.isEmpty()) {
        QStringList hitTargets;
        QStringList missTargets;
        for (const QString& target : validTargets) {
            bool hit = false;
            for (const AnchorProbeResult& pr : env.probeResults) {
                if (pr.target == target && pr.reachable) {
                    hit = true;
                    break;
                }
            }
            if (hit) {
                hitTargets.append(target);
            } else {
                missTargets.append(target);
            }
        }

        const bool upstreamCovered = settings.probeAllAnchors
            ? (hitTargets.size() == validTargets.size())
            : (!hitTargets.isEmpty());

        if (upstreamCovered) {
            ev.action = AutoBypassAction::Standby;
            ev.state = QStringLiteral("standby");
            ev.matchedDetail = hitTargets.join(QStringLiteral(", "));
            ev.reason = QStringLiteral("物理网卡直连命中内网锚点（%1），上游网关已打通 EasyTier，自动待机中")
                            .arg(ev.matchedDetail);
            return ev;
        }

        ev.action = AutoBypassAction::Active;
        ev.state = QStringLiteral("active");
        if (hitTargets.isEmpty()) {
            ev.reason = QStringLiteral("当前处于外部网络（物理网卡无法直连内网锚点），已自动开启 EasyTier");
        } else {
            ev.reason = QStringLiteral("仅部分内网锚点可达（未达：%1），已自动开启 EasyTier 补全全网路由")
                            .arg(missTargets.join(QStringLiteral(", ")));
        }
        return ev;
    }

    ev.action = AutoBypassAction::Active;
    ev.state = QStringLiteral("active");
    ev.reason = QStringLiteral("当前未命中信任网关或 Wi-Fi，已自动开启 EasyTier");
    return ev;
}

} // namespace et
