#pragma once

#include "easytier/EasyTierModels.h"

#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace et {

class EasyTierFfiBridge {
public:
    EasyTierFfiBridge();
    ~EasyTierFfiBridge();

    EasyTierFfiBridge(const EasyTierFfiBridge&) = delete;
    EasyTierFfiBridge& operator=(const EasyTierFfiBridge&) = delete;
    EasyTierFfiBridge(EasyTierFfiBridge&&) = delete;
    EasyTierFfiBridge& operator=(EasyTierFfiBridge&&) = delete;

    bool load(const QString& pluginDir, QString* outError = nullptr);
    bool isLoaded() const;
    QString loadError() const;

    bool parseConfig(const QString& toml, QString* outError = nullptr);
    bool runNetworkInstance(const QString& toml, QString* outError = nullptr);
    bool retainNetworkInstances(const QStringList& instanceNames, QString* outError = nullptr);
    bool deleteNetworkInstances(const QStringList& instanceNames, QString* outError = nullptr);

    QMap<QString, QString> listInstances(QString* outError = nullptr);
    QMap<QString, QString> collectNetworkInfosJson(QString* outError = nullptr);

    bool callJsonRpc(const QString& serviceName,
                     const QString& methodName,
                     const QString& domainName,
                     const QString& payloadJson,
                     QString* outResponseJson,
                     QString* outError = nullptr);

    VpnPortalSummary fetchVpnPortalInfo(const QString& instanceName, QString* outError = nullptr);

    bool startConfigServerClient(const QString& url,
                                 const QString& hostname,
                                 const QString& machineId,
                                 bool secureMode,
                                 std::function<void(const QString&)> onEvent,
                                 QString* outError = nullptr);
    bool stopConfigServerClient(QString* outError = nullptr);
    bool isConfigServerConnected() const;

    void shutdownAll();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace et
