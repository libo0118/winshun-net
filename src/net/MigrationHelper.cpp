#include "net/MigrationHelper.h"

#include "easytier/EasyTierModels.h"
#include "mihomo/MihomoModels.h"
#include "net/SceneEngine.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#endif

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

namespace net {

namespace {

bool readJsonDocument(const QString& filePath, QJsonDocument* outDoc)
{
    QFile f(filePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        return false;
    }
    if (outDoc) {
        *outDoc = doc;
    }
    return true;
}

bool writeJsonAtomic(const QString& filePath, const QJsonDocument& doc)
{
    QDir().mkpath(QFileInfo(filePath).dir().absolutePath());
    QSaveFile f(filePath);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(doc.toJson(QJsonDocument::Indented));
    return f.commit();
}

bool copyFileSafe(const QString& srcPath, const QString& dstPath, bool overwrite)
{
    if (!QFileInfo::exists(srcPath)) {
        return false;
    }
    if (QFileInfo::exists(dstPath)) {
        if (!overwrite) {
            return false;
        }
        QFile::remove(dstPath);
    }
    QDir().mkpath(QFileInfo(dstPath).dir().absolutePath());
    return QFile::copy(srcPath, dstPath);
}

QString normalizeMacKey(const QString& raw)
{
    QString s = raw.trimmed().toUpper();
    s.replace(QLatin1Char('-'), QLatin1Char(':'));
    return s;
}

int countJsonList(const QString& filePath, const QString& arrayKey)
{
    QJsonDocument doc;
    if (!readJsonDocument(filePath, &doc)) {
        return 0;
    }
    if (doc.isArray()) {
        return doc.array().size();
    }
    if (doc.isObject()) {
        return doc.object().value(arrayKey).toArray().size();
    }
    return 0;
}

QString resolveLegacyRemotePath(const QString& easytierDir)
{
    const QString primary = QDir(easytierDir).filePath(QStringLiteral("remote-config.json"));
    if (QFileInfo::exists(primary)) {
        return primary;
    }
    const QString fallback = QDir(easytierDir).filePath(QStringLiteral("remote.json"));
    if (QFileInfo::exists(fallback)) {
        return fallback;
    }
    return {};
}

#ifdef _WIN32
void detectLegacyProcesses(bool* outMihomo, bool* outEasyTier)
{
    if (outMihomo) *outMihomo = false;
    if (outEasyTier) *outEasyTier = false;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snap, &entry)) {
        do {
            const QString exe = QString::fromWCharArray(entry.szExeFile);
            if (exe.compare(QStringLiteral("MihomoPlugin.exe"), Qt::CaseInsensitive) == 0) {
                if (outMihomo) *outMihomo = true;
            } else if (exe.compare(QStringLiteral("EasyTierPlugin.exe"), Qt::CaseInsensitive) == 0) {
                if (outEasyTier) *outEasyTier = true;
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
}
#endif

} // namespace

QVariantMap LegacyDataDetection::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("mihomoDataFound"), mihomoDataFound},
        {QStringLiteral("easytierDataFound"), easytierDataFound},
        {QStringLiteral("mihomoDataDir"), mihomoDataDir},
        {QStringLiteral("easytierDataDir"), easytierDataDir},
        {QStringLiteral("mihomoProfileCount"), mihomoProfileCount},
        {QStringLiteral("mihomoAnchorCount"), mihomoAnchorCount},
        {QStringLiteral("easytierNetworkCount"), easytierNetworkCount},
        {QStringLiteral("hasRemoteConfig"), hasRemoteConfig},
        {QStringLiteral("hasAutoBypassConfig"), hasAutoBypassConfig},
        {QStringLiteral("legacyMihomoProcessRunning"), legacyMihomoProcessRunning},
        {QStringLiteral("legacyEasyTierProcessRunning"), legacyEasyTierProcessRunning},
        {QStringLiteral("alreadyMigrated"), alreadyMigrated},
        {QStringLiteral("anyLegacyFound"), mihomoDataFound || easytierDataFound},
        {QStringLiteral("anyProcessRunning"), legacyMihomoProcessRunning || legacyEasyTierProcessRunning},
        {QStringLiteral("totalLegacyItems"), mihomoProfileCount + easytierNetworkCount},
        {QStringLiteral("summary"), summary},
    };
}

QVariantMap MigrationReport::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("ok"), ok},
        {QStringLiteral("anythingMigrated"), anythingMigrated},
        {QStringLiteral("importedProfiles"), importedProfiles},
        {QStringLiteral("importedNetworks"), importedNetworks},
        {QStringLiteral("importedAnchors"), importedAnchors},
        {QStringLiteral("mergedTrustedMacs"), mergedTrustedMacs},
        {QStringLiteral("mergedTrustedSsids"), mergedTrustedSsids},
        {QStringLiteral("importedRemoteConfig"), importedRemoteConfig},
        {QStringLiteral("importedProxySettings"), importedProxySettings},
        {QStringLiteral("warnings"), warnings},
        {QStringLiteral("summary"), summary},
    };
}

LegacyDataDetection MigrationHelper::detect(const QString& dataDir, bool checkProcesses)
{
    LegacyDataDetection det;
    const QString cleaned = QDir::cleanPath(dataDir.trimmed());
    if (cleaned.isEmpty()) {
        det.summary = QStringLiteral("未指定数据目录");
        return det;
    }

    const QDir parentDir = QFileInfo(cleaned).dir();
    det.mihomoDataDir = parentDir.filePath(QStringLiteral("libo0118.mihomo.data"));
    det.easytierDataDir = parentDir.filePath(QStringLiteral("libo0118.easytier.data"));

    // 1. Inspect legacy Mihomo plugin directory
    if (QDir(det.mihomoDataDir).exists()) {
        const QString profPath = QDir(det.mihomoDataDir).filePath(QStringLiteral("profiles.json"));
        const QString adaptPath = QDir(det.mihomoDataDir).filePath(QStringLiteral("adaptive.json"));
        const QString settingsPath = QDir(det.mihomoDataDir).filePath(QStringLiteral("settings.json"));
        det.mihomoProfileCount = countJsonList(profPath, QStringLiteral("profiles"));
        det.mihomoAnchorCount = countJsonList(adaptPath, QStringLiteral("sideRouters"));
        det.mihomoDataFound = QFileInfo::exists(profPath)
            || QFileInfo::exists(adaptPath)
            || QFileInfo::exists(settingsPath);
    }

    // 2. Inspect legacy EasyTier plugin directory
    if (QDir(det.easytierDataDir).exists()) {
        const QString netPath = QDir(det.easytierDataDir).filePath(QStringLiteral("networks.json"));
        const QString remotePath = resolveLegacyRemotePath(det.easytierDataDir);
        const QString bypassPath = QDir(det.easytierDataDir).filePath(QStringLiteral("auto-bypass.json"));
        det.easytierNetworkCount = countJsonList(netPath, QStringLiteral("networks"));
        det.hasRemoteConfig = !remotePath.isEmpty();
        det.hasAutoBypassConfig = QFileInfo::exists(bypassPath);
        det.easytierDataFound = QFileInfo::exists(netPath) || det.hasRemoteConfig || det.hasAutoBypassConfig;
    }

    det.alreadyMigrated = QFileInfo::exists(QDir(cleaned).filePath(QStringLiteral(".migrated_v1")));

    // 3. Optional process conflict scan (strictly opt-in to keep hot paths zero-cost)
    if (checkProcesses) {
#ifdef _WIN32
        detectLegacyProcesses(&det.legacyMihomoProcessRunning, &det.legacyEasyTierProcessRunning);
#endif
    }

    QStringList parts;
    if (det.mihomoDataFound) {
        parts.append(QStringLiteral("代理插件（%1 订阅 / %2 锚点）")
            .arg(det.mihomoProfileCount)
            .arg(det.mihomoAnchorCount));
    }
    if (det.easytierDataFound) {
        parts.append(QStringLiteral("组网插件（%1 实例）").arg(det.easytierNetworkCount));
    }
    if (parts.isEmpty()) {
        det.summary = QStringLiteral("未检测到旧版独立插件数据");
    } else {
        det.summary = QStringLiteral("检测到旧版数据：") + parts.join(QStringLiteral("、"));
    }
    return det;
}

MigrationReport MigrationHelper::migrate(const QString& dataDir, bool overwriteExisting)
{
    MigrationReport rep;
    const QString cleaned = QDir::cleanPath(dataDir.trimmed());
    if (cleaned.isEmpty()) {
        rep.warnings.append(QStringLiteral("目标数据目录为空"));
        rep.summary = QStringLiteral("迁移失败：目标数据目录为空");
        return rep;
    }

    QDir().mkpath(cleaned);
    QDir().mkpath(QDir(cleaned).filePath(QStringLiteral("profiles")));

    const LegacyDataDetection det = detect(cleaned, false);
    if (!det.mihomoDataFound && !det.easytierDataFound) {
        rep.ok = true;
        rep.anythingMigrated = false;
        rep.summary = QStringLiteral("未找到可迁移的旧版插件数据");
        return rep;
    }

    // Load or initialize unified scene settings
    const QString scenePath = QDir(cleaned).filePath(QStringLiteral("scene.json"));
    UnifiedSceneSettings scene = UnifiedSceneSettings::defaults();
    if (!overwriteExisting) {
        QJsonDocument existingSceneDoc;
        if (readJsonDocument(scenePath, &existingSceneDoc) && existingSceneDoc.isObject()) {
            scene = UnifiedSceneSettings::fromJson(existingSceneDoc.object());
        }
    }

    QSet<QString> seenMacs;
    for (const QString& m : scene.trustedGatewayMacs) {
        seenMacs.insert(normalizeMacKey(m));
    }
    QSet<QString> seenSsids;
    for (const QString& s : scene.trustedSsids) {
        seenSsids.insert(s.trimmed().toLower());
    }
    QSet<QString> seenExtras;
    for (const QString& t : scene.extraProbeTargets) {
        seenExtras.insert(t.trimmed().toLower());
    }

    auto mergeTrustedMac = [&](const QString& rawMac) {
        const QString nm = normalizeMacKey(rawMac);
        if (!nm.isEmpty() && !seenMacs.contains(nm)) {
            seenMacs.insert(nm);
            scene.trustedGatewayMacs.append(nm);
            ++rep.mergedTrustedMacs;
        }
    };

    auto mergeTrustedSsid = [&](const QString& rawSsid) {
        const QString trimmed = rawSsid.trimmed();
        const QString key = trimmed.toLower();
        if (!key.isEmpty() && !seenSsids.contains(key)) {
            seenSsids.insert(key);
            scene.trustedSsids.append(trimmed);
            ++rep.mergedTrustedSsids;
        }
    };

    auto mergeExtraTarget = [&](const QString& rawTarget) {
        const QString trimmed = rawTarget.trimmed();
        const QString key = trimmed.toLower();
        if (!key.isEmpty() && !seenExtras.contains(key)) {
            seenExtras.insert(key);
            scene.extraProbeTargets.append(trimmed);
        }
    };

    // -------------------------------------------------------------------------
    // 1. Migrate Mihomo profiles + YAML + adaptive.json (including apiSecret)
    // -------------------------------------------------------------------------
    if (det.mihomoDataFound) {
        // 1a. Copy profiles/*.yaml and *.yml
        const QDir srcProfilesDir(QDir(det.mihomoDataDir).filePath(QStringLiteral("profiles")));
        if (srcProfilesDir.exists()) {
            const QFileInfoList yamlFiles = srcProfilesDir.entryInfoList(
                QStringList{QStringLiteral("*.yaml"), QStringLiteral("*.yml")},
                QDir::Files | QDir::Readable);
            for (const QFileInfo& fi : yamlFiles) {
                const QString dstYaml = QDir(cleaned).filePath(QStringLiteral("profiles/") + fi.fileName());
                copyFileSafe(fi.absoluteFilePath(), dstYaml, overwriteExisting);
            }
        }

        // 1a-2. Copy pre-downloaded GeoIP / GeoSite / ASN databases to prevent cold-start timeout
        const QDir srcRuntimeDir(QDir(det.mihomoDataDir).filePath(QStringLiteral("runtime")));
        if (srcRuntimeDir.exists()) {
            const QString dstRuntimePath = QDir(cleaned).filePath(QStringLiteral("runtime"));
            QDir().mkpath(dstRuntimePath);
            const QFileInfoList geoFiles = srcRuntimeDir.entryInfoList(
                QStringList{QStringLiteral("*.metadb"), QStringLiteral("*.mmdb"), QStringLiteral("*.dat")},
                QDir::Files | QDir::Readable);
            for (const QFileInfo& fi : geoFiles) {
                if (fi.size() > 16384) {
                    const QString dstGeo = QDir(dstRuntimePath).filePath(fi.fileName());
                    copyFileSafe(fi.absoluteFilePath(), dstGeo, overwriteExisting);
                }
            }
        }

        // 1b. Merge profiles.json
        const QString srcProfilesJson = QDir(det.mihomoDataDir).filePath(QStringLiteral("profiles.json"));
        const QString dstProfilesJson = QDir(cleaned).filePath(QStringLiteral("profiles.json"));
        QJsonDocument srcProfDoc;
        if (readJsonDocument(srcProfilesJson, &srcProfDoc)) {
            const QJsonArray srcArr = srcProfDoc.isObject()
                ? srcProfDoc.object().value(QStringLiteral("profiles")).toArray()
                : srcProfDoc.array();
            const QList<mh::ProfileEntry> srcProfiles = mh::profilesFromJsonArray(srcArr);

            QList<mh::ProfileEntry> mergedProfiles;
            QSet<QString> existingIds;
            if (!overwriteExisting) {
                QJsonDocument dstProfDoc;
                if (readJsonDocument(dstProfilesJson, &dstProfDoc) && dstProfDoc.isObject()) {
                    mergedProfiles = mh::profilesFromJsonArray(
                        dstProfDoc.object().value(QStringLiteral("profiles")).toArray());
                    for (const mh::ProfileEntry& p : mergedProfiles) {
                        existingIds.insert(p.id);
                    }
                }
            }
            for (const mh::ProfileEntry& p : srcProfiles) {
                if (overwriteExisting || !existingIds.contains(p.id)) {
                    mergedProfiles.append(p);
                    existingIds.insert(p.id);
                    ++rep.importedProfiles;
                }
            }
            if (rep.importedProfiles > 0 || overwriteExisting) {
                const QJsonObject outObj{
                    {QStringLiteral("version"), 1},
                    {QStringLiteral("profiles"), mh::profilesToJsonArray(mergedProfiles)},
                };
                if (!writeJsonAtomic(dstProfilesJson, QJsonDocument(outObj))) {
                    rep.warnings.append(QStringLiteral("写入 profiles.json 失败"));
                }
            }
        }

        // 1c. Read adaptive.json: preserve proxy settings & merge anchors/secrets/trust rules
        const QString srcAdaptivePath = QDir(det.mihomoDataDir).filePath(QStringLiteral("adaptive.json"));
        const QString dstAdaptivePath = QDir(cleaned).filePath(QStringLiteral("adaptive.json"));
        QJsonDocument srcAdaptDoc;
        if (readJsonDocument(srcAdaptivePath, &srcAdaptDoc) && srcAdaptDoc.isObject()) {
            const mh::AdaptiveSettings oldAdapt = mh::AdaptiveSettings::fromJson(srcAdaptDoc.object());

            if (overwriteExisting || !QFileInfo::exists(dstAdaptivePath)) {
                if (writeJsonAtomic(dstAdaptivePath, QJsonDocument(oldAdapt.toJson()))) {
                    rep.importedProxySettings = true;
                }
            }

            if (oldAdapt.l2Action == QStringLiteral("system_proxy")) {
                scene.l2RelayMode = QStringLiteral("system_proxy");
            }

            for (const mh::SideRouterAnchor& srcAnchor : oldAdapt.sideRouters) {
                if (srcAnchor.host.trimmed().isEmpty()) {
                    continue;
                }
                bool updated = false;
                for (mh::SideRouterAnchor& dstAnchor : scene.anchors) {
                    if (dstAnchor.host.trimmed().compare(srcAnchor.host.trimmed(), Qt::CaseInsensitive) == 0) {
                        if (overwriteExisting || dstAnchor.apiSecret.trimmed().isEmpty()) {
                            dstAnchor.apiSecret = srcAnchor.apiSecret;
                        }
                        if (!srcAnchor.name.trimmed().isEmpty()) {
                            dstAnchor.name = srcAnchor.name;
                        }
                        if (srcAnchor.proxyPort > 0) dstAnchor.proxyPort = srcAnchor.proxyPort;
                        if (srcAnchor.apiPort > 0) dstAnchor.apiPort = srcAnchor.apiPort;
                        if (!srcAnchor.gatewayMac.trimmed().isEmpty()) dstAnchor.gatewayMac = srcAnchor.gatewayMac;
                        if (!srcAnchor.ssid.trimmed().isEmpty()) dstAnchor.ssid = srcAnchor.ssid;
                        dstAnchor.enabled = srcAnchor.enabled;
                        updated = true;
                        ++rep.importedAnchors;
                        break;
                    }
                }
                if (!updated) {
                    scene.anchors.append(srcAnchor);
                    ++rep.importedAnchors;
                }
            }

            for (const QString& m : oldAdapt.trustedGatewayMacs) mergeTrustedMac(m);
            for (const QString& s : oldAdapt.trustedSsids) mergeTrustedSsid(s);
        }
    }

    // -------------------------------------------------------------------------
    // 2. Migrate EasyTier networks.json + remote-config.json + auto-bypass.json
    // -------------------------------------------------------------------------
    if (det.easytierDataFound) {
        // 2a. Merge networks.json
        const QString srcNetPath = QDir(det.easytierDataDir).filePath(QStringLiteral("networks.json"));
        const QString dstNetPath = QDir(cleaned).filePath(QStringLiteral("networks.json"));
        QJsonDocument srcNetDoc;
        if (readJsonDocument(srcNetPath, &srcNetDoc)) {
            const QJsonArray srcArr = srcNetDoc.isObject()
                ? srcNetDoc.object().value(QStringLiteral("networks")).toArray()
                : srcNetDoc.array();
            const QList<et::NetworkProfile> srcNets = et::profilesFromJsonArray(srcArr);

            QList<et::NetworkProfile> mergedNets;
            QSet<QString> existingIds;
            QSet<QString> existingNames;
            if (!overwriteExisting) {
                QJsonDocument dstNetDoc;
                if (readJsonDocument(dstNetPath, &dstNetDoc) && dstNetDoc.isObject()) {
                    mergedNets = et::profilesFromJsonArray(
                        dstNetDoc.object().value(QStringLiteral("networks")).toArray());
                    for (const et::NetworkProfile& n : mergedNets) {
                        existingIds.insert(n.instanceId);
                        existingNames.insert(n.instanceName.trimmed().toLower());
                    }
                }
            }
            for (const et::NetworkProfile& n : srcNets) {
                const bool dup = existingIds.contains(n.instanceId)
                    || (!n.instanceName.trimmed().isEmpty()
                        && existingNames.contains(n.instanceName.trimmed().toLower()));
                if (overwriteExisting || !dup) {
                    mergedNets.append(n);
                    existingIds.insert(n.instanceId);
                    existingNames.insert(n.instanceName.trimmed().toLower());
                    ++rep.importedNetworks;
                }
            }
            if (rep.importedNetworks > 0 || overwriteExisting) {
                const QJsonObject outObj{
                    {QStringLiteral("version"), 1},
                    {QStringLiteral("networks"), et::profilesToJsonArray(mergedNets)},
                };
                if (!writeJsonAtomic(dstNetPath, QJsonDocument(outObj))) {
                    rep.warnings.append(QStringLiteral("写入 networks.json 失败"));
                }
            }
        }

        // 2b. Copy remote-config.json (also mirroring to remote.json for compatibility)
        const QString srcRemote = resolveLegacyRemotePath(det.easytierDataDir);
        if (!srcRemote.isEmpty()) {
            const QString dstRemotePrimary = QDir(cleaned).filePath(QStringLiteral("remote-config.json"));
            const QString dstRemoteCompat = QDir(cleaned).filePath(QStringLiteral("remote.json"));
            const bool copiedA = copyFileSafe(srcRemote, dstRemotePrimary, overwriteExisting);
            const bool copiedB = copyFileSafe(srcRemote, dstRemoteCompat, overwriteExisting);
            if (copiedA || copiedB) {
                rep.importedRemoteConfig = true;
            }
        }

        // 2c. Merge auto-bypass.json trust rules & extra probe targets
        const QString srcBypass = QDir(det.easytierDataDir).filePath(QStringLiteral("auto-bypass.json"));
        QJsonDocument bypassDoc;
        if (readJsonDocument(srcBypass, &bypassDoc) && bypassDoc.isObject()) {
            const QJsonObject bo = bypassDoc.object();
            for (const QJsonValue& v : bo.value(QStringLiteral("trustedGatewayMacs")).toArray()) {
                mergeTrustedMac(v.toString());
            }
            for (const QJsonValue& v : bo.value(QStringLiteral("trustedSsids")).toArray()) {
                mergeTrustedSsid(v.toString());
            }
            for (const QJsonValue& v : bo.value(QStringLiteral("probeTargets")).toArray()) {
                mergeExtraTarget(v.toString());
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Persist merged unified scene.json & migration marker
    // -------------------------------------------------------------------------
    const bool sceneChanged = (rep.importedAnchors > 0
        || rep.mergedTrustedMacs > 0
        || rep.mergedTrustedSsids > 0
        || !QFileInfo::exists(scenePath)
        || overwriteExisting);
    if (sceneChanged) {
        if (!writeJsonAtomic(scenePath, QJsonDocument(scene.toJson()))) {
            rep.warnings.append(QStringLiteral("写入 scene.json 失败"));
        }
    }

    rep.anythingMigrated = (rep.importedProfiles > 0
        || rep.importedNetworks > 0
        || rep.importedAnchors > 0
        || rep.mergedTrustedMacs > 0
        || rep.mergedTrustedSsids > 0
        || rep.importedRemoteConfig
        || rep.importedProxySettings);
    rep.ok = rep.warnings.isEmpty();

    if (rep.ok) {
        const QJsonObject marker{
            {QStringLiteral("migratedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
            {QStringLiteral("importedProfiles"), rep.importedProfiles},
            {QStringLiteral("importedNetworks"), rep.importedNetworks},
            {QStringLiteral("importedAnchors"), rep.importedAnchors},
        };
        writeJsonAtomic(QDir(cleaned).filePath(QStringLiteral(".migrated_v1")), QJsonDocument(marker));
    }

    if (rep.anythingMigrated) {
        rep.summary = QStringLiteral("迁移完成：导入 %1 个订阅、%2 个组网实例、%3 个旁路由锚点，合并 %4 条信任规则")
            .arg(rep.importedProfiles)
            .arg(rep.importedNetworks)
            .arg(rep.importedAnchors)
            .arg(rep.mergedTrustedMacs + rep.mergedTrustedSsids);
    } else {
        rep.summary = QStringLiteral("数据已存在，未重复覆盖");
    }

    return rep;
}

} // namespace net
