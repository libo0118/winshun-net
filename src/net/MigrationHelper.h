#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace net {

struct LegacyDataDetection {
    bool mihomoDataFound = false;
    bool easytierDataFound = false;
    QString mihomoDataDir;
    QString easytierDataDir;
    int mihomoProfileCount = 0;
    int mihomoAnchorCount = 0;
    int easytierNetworkCount = 0;
    bool hasRemoteConfig = false;
    bool hasAutoBypassConfig = false;
    bool legacyMihomoProcessRunning = false;
    bool legacyEasyTierProcessRunning = false;
    bool alreadyMigrated = false;
    QString summary;

    QVariantMap toVariantMap() const;
};

struct MigrationReport {
    bool ok = false;
    bool anythingMigrated = false;
    int importedProfiles = 0;
    int importedNetworks = 0;
    int importedAnchors = 0;
    int mergedTrustedMacs = 0;
    int mergedTrustedSsids = 0;
    bool importedRemoteConfig = false;
    bool importedProxySettings = false;
    QStringList warnings;
    QString summary;

    QVariantMap toVariantMap() const;
};

class MigrationHelper {
public:
    static LegacyDataDetection detect(const QString& dataDir, bool checkProcesses = false);
    static MigrationReport migrate(const QString& dataDir, bool overwriteExisting = false);
};

} // namespace net
