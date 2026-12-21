#include "mihomo/LanDetector.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wlanapi.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <limits>
#include <mutex>
#include <vector>

namespace mh {
namespace {

struct WsaInitGuard {
    WsaInitGuard()
    {
        WSADATA wsa{};
        ::WSAStartup(MAKEWORD(2, 2), &wsa);
    }
    ~WsaInitGuard()
    {
        ::WSACleanup();
    }
};

void ensureWinsockInitialized()
{
    static WsaInitGuard guard;
    Q_UNUSED(guard);
}

QString ipv4ToString(const IN_ADDR& addr)
{
    char buf[INET_ADDRSTRLEN]{};
    if (!::inet_ntop(AF_INET, const_cast<IN_ADDR*>(&addr), buf, sizeof(buf))) {
        return {};
    }
    return QString::fromLatin1(buf);
}

bool isUsableLocalIpv4(const IN_ADDR& addr)
{
    const quint32 ip = ::ntohl(addr.S_un.S_addr);
    const quint8 b0 = static_cast<quint8>((ip >> 24) & 0xFFu);
    const quint8 b1 = static_cast<quint8>((ip >> 16) & 0xFFu);
    if (ip == 0 || b0 == 127 || (b0 == 169 && b1 == 254)) {
        return false;
    }
    return true;
}

QString formatMacBytes(const BYTE* bytes, ULONG len)
{
    if (!bytes || len != 6) {
        return {};
    }
    bool allZero = true;
    bool allFF = true;
    for (ULONG i = 0; i < 6; ++i) {
        if (bytes[i] != 0x00) {
            allZero = false;
        }
        if (bytes[i] != 0xFF) {
            allFF = false;
        }
    }
    if (allZero || allFF) {
        return {};
    }
    return QStringLiteral("%1:%2:%3:%4:%5:%6")
        .arg(bytes[0], 2, 16, QLatin1Char('0'))
        .arg(bytes[1], 2, 16, QLatin1Char('0'))
        .arg(bytes[2], 2, 16, QLatin1Char('0'))
        .arg(bytes[3], 2, 16, QLatin1Char('0'))
        .arg(bytes[4], 2, 16, QLatin1Char('0'))
        .arg(bytes[5], 2, 16, QLatin1Char('0'))
        .toLower();
}

QString normalizeMac(const QString& raw)
{
    QString hex;
    hex.reserve(12);
    for (const QChar ch : raw.trimmed()) {
        if (ch.isDigit() || (ch >= QLatin1Char('a') && ch <= QLatin1Char('f'))
            || (ch >= QLatin1Char('A') && ch <= QLatin1Char('F'))) {
            hex.append(ch.toLower());
        }
    }
    if (hex.size() != 12) {
        return {};
    }
    return QStringLiteral("%1:%2:%3:%4:%5:%6")
        .arg(hex.mid(0, 2), hex.mid(2, 2), hex.mid(4, 2),
             hex.mid(6, 2), hex.mid(8, 2), hex.mid(10, 2));
}

enum class WifiSsidQueryMode {
    Disabled,
    UseCacheOrQueryOnChange,
    ForceRefresh,
};

bool hasConfiguredSsidRule(const AdaptiveSettings& settings)
{
    for (const QString& s : settings.trustedSsids) {
        if (!s.trimmed().isEmpty()) {
            return true;
        }
    }
    for (const SideRouterAnchor& a : settings.sideRouters) {
        if (a.enabled && !a.ssid.trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

QHash<QString, QString> loadWifiSsidsByGuid()
{
    QHash<QString, QString> result;
    HMODULE wlanMod = ::LoadLibraryW(L"wlanapi.dll");
    if (!wlanMod) {
        return result;
    }
    using WlanOpenHandleFn = DWORD(WINAPI*)(DWORD, PVOID, PDWORD, PHANDLE);
    using WlanCloseHandleFn = DWORD(WINAPI*)(HANDLE, PVOID);
    using WlanEnumInterfacesFn = DWORD(WINAPI*)(HANDLE, PVOID, PWLAN_INTERFACE_INFO_LIST*);
    using WlanQueryInterfaceFn = DWORD(WINAPI*)(HANDLE, const GUID*, WLAN_INTF_OPCODE, PVOID, PDWORD, PVOID*, PWLAN_OPCODE_VALUE_TYPE);
    using WlanFreeMemoryFn = VOID(WINAPI*)(PVOID);

    const auto openFn = reinterpret_cast<WlanOpenHandleFn>(::GetProcAddress(wlanMod, "WlanOpenHandle"));
    const auto closeFn = reinterpret_cast<WlanCloseHandleFn>(::GetProcAddress(wlanMod, "WlanCloseHandle"));
    const auto enumFn = reinterpret_cast<WlanEnumInterfacesFn>(::GetProcAddress(wlanMod, "WlanEnumInterfaces"));
    const auto queryFn = reinterpret_cast<WlanQueryInterfaceFn>(::GetProcAddress(wlanMod, "WlanQueryInterface"));
    const auto freeFn = reinterpret_cast<WlanFreeMemoryFn>(::GetProcAddress(wlanMod, "WlanFreeMemory"));

    if (!openFn || !closeFn || !enumFn || !queryFn || !freeFn) {
        ::FreeLibrary(wlanMod);
        return result;
    }

    DWORD negotiated = 0;
    HANDLE client = nullptr;
    if (openFn(2, nullptr, &negotiated, &client) != ERROR_SUCCESS || !client) {
        ::FreeLibrary(wlanMod);
        return result;
    }

    PWLAN_INTERFACE_INFO_LIST ifList = nullptr;
    if (enumFn(client, nullptr, &ifList) == ERROR_SUCCESS && ifList) {
        for (DWORD i = 0; i < ifList->dwNumberOfItems; ++i) {
            const WLAN_INTERFACE_INFO& info = ifList->InterfaceInfo[i];
            if (info.isState != wlan_interface_state_connected) {
                continue;
            }
            DWORD dataSize = 0;
            PWLAN_CONNECTION_ATTRIBUTES connAttr = nullptr;
            WLAN_OPCODE_VALUE_TYPE opcodeType = wlan_opcode_value_type_invalid;
            if (queryFn(client, &info.InterfaceGuid, wlan_intf_opcode_current_connection,
                        nullptr, &dataSize, reinterpret_cast<PVOID*>(&connAttr), &opcodeType) == ERROR_SUCCESS
                && connAttr) {
                const DOT11_SSID& dotSsid = connAttr->wlanAssociationAttributes.dot11Ssid;
                if (dotSsid.uSSIDLength > 0 && dotSsid.uSSIDLength <= DOT11_SSID_MAX_LENGTH) {
                    const QString ssid = QString::fromUtf8(
                        reinterpret_cast<const char*>(dotSsid.ucSSID),
                        static_cast<int>(dotSsid.uSSIDLength));
                    const GUID& g = info.InterfaceGuid;
                    const QString guidStr = QStringLiteral("{%1-%2-%3-%4%5-%6%7%8%9%10%11}")
                        .arg(g.Data1, 8, 16, QLatin1Char('0'))
                        .arg(g.Data2, 4, 16, QLatin1Char('0'))
                        .arg(g.Data3, 4, 16, QLatin1Char('0'))
                        .arg(g.Data4[0], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[1], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[2], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[3], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[4], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[5], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[6], 2, 16, QLatin1Char('0'))
                        .arg(g.Data4[7], 2, 16, QLatin1Char('0'))
                        .toLower();
                    result.insert(guidStr, ssid);
                }
                freeFn(connAttr);
            }
        }
        freeFn(ifList);
    }

    closeFn(client, nullptr);
    ::FreeLibrary(wlanMod);
    return result;
}

QHash<QString, QString> loadArpTable()
{
    QHash<QString, QString> map;
    PMIB_IPNET_TABLE2 table = nullptr;
    if (::GetIpNetTable2(AF_INET, &table) != NO_ERROR || !table) {
        return map;
    }
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IPNET_ROW2& row = table->Table[i];
        if (row.State == NlnsUnreachable || row.State == NlnsIncomplete) {
            continue;
        }
        const QString ip = ipv4ToString(row.Address.Ipv4.sin_addr);
        const QString mac = formatMacBytes(row.PhysicalAddress, row.PhysicalAddressLength);
        if (!ip.isEmpty() && !mac.isEmpty()) {
            map.insert(QStringLiteral("%1|%2").arg(row.InterfaceIndex).arg(ip), mac);
        }
    }
    ::FreeMibTable(table);
    return map;
}

QHash<quint32, quint32> loadDefaultRouteMetricsByIfIndex()
{
    QHash<quint32, quint32> minMetricByIf;
    PMIB_IPFORWARD_TABLE2 fwdTable = nullptr;
    if (::GetIpForwardTable2(AF_INET, &fwdTable) != NO_ERROR || !fwdTable) {
        return minMetricByIf;
    }
    for (ULONG i = 0; i < fwdTable->NumEntries; ++i) {
        const MIB_IPFORWARD_ROW2& row = fwdTable->Table[i];
        if (row.DestinationPrefix.PrefixLength != 0) {
            continue;
        }
        if (row.DestinationPrefix.Prefix.Ipv4.sin_addr.S_un.S_addr != 0) {
            continue;
        }
        const quint32 ifIdx = static_cast<quint32>(row.InterfaceIndex);
        const quint32 routeMetric = static_cast<quint32>(row.Metric);
        const auto it = minMetricByIf.constFind(ifIdx);
        if (it == minMetricByIf.constEnd() || routeMetric < it.value()) {
            minMetricByIf.insert(ifIdx, routeMetric);
        }
    }
    ::FreeMibTable(fwdTable);
    return minMetricByIf;
}

QString resolveGatewayMac(quint32 ifIndex, const QString& localIp, const QString& gwIp,
                          const QHash<QString, QString>& arpTable)
{
    const QString key = QStringLiteral("%1|%2").arg(ifIndex).arg(gwIp);
    const auto it = arpTable.constFind(key);
    if (it != arpTable.constEnd()) {
        return it.value();
    }
    IN_ADDR dstAddr{};
    IN_ADDR srcAddr{};
    if (::inet_pton(AF_INET, gwIp.toLatin1().constData(), &dstAddr) != 1) {
        return {};
    }
    if (::inet_pton(AF_INET, localIp.toLatin1().constData(), &srcAddr) != 1) {
        srcAddr.S_un.S_addr = 0;
    }
    BYTE macBuf[8]{};
    ULONG macLen = 6;
    if (::SendARP(dstAddr.S_un.S_addr, srcAddr.S_un.S_addr, macBuf, &macLen) == NO_ERROR) {
        return formatMacBytes(macBuf, macLen);
    }
    return {};
}

QList<PhysicalInterfaceInfo> enumeratePhysicalInterfaces(WifiSsidQueryMode ssidMode)
{
    QList<PhysicalInterfaceInfo> out;
    ULONG bufLen = 32 * 1024;
    std::vector<BYTE> buffer(bufLen);
    ULONG rc = ::GetAdaptersAddresses(
        AF_INET,
        GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
        nullptr,
        reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()),
        &bufLen);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufLen);
        rc = ::GetAdaptersAddresses(
            AF_INET,
            GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
            nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()),
            &bufLen);
    }
    if (rc != ERROR_SUCCESS) {
        return out;
    }

    const QHash<QString, QString> arpTable = loadArpTable();
    const QHash<quint32, quint32> defaultRouteMetrics = loadDefaultRouteMetricsByIfIndex();

    struct PendingWifiLookup {
        qsizetype outIdx = -1;
        QString cacheKey;
        QString guidKey;
    };
    std::vector<PendingWifiLookup> wifiLookups;

    qsizetype bestDefaultIdx = -1;
    quint32 bestDefaultMetric = std::numeric_limits<quint32>::max();
    bool foundExplicitDefaultRoute = false;

    for (PIP_ADAPTER_ADDRESSES aa = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()); aa; aa = aa->Next) {
        if (aa->OperStatus != IfOperStatusUp) {
            continue;
        }
        if (aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK || aa->IfType == IF_TYPE_TUNNEL) {
            continue;
        }
        const QString friendly = aa->FriendlyName ? QString::fromWCharArray(aa->FriendlyName) : QString();
        const QString desc = aa->Description ? QString::fromWCharArray(aa->Description) : QString();
        if (isVirtualOrTunnelAdapterName(friendly, desc)) {
            continue;
        }

        QString gwIp;
        for (PIP_ADAPTER_GATEWAY_ADDRESS_LH gw = aa->FirstGatewayAddress; gw; gw = gw->Next) {
            if (gw->Address.lpSockaddr && gw->Address.lpSockaddr->sa_family == AF_INET) {
                const auto* sin = reinterpret_cast<const sockaddr_in*>(gw->Address.lpSockaddr);
                if (sin->sin_addr.S_un.S_addr != 0) {
                    gwIp = ipv4ToString(sin->sin_addr);
                    break;
                }
            }
        }
        if (gwIp.isEmpty()) {
            continue;
        }

        QString localIp;
        int prefixLength = 24;
        for (PIP_ADAPTER_UNICAST_ADDRESS ua = aa->FirstUnicastAddress; ua; ua = ua->Next) {
            if (ua->Address.lpSockaddr && ua->Address.lpSockaddr->sa_family == AF_INET) {
                const auto* sin = reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr);
                if (isUsableLocalIpv4(sin->sin_addr)) {
                    localIp = ipv4ToString(sin->sin_addr);
                    if (ua->OnLinkPrefixLength > 0 && ua->OnLinkPrefixLength <= 32) {
                        prefixLength = static_cast<int>(ua->OnLinkPrefixLength);
                    }
                    break;
                }
            }
        }
        if (localIp.isEmpty()) {
            continue;
        }

        PhysicalInterfaceInfo info;
        info.ifIndex = static_cast<quint32>(aa->IfIndex);
        info.friendlyName = friendly;
        info.description = desc;
        info.localIpv4 = localIp;
        info.prefixLength = prefixLength;
        info.gatewayIpv4 = gwIp;
        info.gatewayMac = resolveGatewayMac(info.ifIndex, localIp, gwIp, arpTable);
        info.isWifi = (aa->IfType == IF_TYPE_IEEE80211);
        info.isWwan = (aa->IfType == 243 /* IF_TYPE_WWANPP */ || aa->IfType == 244 /* IF_TYPE_WWANPP2 */);

        const auto routeIt = defaultRouteMetrics.constFind(info.ifIndex);
        const bool hasDefaultRoute = (routeIt != defaultRouteMetrics.constEnd());
        const quint32 ifaceMetric = static_cast<quint32>(aa->Ipv4Metric);
        if (hasDefaultRoute) {
            const quint64 sum = static_cast<quint64>(routeIt.value()) + static_cast<quint64>(ifaceMetric);
            info.metric = (sum > std::numeric_limits<quint32>::max())
                ? std::numeric_limits<quint32>::max()
                : static_cast<quint32>(sum);
        } else {
            info.metric = ifaceMetric;
        }

        const qsizetype currentIdx = out.size();
        if (info.isWifi && aa->AdapterName) {
            const QString guidKey = QString::fromLatin1(aa->AdapterName).toLower();
            const QString cacheKey = QStringLiteral("%1|%2|%3|%4")
                .arg(guidKey, info.localIpv4, info.gatewayIpv4, info.gatewayMac);
            wifiLookups.push_back({currentIdx, cacheKey, guidKey});
        }
        out.append(std::move(info));

        if (hasDefaultRoute) {
            if (!foundExplicitDefaultRoute || out[currentIdx].metric < bestDefaultMetric) {
                foundExplicitDefaultRoute = true;
                bestDefaultMetric = out[currentIdx].metric;
                bestDefaultIdx = currentIdx;
            }
        } else if (!foundExplicitDefaultRoute && out[currentIdx].metric < bestDefaultMetric) {
            bestDefaultMetric = out[currentIdx].metric;
            bestDefaultIdx = currentIdx;
        }
    }

    if (bestDefaultIdx >= 0 && bestDefaultIdx < out.size()) {
        out[bestDefaultIdx].isDefaultRoute = true;
    }

    if (!wifiLookups.empty() && ssidMode != WifiSsidQueryMode::Disabled) {
        static std::mutex s_ssidCacheMutex;
        static QHash<QString, QString> s_ssidCache;

        bool needWlanApi = (ssidMode == WifiSsidQueryMode::ForceRefresh);
        if (!needWlanApi) {
            std::lock_guard<std::mutex> lock(s_ssidCacheMutex);
            for (const PendingWifiLookup& w : wifiLookups) {
                const auto it = s_ssidCache.constFind(w.cacheKey);
                if (it == s_ssidCache.constEnd()) {
                    needWlanApi = true;
                    break;
                }
                out[w.outIdx].ssid = it.value();
            }
        }

        if (needWlanApi) {
            const QHash<QString, QString> liveSsids = loadWifiSsidsByGuid();
            std::lock_guard<std::mutex> lock(s_ssidCacheMutex);
            if (s_ssidCache.size() > 64) {
                s_ssidCache.clear();
            }
            for (const PendingWifiLookup& w : wifiLookups) {
                const QString ssid = liveSsids.value(w.guidKey);
                out[w.outIdx].ssid = ssid;
                s_ssidCache.insert(w.cacheKey, ssid);
            }
        }
    }

    std::stable_sort(out.begin(), out.end(), [](const PhysicalInterfaceInfo& a, const PhysicalInterfaceInfo& b) {
        if (a.isDefaultRoute != b.isDefaultRoute) {
            return a.isDefaultRoute;
        }
        return a.metric < b.metric;
    });

    return out;
}

const PhysicalInterfaceInfo* findDefaultPhysicalInterface(const QList<PhysicalInterfaceInfo>& interfaces)
{
    for (const PhysicalInterfaceInfo& iface : interfaces) {
        if (iface.isDefaultRoute) {
            return &iface;
        }
    }
    return interfaces.isEmpty() ? nullptr : &interfaces.first();
}

struct PendingSideRouterProbe {
    SOCKET sock = INVALID_SOCKET;
    qsizetype resultIndex = -1;
    bool isApiPort = false;
    bool sameSubnet = false;
    bool isDefaultGateway = false;
    QString ifaceName;
    bool done = false;
    bool connected = false;
    int latencyMs = -1;
};

QList<SideRouterProbeResult> probeSideRoutersViaPhysicalInterfaces(
    const QList<PhysicalInterfaceInfo>& interfaces,
    const QList<SideRouterAnchor>& sideRouters,
    int timeoutMs)
{
    ensureWinsockInitialized();

    QList<SideRouterProbeResult> results;
    QList<PhysicalInterfaceInfo> activeInterfaces;
    if (const PhysicalInterfaceInfo* defIface = findDefaultPhysicalInterface(interfaces);
        defIface && defIface->isDefaultRoute) {
        activeInterfaces.append(*defIface);
    } else {
        activeInterfaces = interfaces;
    }

    struct ParsedAnchor {
        SideRouterAnchor anchor;
        IN_ADDR addr{};
    };
    QList<ParsedAnchor> validAnchors;

    for (const SideRouterAnchor& a : sideRouters) {
        if (!a.enabled) {
            continue;
        }
        const QString host = a.host.trimmed();
        if (host.isEmpty()) {
            continue;
        }
        IN_ADDR addr{};
        if (::inet_pton(AF_INET, host.toLatin1().constData(), &addr) != 1) {
            continue;
        }
        SideRouterProbeResult r;
        r.anchorName = a.name.isEmpty() ? host : a.name;
        r.host = host;
        r.proxyPort = (a.proxyPort >= 1 && a.proxyPort <= 65535) ? a.proxyPort : 7890;
        r.apiPort = (a.apiPort >= 1 && a.apiPort <= 65535) ? a.apiPort : 9090;
        for (const PhysicalInterfaceInfo& iface : activeInterfaces) {
            if (isIpInSameSubnet(iface.localIpv4, iface.prefixLength, host)) {
                r.sameSubnet = true;
            }
            if (iface.isDefaultRoute && iface.gatewayIpv4.compare(host, Qt::CaseInsensitive) == 0) {
                r.isDefaultGateway = true;
            }
        }
        results.append(r);
        validAnchors.append({a, addr});
    }

    if (validAnchors.isEmpty() || activeInterfaces.isEmpty()) {
        return results;
    }

    const int effectiveTimeout = std::clamp(timeoutMs, 150, 3000);
    std::vector<PendingSideRouterProbe> probes;
    probes.reserve(static_cast<size_t>(validAnchors.size() * activeInterfaces.size() * 2));

    QElapsedTimer timer;
    timer.start();

    auto launchProbe = [&](qsizetype resIdx, const IN_ADDR& dstAddr, int port, bool isApiPort,
                           const PhysicalInterfaceInfo& iface, bool sameSubnet, bool isDefaultGw) {
        if (port <= 0 || port > 65535 || probes.size() >= 60) {
            return;
        }
        SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            return;
        }
        u_long nonBlocking = 1;
        if (::ioctlsocket(s, FIONBIO, &nonBlocking) != 0) {
            ::closesocket(s);
            return;
        }
        const DWORD netIfIndex = ::htonl(iface.ifIndex);
        if (::setsockopt(s, IPPROTO_IP, IP_UNICAST_IF,
                         reinterpret_cast<const char*>(&netIfIndex), sizeof(netIfIndex)) != 0) {
            ::closesocket(s);
            return;
        }
        sockaddr_in localSin{};
        localSin.sin_family = AF_INET;
        localSin.sin_port = 0;
        if (::inet_pton(AF_INET, iface.localIpv4.toLatin1().constData(), &localSin.sin_addr) != 1
            || ::bind(s, reinterpret_cast<const sockaddr*>(&localSin), sizeof(localSin)) != 0) {
            ::closesocket(s);
            return;
        }

        sockaddr_in dstSin{};
        dstSin.sin_family = AF_INET;
        dstSin.sin_addr = dstAddr;
        dstSin.sin_port = ::htons(static_cast<u_short>(port));

        PendingSideRouterProbe p;
        p.sock = s;
        p.resultIndex = resIdx;
        p.isApiPort = isApiPort;
        p.sameSubnet = sameSubnet;
        p.isDefaultGateway = isDefaultGw;
        p.ifaceName = iface.friendlyName;

        const int rc = ::connect(s, reinterpret_cast<const sockaddr*>(&dstSin), sizeof(dstSin));
        if (rc == 0) {
            p.done = true;
            p.connected = true;
            p.latencyMs = static_cast<int>(timer.elapsed());
            ::closesocket(s);
            p.sock = INVALID_SOCKET;
        } else {
            const int werr = ::WSAGetLastError();
            if (werr != WSAEWOULDBLOCK && werr != WSAEINPROGRESS) {
                p.done = true;
                p.connected = false;
                ::closesocket(s);
                p.sock = INVALID_SOCKET;
            }
        }
        probes.push_back(std::move(p));
    };

    for (qsizetype i = 0; i < validAnchors.size(); ++i) {
        const ParsedAnchor& pa = validAnchors.at(i);
        const SideRouterProbeResult& r = results.at(i);
        for (const PhysicalInterfaceInfo& iface : activeInterfaces) {
            const bool sameSub = isIpInSameSubnet(iface.localIpv4, iface.prefixLength, r.host);
            const bool isDefGw = (iface.isDefaultRoute && iface.gatewayIpv4.compare(r.host, Qt::CaseInsensitive) == 0);
            launchProbe(i, pa.addr, r.proxyPort, false, iface, sameSub, isDefGw);
            if (r.apiPort != r.proxyPort) {
                launchProbe(i, pa.addr, r.apiPort, true, iface, sameSub, isDefGw);
            }
        }
    }

    while (timer.elapsed() < effectiveTimeout) {
        fd_set writeFds;
        fd_set exceptFds;
        FD_ZERO(&writeFds);
        FD_ZERO(&exceptFds);
        int pendingCount = 0;
        for (const PendingSideRouterProbe& p : probes) {
            if (!p.done && p.sock != INVALID_SOCKET) {
                FD_SET(p.sock, &writeFds);
                FD_SET(p.sock, &exceptFds);
                ++pendingCount;
            }
        }
        if (pendingCount == 0) {
            break;
        }
        const qint64 remainingMs = std::max<qint64>(1, effectiveTimeout - timer.elapsed());
        timeval tv{};
        tv.tv_sec = static_cast<long>(remainingMs / 1000);
        tv.tv_usec = static_cast<long>((remainingMs % 1000) * 1000);

        const int ready = ::select(0, nullptr, &writeFds, &exceptFds, &tv);
        if (ready <= 0) {
            break;
        }
        const int nowMs = static_cast<int>(timer.elapsed());
        for (PendingSideRouterProbe& p : probes) {
            if (p.done || p.sock == INVALID_SOCKET) {
                continue;
            }
            if (FD_ISSET(p.sock, &writeFds)) {
                int soErr = 0;
                int soLen = sizeof(soErr);
                const bool ok = (::getsockopt(p.sock, SOL_SOCKET, SO_ERROR,
                                              reinterpret_cast<char*>(&soErr), &soLen) == 0 && soErr == 0);
                p.done = true;
                p.connected = ok;
                p.latencyMs = ok ? nowMs : -1;
                ::closesocket(p.sock);
                p.sock = INVALID_SOCKET;
            } else if (FD_ISSET(p.sock, &exceptFds)) {
                p.done = true;
                p.connected = false;
                ::closesocket(p.sock);
                p.sock = INVALID_SOCKET;
            }
        }
    }

    // Track best reachable physical interface quality per anchor so multi-NIC setups
    // strictly prefer default-gateway > same-subnet > remote routed hits.
    std::vector<int> bestQuality(static_cast<size_t>(results.size()), -1);

    for (PendingSideRouterProbe& p : probes) {
        if (p.sock != INVALID_SOCKET) {
            ::closesocket(p.sock);
            p.sock = INVALID_SOCKET;
        }
        if (!p.connected || p.resultIndex < 0 || p.resultIndex >= results.size()) {
            continue;
        }
        SideRouterProbeResult& res = results[p.resultIndex];
        const int quality = (p.isDefaultGateway ? 4 : 0) + (p.sameSubnet ? 2 : 0) + (p.isApiPort ? 0 : 1);
        const size_t idx = static_cast<size_t>(p.resultIndex);

        if (p.isApiPort) {
            res.apiReachable = true;
        } else {
            res.proxyReachable = true;
            if (res.apiPort == res.proxyPort) {
                res.apiReachable = true;
            }
        }

        if (quality > bestQuality[idx]
            || (quality == bestQuality[idx] && p.latencyMs >= 0
                && (res.latencyMs < 0 || p.latencyMs < res.latencyMs))) {
            bestQuality[idx] = quality;
            res.sameSubnet = p.sameSubnet;
            res.isDefaultGateway = p.isDefaultGateway;
            res.viaInterface = p.ifaceName;
            res.latencyMs = p.latencyMs;
        }
    }

    return results;
}

bool isIgnoredLuidForWatcher(const NET_LUID& luid)
{
    if (luid.Value == 0) {
        return false;
    }
    WCHAR aliasBuf[NDIS_IF_MAX_STRING_SIZE + 1]{};
    QString alias;
    if (::ConvertInterfaceLuidToAlias(&luid, aliasBuf, NDIS_IF_MAX_STRING_SIZE + 1) == NO_ERROR) {
        alias = QString::fromWCharArray(aliasBuf);
    }
    MIB_IF_ROW2 row{};
    row.InterfaceLuid = luid;
    QString desc;
    if (::GetIfEntry2(&row) == NO_ERROR) {
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.Type == IF_TYPE_TUNNEL) {
            return true;
        }
        desc = QString::fromWCharArray(row.Description);
    }
    return isVirtualOrTunnelAdapterName(alias, desc);
}

bool isAnchorEnabledInSettings(const AdaptiveSettings& settings, const SideRouterProbeResult& probe)
{
    for (const SideRouterAnchor& a : settings.sideRouters) {
        if (a.host.trimmed().compare(probe.host.trimmed(), Qt::CaseInsensitive) == 0
            || (!a.name.isEmpty() && a.name.compare(probe.anchorName, Qt::CaseInsensitive) == 0)) {
            return a.enabled;
        }
    }
    return true;
}

} // namespace

bool isVirtualOrTunnelAdapterName(const QString& friendlyName, const QString& description)
{
    const QString f = friendlyName.trimmed().toLower();
    const QString d = description.trimmed().toLower();
    if (f.startsWith(QLatin1String("et_")) || f.startsWith(QLatin1String("et-"))) {
        return true;
    }
    if (f.size() >= 3 && f.startsWith(QLatin1String("et")) && f.at(2).isDigit()) {
        return true;
    }

    static const QStringList kVirtualTokens = {
        QStringLiteral("wintun"),
        QStringLiteral("easytier"),
        QStringLiteral("mihomo"),
        QStringLiteral("meta"),
        QStringLiteral("clash"),
        QStringLiteral("flclash"),
        QStringLiteral("bettbox"),
        QStringLiteral("sing-box"),
        QStringLiteral("wireguard"),
        QStringLiteral("tailscale"),
        QStringLiteral("zerotier"),
        QStringLiteral("openvpn"),
        QStringLiteral("tap-windows"),
        QStringLiteral("hyper-v"),
        QStringLiteral("vmware"),
        QStringLiteral("virtualbox"),
        QStringLiteral("vbox"),
        QStringLiteral("wsl"),
        QStringLiteral("vethernet"),
        QStringLiteral("bluetooth"),
        QStringLiteral("npcap"),
        QStringLiteral("loopback"),
        QStringLiteral("tunnel"),
        QStringLiteral("utun"),
    };
    for (const QString& tok : kVirtualTokens) {
        if (f.contains(tok) || d.contains(tok)) {
            return true;
        }
    }

    static const QRegularExpression kTapTunWord(QStringLiteral("(?:^|[^a-z])(tap|tun)[0-9]*(?:$|[^a-z])"));
    if (kTapTunWord.match(f).hasMatch() || kTapTunWord.match(d).hasMatch()) {
        return true;
    }
    return false;
}

bool isIpInSameSubnet(const QString& localIpv4, int prefixLength, const QString& targetIpv4)
{
    if (prefixLength <= 0 || prefixLength > 32) {
        return false;
    }
    IN_ADDR localAddr{};
    IN_ADDR targetAddr{};
    if (::inet_pton(AF_INET, localIpv4.trimmed().toLatin1().constData(), &localAddr) != 1) {
        return false;
    }
    if (::inet_pton(AF_INET, targetIpv4.trimmed().toLatin1().constData(), &targetAddr) != 1) {
        return false;
    }
    const quint32 localHost = ::ntohl(localAddr.S_un.S_addr);
    const quint32 targetHost = ::ntohl(targetAddr.S_un.S_addr);
    const quint32 mask = (prefixLength == 32)
        ? 0xFFFFFFFFu
        : (0xFFFFFFFFu << static_cast<unsigned>(32 - prefixLength));
    return (localHost & mask) == (targetHost & mask);
}

NetworkEnvironmentSnapshot captureNetworkEnvironment(
    const AdaptiveSettings& settings,
    bool forceRunProbes,
    bool includeWifiSsid)
{
    NetworkEnvironmentSnapshot snap;
    snap.checkedAt = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));

    const bool hasSsidRule = hasConfiguredSsidRule(settings);
    WifiSsidQueryMode ssidMode = WifiSsidQueryMode::Disabled;
    if (includeWifiSsid) {
        ssidMode = WifiSsidQueryMode::ForceRefresh;
    } else if (hasSsidRule) {
        ssidMode = forceRunProbes
            ? WifiSsidQueryMode::ForceRefresh
            : WifiSsidQueryMode::UseCacheOrQueryOnChange;
    }

    snap.interfaces = enumeratePhysicalInterfaces(ssidMode);
    if (snap.interfaces.isEmpty()) {
        return snap;
    }

    bool shouldRunProbes = forceRunProbes;
    if (!shouldRunProbes) {
        // Always probe if any enabled side-router is on the same subnet or is the default gateway,
        // or if the default physical interface is not already matched by trusted MAC/SSID.
        bool hasSameSubnetOrGwAnchor = false;
        const PhysicalInterfaceInfo* defIface = findDefaultPhysicalInterface(snap.interfaces);
        for (const SideRouterAnchor& a : settings.sideRouters) {
            if (!a.enabled || a.host.trimmed().isEmpty()) {
                continue;
            }
            if (defIface && defIface->isDefaultRoute) {
                if (isIpInSameSubnet(defIface->localIpv4, defIface->prefixLength, a.host)
                    || defIface->gatewayIpv4.compare(a.host.trimmed(), Qt::CaseInsensitive) == 0) {
                    hasSameSubnetOrGwAnchor = true;
                    break;
                }
            } else {
                for (const PhysicalInterfaceInfo& iface : snap.interfaces) {
                    if (isIpInSameSubnet(iface.localIpv4, iface.prefixLength, a.host)
                        || iface.gatewayIpv4.compare(a.host.trimmed(), Qt::CaseInsensitive) == 0) {
                        hasSameSubnetOrGwAnchor = true;
                        break;
                    }
                }
                if (hasSameSubnetOrGwAnchor) {
                    break;
                }
            }
        }

        if (hasSameSubnetOrGwAnchor) {
            shouldRunProbes = true;
        } else {
            bool trustedMatched = false;
            if (const PhysicalInterfaceInfo* defIface = findDefaultPhysicalInterface(snap.interfaces)) {
                const QString gwMac = normalizeMac(defIface->gatewayMac);
                if (!gwMac.isEmpty()) {
                    for (const QString& m : settings.trustedGatewayMacs) {
                        if (normalizeMac(m) == gwMac) {
                            trustedMatched = true;
                            break;
                        }
                    }
                }
                if (!trustedMatched && !defIface->ssid.isEmpty()) {
                    for (const QString& s : settings.trustedSsids) {
                        if (defIface->ssid.compare(s.trimmed(), Qt::CaseInsensitive) == 0) {
                            trustedMatched = true;
                            break;
                        }
                    }
                }
            }
            shouldRunProbes = !trustedMatched;
        }
    }

    if (shouldRunProbes && !settings.sideRouters.isEmpty()) {
        snap.probes = probeSideRoutersViaPhysicalInterfaces(
            snap.interfaces, settings.sideRouters, settings.probeTimeoutMs);
    }
    return snap;
}

AdaptiveDecision evaluateAdaptiveDecision(
    const AdaptiveSettings& settings,
    const QString& overrideMode,
    const NetworkEnvironmentSnapshot& snapshot,
    bool hasLocalProfile)
{
    AdaptiveDecision d;
    const QString ov = overrideMode.trimmed().toLower();

    // 1. Manual overrides take highest priority
    if (ov == QLatin1String("force_standby")) {
        d.tier = QStringLiteral("forced_standby");
        d.tierBadge = QStringLiteral("手动待机");
        d.reason = QStringLiteral("已手动覆写为待机模式，本机核心与系统代理保持关闭");
        d.needLocalCore = false;
        d.coreConfigKind = QStringLiteral("none");
        d.needTun = false;
        d.needSystemProxy = false;
        return d;
    }

    if (ov == QLatin1String("force_local")) {
        d.tier = QStringLiteral("forced_local_tun");
        d.tierBadge = settings.l3TunEnabled ? QStringLiteral("强制本机 TUN") : QStringLiteral("强制本机代理");
        if (hasLocalProfile) {
            d.needLocalCore = true;
            d.coreConfigKind = QStringLiteral("l3_full");
            d.needTun = settings.l3TunEnabled;
            d.needSystemProxy = settings.l3SystemProxy;
            if (d.needSystemProxy) {
                d.systemProxyServer = QStringLiteral("127.0.0.1:%1").arg(settings.mixedPort);
            }
            d.reason = QStringLiteral("已手动覆写为本机 Mihomo 核心运行");
        } else {
            d.needLocalCore = false;
            d.coreConfigKind = QStringLiteral("none");
            d.needTun = false;
            d.needSystemProxy = false;
            d.reason = QStringLiteral("已选择强制本机模式，但尚未导入配置，请先导入订阅或 YAML 配置");
        }
        return d;
    }

    // 2. Disabled check
    if (!settings.enabled) {
        d.tier = QStringLiteral("disabled");
        d.tierBadge = QStringLiteral("未启用");
        d.reason = QStringLiteral("智能自适应代理未启用");
        d.needLocalCore = false;
        d.coreConfigKind = QStringLiteral("none");
        d.needTun = false;
        d.needSystemProxy = false;
        return d;
    }

    // 3. No active physical interface
    if (snapshot.interfaces.isEmpty()) {
        d.tier = QStringLiteral("no_network");
        d.tierBadge = QStringLiteral("无物理网络");
        d.reason = QStringLiteral("未检测到已连接的物理网卡");
        d.needLocalCore = false;
        d.coreConfigKind = QStringLiteral("none");
        d.needTun = false;
        d.needSystemProxy = false;
        return d;
    }

    // 4. L1: Transparent side-router is the default gateway and reachable
    const SideRouterProbeResult* bestL1 = nullptr;
    for (const SideRouterProbeResult& p : snapshot.probes) {
        if (!isAnchorEnabledInSettings(settings, p)) {
            continue;
        }
        if (p.isDefaultGateway && (p.proxyReachable || p.apiReachable)) {
            if (!bestL1 || (p.latencyMs >= 0 && (bestL1->latencyMs < 0 || p.latencyMs < bestL1->latencyMs))) {
                bestL1 = &p;
            }
        }
    }
    if (bestL1) {
        d.tier = QStringLiteral("l1_gateway_standby");
        d.tierBadge = QStringLiteral("L1 旁路由待机");
        d.activeAnchorName = bestL1->anchorName;
        d.activeAnchorHost = bestL1->host;
        d.activeAnchorPort = bestL1->proxyPort;
        d.needLocalCore = false;
        d.coreConfigKind = QStringLiteral("none");
        d.needTun = false;
        d.needSystemProxy = false;
        d.reason = QStringLiteral("当前默认网关即为旁路由 %1 (%2)，流量已透明代理，本机自动待机")
            .arg(bestL1->anchorName.isEmpty() ? bestL1->host : bestL1->anchorName, bestL1->host);
        return d;
    }

    // 4b. L1 via trusted gateway MAC or trusted Wi-Fi SSID on the default physical interface
    if (const PhysicalInterfaceInfo* defIface = findDefaultPhysicalInterface(snapshot.interfaces)) {
        const QString defMac = normalizeMac(defIface->gatewayMac);
        if (!defMac.isEmpty()) {
            for (const QString& m : settings.trustedGatewayMacs) {
                if (normalizeMac(m) == defMac) {
                    d.tier = QStringLiteral("l1_gateway_standby");
                    d.tierBadge = QStringLiteral("L1 旁路由待机");
                    d.activeAnchorHost = defIface->gatewayIpv4;
                    d.needLocalCore = false;
                    d.coreConfigKind = QStringLiteral("none");
                    d.needTun = false;
                    d.needSystemProxy = false;
                    d.reason = QStringLiteral("默认网关 MAC (%1) 命中信任列表，本机自动待机").arg(defMac);
                    return d;
                }
            }
        }
        if (!defIface->ssid.isEmpty()) {
            for (const QString& s : settings.trustedSsids) {
                if (!s.trimmed().isEmpty() && defIface->ssid.compare(s.trimmed(), Qt::CaseInsensitive) == 0) {
                    d.tier = QStringLiteral("l1_gateway_standby");
                    d.tierBadge = QStringLiteral("L1 旁路由待机");
                    d.activeAnchorHost = defIface->gatewayIpv4;
                    d.needLocalCore = false;
                    d.coreConfigKind = QStringLiteral("none");
                    d.needTun = false;
                    d.needSystemProxy = false;
                    d.reason = QStringLiteral("当前 Wi-Fi (%1) 命中信任列表，本机自动待机").arg(defIface->ssid);
                    return d;
                }
            }
        }
    }

    // 5. L2: Same-subnet physical side-router (strictly requires sameSubnet to prevent EasyTier loopback false-positives)
    const SideRouterProbeResult* bestL2 = nullptr;
    for (const SideRouterProbeResult& p : snapshot.probes) {
        if (!isAnchorEnabledInSettings(settings, p)) {
            continue;
        }
        if (p.sameSubnet && p.proxyReachable) {
            if (!bestL2 || (p.latencyMs >= 0 && (bestL2->latencyMs < 0 || p.latencyMs < bestL2->latencyMs))) {
                bestL2 = &p;
            }
        }
    }
    if (bestL2) {
        const QString anchorLabel = bestL2->anchorName.isEmpty() ? bestL2->host : bestL2->anchorName;
        const QString act = settings.l2Action.trimmed().toLower();
        d.activeAnchorName = bestL2->anchorName;
        d.activeAnchorHost = bestL2->host;
        d.activeAnchorPort = bestL2->proxyPort;

        if (act == QLatin1String("system_proxy")) {
            d.tier = QStringLiteral("l2_lan_system_proxy");
            d.tierBadge = QStringLiteral("L2 系统代理");
            d.needLocalCore = false;
            d.coreConfigKind = QStringLiteral("none");
            d.needTun = false;
            d.needSystemProxy = true;
            d.systemProxyServer = QStringLiteral("%1:%2").arg(bestL2->host).arg(bestL2->proxyPort);
            d.reason = QStringLiteral("同网段发现旁路由 %1 (%2:%3)，已指向系统代理")
                .arg(anchorLabel, bestL2->host).arg(bestL2->proxyPort);
        } else if (act == QLatin1String("standby")) {
            d.tier = QStringLiteral("l2_lan_standby");
            d.tierBadge = QStringLiteral("L2 内网待机");
            d.needLocalCore = false;
            d.coreConfigKind = QStringLiteral("none");
            d.needTun = false;
            d.needSystemProxy = false;
            d.reason = QStringLiteral("同网段发现旁路由 %1 (%2:%3)，按策略保持内网待机")
                .arg(anchorLabel, bestL2->host).arg(bestL2->proxyPort);
        } else {
            d.tier = QStringLiteral("l2_lan_relay_tun");
            d.tierBadge = QStringLiteral("L2 TUN 接力");
            d.needLocalCore = true;
            d.coreConfigKind = QStringLiteral("l2_relay");
            d.needTun = true;
            d.needSystemProxy = false;
            d.reason = QStringLiteral("同网段发现旁路由 %1 (%2:%3)，已启用本机轻量 TUN 接力转发")
                .arg(anchorLabel, bestL2->host).arg(bestL2->proxyPort);
        }
        return d;
    }

    // 6. L3: External network / hotspot / field (no local side-router)
    if (hasLocalProfile) {
        d.tier = settings.l3TunEnabled ? QStringLiteral("l3_local_tun") : QStringLiteral("l3_local_proxy");
        d.tierBadge = settings.l3TunEnabled ? QStringLiteral("L3 本机 TUN") : QStringLiteral("L3 本机代理");
        d.needLocalCore = true;
        d.coreConfigKind = QStringLiteral("l3_full");
        d.needTun = settings.l3TunEnabled;
        d.needSystemProxy = settings.l3SystemProxy;
        if (d.needSystemProxy) {
            d.systemProxyServer = QStringLiteral("127.0.0.1:%1").arg(settings.mixedPort);
        }
        d.reason = settings.l3TunEnabled
            ? QStringLiteral("当前处于外网环境（无同网段旁路由），已自动启动本机 Mihomo TUN 全量接管")
            : QStringLiteral("当前处于外网环境（无同网段旁路由），已自动启动本机 Mihomo 代理核心");
    } else {
        d.tier = QStringLiteral("l3_local_tun");
        d.tierBadge = QStringLiteral("L3 本机 TUN");
        d.needLocalCore = false;
        d.coreConfigKind = QStringLiteral("none");
        d.needTun = false;
        d.needSystemProxy = false;
        d.reason = QStringLiteral("当前处于外网环境（无同网段旁路由），请先导入订阅或 YAML 配置后启动本机核心");
    }
    return d;
}

struct NetworkChangeWatcher::Impl {
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(false);
    Callback callback;
    HANDLE ifaceHandle = nullptr;
    HANDLE routeHandle = nullptr;

    static VOID NETIOAPI_API_ onInterfaceChange(PVOID callerContext, PMIB_IPINTERFACE_ROW row, MIB_NOTIFICATION_TYPE)
    {
        auto* self = static_cast<Impl*>(callerContext);
        if (!self || !self->alive || !self->alive->load(std::memory_order_acquire)) {
            return;
        }
        if (row && isIgnoredLuidForWatcher(row->InterfaceLuid)) {
            return;
        }
        if (self->callback) {
            self->callback();
        }
    }

    static VOID NETIOAPI_API_ onRouteChange(PVOID callerContext, PMIB_IPFORWARD_ROW2 row, MIB_NOTIFICATION_TYPE)
    {
        auto* self = static_cast<Impl*>(callerContext);
        if (!self || !self->alive || !self->alive->load(std::memory_order_acquire)) {
            return;
        }
        if (row && isIgnoredLuidForWatcher(row->InterfaceLuid)) {
            return;
        }
        if (self->callback) {
            self->callback();
        }
    }
};

NetworkChangeWatcher::NetworkChangeWatcher()
    : m_impl(std::make_unique<Impl>())
{
}

NetworkChangeWatcher::~NetworkChangeWatcher()
{
    stop();
}

bool NetworkChangeWatcher::start(Callback onChange)
{
    stop();
    m_impl->callback = std::move(onChange);
    m_impl->alive->store(true, std::memory_order_release);

    const DWORD rc1 = ::NotifyIpInterfaceChange(
        AF_INET, &Impl::onInterfaceChange, m_impl.get(), FALSE, &m_impl->ifaceHandle);
    const DWORD rc2 = ::NotifyRouteChange2(
        AF_INET, &Impl::onRouteChange, m_impl.get(), FALSE, &m_impl->routeHandle);

    if (rc1 != NO_ERROR && rc2 != NO_ERROR) {
        stop();
        return false;
    }
    return true;
}

void NetworkChangeWatcher::stop()
{
    if (!m_impl) {
        return;
    }
    m_impl->alive->store(false, std::memory_order_release);
    if (m_impl->ifaceHandle) {
        ::CancelMibChangeNotify2(m_impl->ifaceHandle);
        m_impl->ifaceHandle = nullptr;
    }
    if (m_impl->routeHandle) {
        ::CancelMibChangeNotify2(m_impl->routeHandle);
        m_impl->routeHandle = nullptr;
    }
    m_impl->callback = nullptr;
}

bool NetworkChangeWatcher::isRunning() const
{
    return m_impl && m_impl->alive->load(std::memory_order_acquire)
        && (m_impl->ifaceHandle != nullptr || m_impl->routeHandle != nullptr);
}

} // namespace mh
