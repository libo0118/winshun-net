#include "mihomo/MihomoModels.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace mh {
namespace {

QString readString(const QJsonObject& obj, const QString& key, const QString& def = {})
{
    const QJsonValue v = obj.value(key);
    if (v.isString()) {
        return v.toString();
    }
    if (v.isDouble()) {
        return QString::number(v.toDouble());
    }
    return def;
}

bool readBool(const QJsonObject& obj, const QString& key, bool def)
{
    const QJsonValue v = obj.value(key);
    if (v.isBool()) {
        return v.toBool();
    }
    if (v.isDouble()) {
        return v.toDouble() != 0.0;
    }
    if (v.isString()) {
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("true") || s == QLatin1String("1")) {
            return true;
        }
        if (s == QLatin1String("false") || s == QLatin1String("0")) {
            return false;
        }
    }
    return def;
}

int readInt(const QJsonObject& obj, const QString& key, int def)
{
    const QJsonValue v = obj.value(key);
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

quint64 readUInt64(const QJsonObject& obj, const QString& key, quint64 def = 0)
{
    const QJsonValue v = obj.value(key);
    if (v.isDouble()) {
        const double d = v.toDouble(-1.0);
        if (d >= 0.0 && std::isfinite(d)) {
            return static_cast<quint64>(d);
        }
        return def;
    }
    if (v.isString()) {
        bool ok = false;
        const quint64 parsed = v.toString().trimmed().toULongLong(&ok);
        if (ok) {
            return parsed;
        }
    }
    return def;
}

qint64 readInt64(const QJsonObject& obj, const QString& key, qint64 def = 0)
{
    const QJsonValue v = obj.value(key);
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (std::isfinite(d)) {
            return static_cast<qint64>(d);
        }
        return def;
    }
    if (v.isString()) {
        bool ok = false;
        const qint64 parsed = v.toString().trimmed().toLongLong(&ok);
        if (ok) {
            return parsed;
        }
    }
    return def;
}

QJsonArray stringListToJson(const QStringList& list)
{
    QJsonArray arr;
    for (const QString& item : list) {
        arr.append(item);
    }
    return arr;
}

QStringList readJsonStringList(const QJsonObject& obj, const QString& key)
{
    QStringList out;
    const QJsonValue v = obj.value(key);
    if (!v.isArray()) {
        return out;
    }
    const QJsonArray arr = v.toArray();
    out.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (item.isString()) {
            const QString s = item.toString().trimmed();
            if (!s.isEmpty()) {
                out.append(s);
            }
        }
    }
    return out;
}

QStringList readVariantStringList(const QVariantMap& map, const QString& listKey, const QString& textKey,
                                  const QStringList& def)
{
    if (map.contains(textKey)) {
        return splitLineTokens(map.value(textKey).toString());
    }
    if (!map.contains(listKey)) {
        return def;
    }
    const QVariant v = map.value(listKey);
    if (v.typeId() == QMetaType::QString) {
        return splitLineTokens(v.toString());
    }
    QStringList out;
    if (v.canConvert<QStringList>()) {
        const QStringList raw = v.toStringList();
        for (const QString& s : raw) {
            const QString trimmed = s.trimmed();
            if (!trimmed.isEmpty() && !out.contains(trimmed)) {
                out.append(trimmed);
            }
        }
        return out;
    }
    const QVariantList vlist = v.toList();
    for (const QVariant& item : vlist) {
        const QString trimmed = item.toString().trimmed();
        if (!trimmed.isEmpty() && !out.contains(trimmed)) {
            out.append(trimmed);
        }
    }
    return out;
}

int readVariantInt(const QVariantMap& map, const QString& key, int def)
{
    if (!map.contains(key)) {
        return def;
    }
    bool ok = false;
    const int val = map.value(key).toInt(&ok);
    return ok ? val : def;
}

bool readVariantBool(const QVariantMap& map, const QString& key, bool def)
{
    if (!map.contains(key)) {
        return def;
    }
    const QVariant v = map.value(key);
    if (v.typeId() == QMetaType::Bool) {
        return v.toBool();
    }
    if (v.typeId() == QMetaType::QString) {
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("true") || s == QLatin1String("1")) {
            return true;
        }
        if (s == QLatin1String("false") || s == QLatin1String("0")) {
            return false;
        }
    }
    return v.toBool();
}

QString normalizeL2Action(const QString& raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("relay_tun") || s == QLatin1String("system_proxy") || s == QLatin1String("standby")) {
        return s;
    }
    return QStringLiteral("relay_tun");
}

QString normalizeTunStack(const QString& raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("mixed") || s == QLatin1String("gvisor") || s == QLatin1String("system")) {
        return s;
    }
    return QStringLiteral("mixed");
}

QString normalizeProxyMode(const QString& raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("rule") || s == QLatin1String("global") || s == QLatin1String("direct")) {
        return s;
    }
    return QStringLiteral("rule");
}

int clampPort(int port, int fallback)
{
    return (port >= 1 && port <= 65535) ? port : fallback;
}

QString formatExpireText(qint64 expireEpoch, bool valid)
{
    if (!valid) {
        return {};
    }
    if (expireEpoch <= 0) {
        return QStringLiteral("永不过期");
    }
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(expireEpoch, QTimeZone::utc()).toLocalTime();
    if (!dt.isValid()) {
        return {};
    }
    return dt.toString(QStringLiteral("yyyy-MM-dd"));
}

} // namespace

QJsonObject SubscriptionUsage::toJson() const
{
    return QJsonObject{
        {QStringLiteral("uploadBytes"), static_cast<qint64>(uploadBytes)},
        {QStringLiteral("downloadBytes"), static_cast<qint64>(downloadBytes)},
        {QStringLiteral("totalBytes"), static_cast<qint64>(totalBytes)},
        {QStringLiteral("expireEpoch"), expireEpoch},
        {QStringLiteral("valid"), valid},
    };
}

SubscriptionUsage SubscriptionUsage::fromJson(const QJsonObject& obj)
{
    SubscriptionUsage u;
    u.uploadBytes = readUInt64(obj, QStringLiteral("uploadBytes"), 0);
    u.downloadBytes = readUInt64(obj, QStringLiteral("downloadBytes"), 0);
    u.totalBytes = readUInt64(obj, QStringLiteral("totalBytes"), 0);
    u.expireEpoch = readInt64(obj, QStringLiteral("expireEpoch"), 0);
    u.valid = readBool(obj, QStringLiteral("valid"), false);
    return u;
}

QVariantMap SubscriptionUsage::toVariantMap() const
{
    const quint64 usedBytes = uploadBytes + downloadBytes;
    double usedPercent = 0.0;
    if (valid && totalBytes > 0) {
        usedPercent = std::clamp(
            (static_cast<double>(usedBytes) * 100.0) / static_cast<double>(totalBytes),
            0.0, 100.0);
    }
    QString usageText;
    if (valid) {
        if (totalBytes > 0) {
            usageText = QStringLiteral("%1 / %2")
                .arg(formatHumanBytes(usedBytes), formatHumanBytes(totalBytes));
        } else {
            usageText = formatHumanBytes(usedBytes);
        }
    }
    return QVariantMap{
        {QStringLiteral("uploadBytes"), QVariant::fromValue(uploadBytes)},
        {QStringLiteral("downloadBytes"), QVariant::fromValue(downloadBytes)},
        {QStringLiteral("totalBytes"), QVariant::fromValue(totalBytes)},
        {QStringLiteral("usedBytes"), QVariant::fromValue(usedBytes)},
        {QStringLiteral("usedPercent"), usedPercent},
        {QStringLiteral("usageText"), usageText},
        {QStringLiteral("expireEpoch"), QVariant::fromValue(expireEpoch)},
        {QStringLiteral("expireText"), formatExpireText(expireEpoch, valid)},
        {QStringLiteral("valid"), valid},
    };
}

QJsonObject ProfileEntry::toJson() const
{
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("sourceType"), sourceType.isEmpty() ? QStringLiteral("local") : sourceType},
        {QStringLiteral("subscriptionUrl"), subscriptionUrl},
        {QStringLiteral("fileName"), fileName},
        {QStringLiteral("lastUpdatedUtc"), lastUpdatedUtc},
        {QStringLiteral("updateIntervalHours"), updateIntervalHours},
        {QStringLiteral("proxyCount"), proxyCount},
        {QStringLiteral("lastError"), lastError},
        {QStringLiteral("usage"), usage.toJson()},
    };
}

ProfileEntry ProfileEntry::fromJson(const QJsonObject& obj)
{
    ProfileEntry p;
    p.id = readString(obj, QStringLiteral("id"));
    p.name = readString(obj, QStringLiteral("name"));
    p.sourceType = readString(obj, QStringLiteral("sourceType"), QStringLiteral("local")).trimmed().toLower();
    if (p.sourceType != QLatin1String("remote") && p.sourceType != QLatin1String("local")) {
        p.sourceType = QStringLiteral("local");
    }
    p.subscriptionUrl = readString(obj, QStringLiteral("subscriptionUrl"));
    p.fileName = readString(obj, QStringLiteral("fileName"));
    p.lastUpdatedUtc = readString(obj, QStringLiteral("lastUpdatedUtc"));
    p.updateIntervalHours = std::max(0, readInt(obj, QStringLiteral("updateIntervalHours"), 24));
    p.proxyCount = std::max(0, readInt(obj, QStringLiteral("proxyCount"), 0));
    p.lastError = readString(obj, QStringLiteral("lastError"));
    if (obj.value(QStringLiteral("usage")).isObject()) {
        p.usage = SubscriptionUsage::fromJson(obj.value(QStringLiteral("usage")).toObject());
    }
    return p;
}

QVariantMap ProfileEntry::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("sourceType"), sourceType},
        {QStringLiteral("subscriptionUrl"), subscriptionUrl},
        {QStringLiteral("fileName"), fileName},
        {QStringLiteral("lastUpdatedUtc"), lastUpdatedUtc},
        {QStringLiteral("updateIntervalHours"), updateIntervalHours},
        {QStringLiteral("proxyCount"), proxyCount},
        {QStringLiteral("lastError"), lastError},
        {QStringLiteral("usage"), usage.toVariantMap()},
    };
}

QJsonObject SideRouterAnchor::toJson() const
{
    return QJsonObject{
        {QStringLiteral("name"), name},
        {QStringLiteral("host"), host},
        {QStringLiteral("proxyPort"), clampPort(proxyPort, 7890)},
        {QStringLiteral("apiPort"), clampPort(apiPort, 9090)},
        {QStringLiteral("apiSecret"), apiSecret},
        {QStringLiteral("gatewayMac"), gatewayMac},
        {QStringLiteral("ssid"), ssid},
        {QStringLiteral("enabled"), enabled},
    };
}

SideRouterAnchor SideRouterAnchor::fromJson(const QJsonObject& obj)
{
    SideRouterAnchor a;
    a.name = readString(obj, QStringLiteral("name")).trimmed();
    a.host = readString(obj, QStringLiteral("host")).trimmed();
    a.proxyPort = clampPort(readInt(obj, QStringLiteral("proxyPort"), 7890), 7890);
    a.apiPort = clampPort(readInt(obj, QStringLiteral("apiPort"), 9090), 9090);
    a.apiSecret = readString(obj, QStringLiteral("apiSecret")).trimmed();
    a.gatewayMac = readString(obj, QStringLiteral("gatewayMac")).trimmed();
    a.ssid = readString(obj, QStringLiteral("ssid")).trimmed();
    a.enabled = readBool(obj, QStringLiteral("enabled"), true);
    return a;
}

QVariantMap SideRouterAnchor::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("host"), host},
        {QStringLiteral("proxyPort"), clampPort(proxyPort, 7890)},
        {QStringLiteral("apiPort"), clampPort(apiPort, 9090)},
        {QStringLiteral("apiSecret"), apiSecret},
        {QStringLiteral("gatewayMac"), gatewayMac},
        {QStringLiteral("ssid"), ssid},
        {QStringLiteral("enabled"), enabled},
    };
}

SideRouterAnchor SideRouterAnchor::fromVariantMap(const QVariantMap& map)
{
    SideRouterAnchor a;
    a.name = map.value(QStringLiteral("name")).toString().trimmed();
    a.host = map.value(QStringLiteral("host")).toString().trimmed();
    a.proxyPort = clampPort(readVariantInt(map, QStringLiteral("proxyPort"), 7890), 7890);
    a.apiPort = clampPort(readVariantInt(map, QStringLiteral("apiPort"), 9090), 9090);
    a.apiSecret = map.value(QStringLiteral("apiSecret")).toString().trimmed();
    a.gatewayMac = map.value(QStringLiteral("gatewayMac")).toString().trimmed();
    a.ssid = map.value(QStringLiteral("ssid")).toString().trimmed();
    a.enabled = readVariantBool(map, QStringLiteral("enabled"), true);
    return a;
}

AdaptiveSettings AdaptiveSettings::defaults()
{
    AdaptiveSettings s;
    s.enabled = true;
    s.l2Action = QStringLiteral("relay_tun");
    s.l3TunEnabled = true;
    s.l3SystemProxy = false;
    s.tunStack = QStringLiteral("mixed");
    s.proxyMode = QStringLiteral("rule");
    s.mixedPort = 7890;
    s.apiPort = 19090;
    s.allowLan = false;
    s.probeTimeoutMs = 500;
    s.debounceMs = 1500;
    s.flushDnsOnSwitch = true;
    s.easytierCoexist = true;

    SideRouterAnchor homeGw;
    homeGw.name = QStringLiteral("proxy-gw");
    homeGw.host = QStringLiteral("192.168.10.252");
    homeGw.proxyPort = 7890;
    homeGw.apiPort = 9090;
    homeGw.enabled = true;

    SideRouterAnchor officeGw;
    officeGw.name = QStringLiteral("office-proxy-gw");
    officeGw.host = QStringLiteral("192.168.6.252");
    officeGw.proxyPort = 7890;
    officeGw.apiPort = 9090;
    officeGw.enabled = true;

    s.sideRouters = {homeGw, officeGw};

    s.excludeCidrs = {
        QStringLiteral("10.66.66.0/24"),
        QStringLiteral("10.88.88.0/24"),
        QStringLiteral("10.89.89.0/24"),
        QStringLiteral("192.168.0.0/16"),
        QStringLiteral("172.16.0.0/12"),
        QStringLiteral("10.0.0.0/8"),
    };

    s.bypassProcesses = {
        QStringLiteral("EasyTierWorker.exe"),
        QStringLiteral("NetPlugin.exe"),
        QStringLiteral("EasyTierPlugin.exe"),
        QStringLiteral("easytier-core.exe"),
        QStringLiteral("WinShun.exe"),
        QStringLiteral("WinShunPluginHost.exe"),
        QStringLiteral("WinShunService.exe"),
    };

    s.fakeIpFilters = {
        QStringLiteral("*.lan"),
        QStringLiteral("*.local"),
        QStringLiteral("*.siasunagv.cn"),
        QStringLiteral("*.coder-libo.com"),
        QStringLiteral("time.*.com"),
        QStringLiteral("ntp.*.com"),
        QStringLiteral("+.msftconnecttest.com"),
        QStringLiteral("+.msftncsi.com"),
        QStringLiteral("+.stun.*.*"),
        QStringLiteral("+.stun.*.*.*"),
        QStringLiteral("+.stun.*.*.*.*"),
        QStringLiteral("+.easytier.cn"),
        QStringLiteral("+.easytier.top"),
    };

    return s;
}

QJsonObject AdaptiveSettings::toJson() const
{
    QJsonArray anchors;
    for (const SideRouterAnchor& a : sideRouters) {
        anchors.append(a.toJson());
    }
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("l2Action"), normalizeL2Action(l2Action)},
        {QStringLiteral("l3TunEnabled"), l3TunEnabled},
        {QStringLiteral("l3SystemProxy"), l3SystemProxy},
        {QStringLiteral("tunStack"), normalizeTunStack(tunStack)},
        {QStringLiteral("proxyMode"), normalizeProxyMode(proxyMode)},
        {QStringLiteral("mixedPort"), clampPort(mixedPort, 7890)},
        {QStringLiteral("apiPort"), clampPort(apiPort, 19090)},
        {QStringLiteral("allowLan"), allowLan},
        {QStringLiteral("probeTimeoutMs"), std::clamp(probeTimeoutMs, 100, 10000)},
        {QStringLiteral("debounceMs"), std::clamp(debounceMs, 200, 30000)},
        {QStringLiteral("flushDnsOnSwitch"), flushDnsOnSwitch},
        {QStringLiteral("easytierCoexist"), easytierCoexist},
        {QStringLiteral("sideRouters"), anchors},
        {QStringLiteral("trustedGatewayMacs"), stringListToJson(trustedGatewayMacs)},
        {QStringLiteral("trustedSsids"), stringListToJson(trustedSsids)},
        {QStringLiteral("excludeCidrs"), stringListToJson(excludeCidrs)},
        {QStringLiteral("bypassProcesses"), stringListToJson(bypassProcesses)},
        {QStringLiteral("fakeIpFilters"), stringListToJson(fakeIpFilters)},
        {QStringLiteral("customOverrideYaml"), customOverrideYaml},
    };
}

AdaptiveSettings AdaptiveSettings::fromJson(const QJsonObject& obj)
{
    AdaptiveSettings s = AdaptiveSettings::defaults();
    if (obj.contains(QStringLiteral("enabled"))) {
        s.enabled = readBool(obj, QStringLiteral("enabled"), s.enabled);
    }
    if (obj.contains(QStringLiteral("l2Action"))) {
        s.l2Action = normalizeL2Action(readString(obj, QStringLiteral("l2Action"), s.l2Action));
    }
    if (obj.contains(QStringLiteral("l3TunEnabled"))) {
        s.l3TunEnabled = readBool(obj, QStringLiteral("l3TunEnabled"), s.l3TunEnabled);
    }
    if (obj.contains(QStringLiteral("l3SystemProxy"))) {
        s.l3SystemProxy = readBool(obj, QStringLiteral("l3SystemProxy"), s.l3SystemProxy);
    }
    if (obj.contains(QStringLiteral("tunStack"))) {
        s.tunStack = normalizeTunStack(readString(obj, QStringLiteral("tunStack"), s.tunStack));
    }
    if (obj.contains(QStringLiteral("proxyMode"))) {
        s.proxyMode = normalizeProxyMode(readString(obj, QStringLiteral("proxyMode"), s.proxyMode));
    }
    if (obj.contains(QStringLiteral("mixedPort"))) {
        s.mixedPort = clampPort(readInt(obj, QStringLiteral("mixedPort"), s.mixedPort), 7890);
    }
    if (obj.contains(QStringLiteral("apiPort"))) {
        s.apiPort = clampPort(readInt(obj, QStringLiteral("apiPort"), s.apiPort), 19090);
    }
    if (obj.contains(QStringLiteral("allowLan"))) {
        s.allowLan = readBool(obj, QStringLiteral("allowLan"), s.allowLan);
    }
    if (obj.contains(QStringLiteral("probeTimeoutMs"))) {
        s.probeTimeoutMs = std::clamp(readInt(obj, QStringLiteral("probeTimeoutMs"), s.probeTimeoutMs), 100, 10000);
    }
    if (obj.contains(QStringLiteral("debounceMs"))) {
        s.debounceMs = std::clamp(readInt(obj, QStringLiteral("debounceMs"), s.debounceMs), 200, 30000);
    }
    if (obj.contains(QStringLiteral("flushDnsOnSwitch"))) {
        s.flushDnsOnSwitch = readBool(obj, QStringLiteral("flushDnsOnSwitch"), s.flushDnsOnSwitch);
    }
    if (obj.contains(QStringLiteral("easytierCoexist"))) {
        s.easytierCoexist = readBool(obj, QStringLiteral("easytierCoexist"), s.easytierCoexist);
    }
    if (obj.contains(QStringLiteral("sideRouters")) && obj.value(QStringLiteral("sideRouters")).isArray()) {
        s.sideRouters.clear();
        const QJsonArray arr = obj.value(QStringLiteral("sideRouters")).toArray();
        for (const QJsonValue& item : arr) {
            if (item.isObject()) {
                SideRouterAnchor anchor = SideRouterAnchor::fromJson(item.toObject());
                if (!anchor.host.isEmpty()) {
                    s.sideRouters.append(std::move(anchor));
                }
            }
        }
    }
    if (obj.contains(QStringLiteral("trustedGatewayMacs"))) {
        s.trustedGatewayMacs = readJsonStringList(obj, QStringLiteral("trustedGatewayMacs"));
    }
    if (obj.contains(QStringLiteral("trustedSsids"))) {
        s.trustedSsids = readJsonStringList(obj, QStringLiteral("trustedSsids"));
    }
    if (obj.contains(QStringLiteral("excludeCidrs"))) {
        s.excludeCidrs = readJsonStringList(obj, QStringLiteral("excludeCidrs"));
    }
    if (obj.contains(QStringLiteral("bypassProcesses"))) {
        s.bypassProcesses = readJsonStringList(obj, QStringLiteral("bypassProcesses"));
    }
    if (obj.contains(QStringLiteral("fakeIpFilters"))) {
        s.fakeIpFilters = readJsonStringList(obj, QStringLiteral("fakeIpFilters"));
    }
    if (obj.contains(QStringLiteral("customOverrideYaml"))) {
        s.customOverrideYaml = readString(obj, QStringLiteral("customOverrideYaml"));
    }
    return s;
}

QVariantMap AdaptiveSettings::toVariantMap() const
{
    QVariantList anchorList;
    anchorList.reserve(sideRouters.size());
    for (const SideRouterAnchor& a : sideRouters) {
        anchorList.append(a.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("l2Action"), normalizeL2Action(l2Action)},
        {QStringLiteral("l3TunEnabled"), l3TunEnabled},
        {QStringLiteral("l3SystemProxy"), l3SystemProxy},
        {QStringLiteral("tunStack"), normalizeTunStack(tunStack)},
        {QStringLiteral("proxyMode"), normalizeProxyMode(proxyMode)},
        {QStringLiteral("mixedPort"), clampPort(mixedPort, 7890)},
        {QStringLiteral("apiPort"), clampPort(apiPort, 19090)},
        {QStringLiteral("allowLan"), allowLan},
        {QStringLiteral("probeTimeoutMs"), std::clamp(probeTimeoutMs, 100, 10000)},
        {QStringLiteral("debounceMs"), std::clamp(debounceMs, 200, 30000)},
        {QStringLiteral("flushDnsOnSwitch"), flushDnsOnSwitch},
        {QStringLiteral("easytierCoexist"), easytierCoexist},
        {QStringLiteral("sideRouters"), anchorList},
        {QStringLiteral("trustedGatewayMacs"), trustedGatewayMacs},
        {QStringLiteral("trustedSsids"), trustedSsids},
        {QStringLiteral("excludeCidrs"), excludeCidrs},
        {QStringLiteral("bypassProcesses"), bypassProcesses},
        {QStringLiteral("fakeIpFilters"), fakeIpFilters},
        {QStringLiteral("trustedGatewayMacsText"), trustedGatewayMacs.join(QLatin1Char('\n'))},
        {QStringLiteral("trustedSsidsText"), trustedSsids.join(QLatin1Char('\n'))},
        {QStringLiteral("excludeCidrsText"), excludeCidrs.join(QLatin1Char('\n'))},
        {QStringLiteral("bypassProcessesText"), bypassProcesses.join(QLatin1Char('\n'))},
        {QStringLiteral("fakeIpFiltersText"), fakeIpFilters.join(QLatin1Char('\n'))},
        {QStringLiteral("customOverrideYaml"), customOverrideYaml},
    };
}

AdaptiveSettings AdaptiveSettings::fromVariantMap(const QVariantMap& map)
{
    AdaptiveSettings s = AdaptiveSettings::defaults();
    s.enabled = readVariantBool(map, QStringLiteral("enabled"), s.enabled);
    if (map.contains(QStringLiteral("l2Action"))) {
        s.l2Action = normalizeL2Action(map.value(QStringLiteral("l2Action")).toString());
    }
    s.l3TunEnabled = readVariantBool(map, QStringLiteral("l3TunEnabled"), s.l3TunEnabled);
    s.l3SystemProxy = readVariantBool(map, QStringLiteral("l3SystemProxy"), s.l3SystemProxy);
    if (map.contains(QStringLiteral("tunStack"))) {
        s.tunStack = normalizeTunStack(map.value(QStringLiteral("tunStack")).toString());
    }
    if (map.contains(QStringLiteral("proxyMode"))) {
        s.proxyMode = normalizeProxyMode(map.value(QStringLiteral("proxyMode")).toString());
    }
    s.mixedPort = clampPort(readVariantInt(map, QStringLiteral("mixedPort"), s.mixedPort), 7890);
    s.apiPort = clampPort(readVariantInt(map, QStringLiteral("apiPort"), s.apiPort), 19090);
    s.allowLan = readVariantBool(map, QStringLiteral("allowLan"), s.allowLan);
    s.probeTimeoutMs = std::clamp(readVariantInt(map, QStringLiteral("probeTimeoutMs"), s.probeTimeoutMs), 100, 10000);
    s.debounceMs = std::clamp(readVariantInt(map, QStringLiteral("debounceMs"), s.debounceMs), 200, 30000);
    s.flushDnsOnSwitch = readVariantBool(map, QStringLiteral("flushDnsOnSwitch"), s.flushDnsOnSwitch);
    s.easytierCoexist = readVariantBool(map, QStringLiteral("easytierCoexist"), s.easytierCoexist);

    if (map.contains(QStringLiteral("sideRouters"))) {
        s.sideRouters.clear();
        const QVariantList arr = map.value(QStringLiteral("sideRouters")).toList();
        for (const QVariant& item : arr) {
            const QVariantMap itemMap = item.toMap();
            if (!itemMap.isEmpty()) {
                SideRouterAnchor anchor = SideRouterAnchor::fromVariantMap(itemMap);
                if (!anchor.host.isEmpty()) {
                    s.sideRouters.append(std::move(anchor));
                }
            }
        }
    }

    s.trustedGatewayMacs = readVariantStringList(
        map, QStringLiteral("trustedGatewayMacs"), QStringLiteral("trustedGatewayMacsText"), s.trustedGatewayMacs);
    s.trustedSsids = readVariantStringList(
        map, QStringLiteral("trustedSsids"), QStringLiteral("trustedSsidsText"), s.trustedSsids);
    s.excludeCidrs = readVariantStringList(
        map, QStringLiteral("excludeCidrs"), QStringLiteral("excludeCidrsText"), s.excludeCidrs);
    s.bypassProcesses = readVariantStringList(
        map, QStringLiteral("bypassProcesses"), QStringLiteral("bypassProcessesText"), s.bypassProcesses);
    s.fakeIpFilters = readVariantStringList(
        map, QStringLiteral("fakeIpFilters"), QStringLiteral("fakeIpFiltersText"), s.fakeIpFilters);

    if (map.contains(QStringLiteral("customOverrideYaml"))) {
        s.customOverrideYaml = map.value(QStringLiteral("customOverrideYaml")).toString();
    }
    return s;
}

QVariantMap PhysicalInterfaceInfo::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("ifIndex"), ifIndex},
        {QStringLiteral("friendlyName"), friendlyName},
        {QStringLiteral("description"), description},
        {QStringLiteral("localIpv4"), localIpv4},
        {QStringLiteral("prefixLength"), prefixLength},
        {QStringLiteral("gatewayIpv4"), gatewayIpv4},
        {QStringLiteral("gatewayMac"), gatewayMac},
        {QStringLiteral("ssid"), ssid},
        {QStringLiteral("isWifi"), isWifi},
        {QStringLiteral("isWwan"), isWwan},
        {QStringLiteral("isDefaultRoute"), isDefaultRoute},
        {QStringLiteral("metric"), metric},
    };
}

QVariantMap SideRouterProbeResult::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("anchorName"), anchorName},
        {QStringLiteral("host"), host},
        {QStringLiteral("proxyPort"), proxyPort},
        {QStringLiteral("apiPort"), apiPort},
        {QStringLiteral("sameSubnet"), sameSubnet},
        {QStringLiteral("isDefaultGateway"), isDefaultGateway},
        {QStringLiteral("proxyReachable"), proxyReachable},
        {QStringLiteral("apiReachable"), apiReachable},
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
    probeList.reserve(probes.size());
    for (const SideRouterProbeResult& probe : probes) {
        probeList.append(probe.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("interfaces"), ifaceList},
        {QStringLiteral("probes"), probeList},
        {QStringLiteral("checkedAt"), checkedAt},
    };
}

QVariantMap AdaptiveDecision::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("tier"), tier},
        {QStringLiteral("tierBadge"), tierBadge},
        {QStringLiteral("reason"), reason},
        {QStringLiteral("activeAnchorName"), activeAnchorName},
        {QStringLiteral("activeAnchorHost"), activeAnchorHost},
        {QStringLiteral("activeAnchorPort"), activeAnchorPort},
        {QStringLiteral("needLocalCore"), needLocalCore},
        {QStringLiteral("coreConfigKind"), coreConfigKind},
        {QStringLiteral("needTun"), needTun},
        {QStringLiteral("needSystemProxy"), needSystemProxy},
        {QStringLiteral("systemProxyServer"), systemProxyServer},
    };
}

QVariantMap ProxyNodeInfo::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("type"), type},
        {QStringLiteral("delayMs"), delayMs},
        {QStringLiteral("alive"), alive},
        {QStringLiteral("selected"), selected},
    };
}

QVariantMap ProxyGroupInfo::toVariantMap() const
{
    QVariantList nodeList;
    nodeList.reserve(nodes.size());
    for (const ProxyNodeInfo& n : nodes) {
        nodeList.append(n.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("type"), type},
        {QStringLiteral("current"), current},
        {QStringLiteral("selectable"), selectable},
        {QStringLiteral("nodes"), nodeList},
    };
}

QVariantMap ConnectionItem::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("host"), host},
        {QStringLiteral("network"), network},
        {QStringLiteral("rule"), rule},
        {QStringLiteral("chains"), chains},
        {QStringLiteral("processName"), processName},
        {QStringLiteral("uploadBytes"), QVariant::fromValue(uploadBytes)},
        {QStringLiteral("downloadBytes"), QVariant::fromValue(downloadBytes)},
        {QStringLiteral("uploadText"), formatHumanBytes(uploadBytes)},
        {QStringLiteral("downloadText"), formatHumanBytes(downloadBytes)},
        {QStringLiteral("startTime"), startTime},
    };
}

QVariantMap LogEntry::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("timeText"), timeText},
        {QStringLiteral("level"), level},
        {QStringLiteral("source"), source},
        {QStringLiteral("message"), message},
    };
}

QString formatHumanBytes(quint64 bytes)
{
    if (bytes < 1024ull) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    static constexpr const char* kUnits[] = {"KB", "MB", "GB", "TB", "PB"};
    double value = static_cast<double>(bytes);
    int unitIndex = -1;
    while (value >= 1024.0 && unitIndex < 4) {
        value /= 1024.0;
        ++unitIndex;
    }
    const int precision = (unitIndex >= 2 && value < 100.0) ? 2 : 1;
    return QStringLiteral("%1 %2")
        .arg(QString::number(value, 'f', precision), QLatin1String(kUnits[unitIndex]));
}

QString formatHumanSpeed(quint64 bytesPerSec)
{
    return formatHumanBytes(bytesPerSec) + QStringLiteral("/s");
}

SubscriptionUsage parseSubscriptionUserinfo(const QString& headerValue)
{
    SubscriptionUsage usage;
    const QString trimmed = headerValue.trimmed();
    if (trimmed.isEmpty()) {
        return usage;
    }

    bool anyParsed = false;
    const QStringList parts = trimmed.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const qsizetype eq = part.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString key = part.left(eq).trimmed().toLower();
        const QString valStr = part.mid(eq + 1).trimmed();
        if (valStr.isEmpty()) {
            continue;
        }

        auto parseNonNegativeU64 = [](const QString& s, quint64* out) -> bool {
            bool ok = false;
            const quint64 u = s.toULongLong(&ok);
            if (ok) {
                *out = u;
                return true;
            }
            const double d = s.toDouble(&ok);
            if (ok && std::isfinite(d) && d >= 0.0) {
                *out = static_cast<quint64>(d);
                return true;
            }
            return false;
        };

        if (key == QLatin1String("upload")) {
            quint64 v = 0;
            if (parseNonNegativeU64(valStr, &v)) {
                usage.uploadBytes = v;
                anyParsed = true;
            }
        } else if (key == QLatin1String("download")) {
            quint64 v = 0;
            if (parseNonNegativeU64(valStr, &v)) {
                usage.downloadBytes = v;
                anyParsed = true;
            }
        } else if (key == QLatin1String("total")) {
            quint64 v = 0;
            if (parseNonNegativeU64(valStr, &v)) {
                usage.totalBytes = v;
                anyParsed = true;
            }
        } else if (key == QLatin1String("expire")) {
            bool ok = false;
            qint64 v = valStr.toLongLong(&ok);
            if (!ok) {
                const double d = valStr.toDouble(&ok);
                if (ok && std::isfinite(d)) {
                    v = static_cast<qint64>(d);
                }
            }
            if (ok) {
                usage.expireEpoch = v;
                anyParsed = true;
            }
        }
    }

    usage.valid = anyParsed;
    return usage;
}

QStringList splitLineTokens(const QString& text)
{
    static const QRegularExpression kSep(QStringLiteral("[\\r\\n,;]+"));
    const QStringList raw = text.split(kSep, Qt::SkipEmptyParts);
    QStringList out;
    QSet<QString> seen;
    out.reserve(raw.size());
    for (const QString& part : raw) {
        const QString t = part.trimmed();
        if (!t.isEmpty() && !seen.contains(t)) {
            seen.insert(t);
            out.append(t);
        }
    }
    return out;
}

QJsonArray profilesToJsonArray(const QList<ProfileEntry>& profiles)
{
    QJsonArray arr;
    for (const ProfileEntry& p : profiles) {
        arr.append(p.toJson());
    }
    return arr;
}

QList<ProfileEntry> profilesFromJsonArray(const QJsonArray& arr)
{
    QList<ProfileEntry> out;
    out.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (item.isObject()) {
            ProfileEntry entry = ProfileEntry::fromJson(item.toObject());
            if (!entry.id.isEmpty()) {
                out.append(std::move(entry));
            }
        }
    }
    return out;
}

} // namespace mh
