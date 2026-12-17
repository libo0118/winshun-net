#pragma once

#include "easytier/EasyTierModels.h"

#include <QMap>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <functional>
#include <memory>

namespace net {

class EasyTierWorkerClient {
public:
    explicit EasyTierWorkerClient(QString pluginDir);
    ~EasyTierWorkerClient();

    EasyTierWorkerClient(const EasyTierWorkerClient&) = delete;
    EasyTierWorkerClient& operator=(const EasyTierWorkerClient&) = delete;
    EasyTierWorkerClient(EasyTierWorkerClient&&) = delete;
    EasyTierWorkerClient& operator=(EasyTierWorkerClient&&) = delete;

    // Lazy process start; constructor never spawns EasyTierWorker.exe.
    bool ensureRunning(QString* outError = nullptr);

    // Gracefully requests shutdown (waits up to 2500ms) then terminates to free memory to 0 MB.
    void stopWorker();

    bool isWorkerRunning() const;
    qint64 workerPid() const;
    double workerMemoryMb() const;
    bool ffiLoaded() const;
    QString loadError() const;

    bool ping(QString* outError = nullptr);

    bool parseConfig(const QString& toml, QString* outError = nullptr);
    bool runNetworkInstance(const QString& toml, QString* outError = nullptr);
    bool retainNetworkInstances(const QStringList& instanceNames, QString* outError = nullptr);
    bool deleteNetworkInstances(const QStringList& instanceNames, QString* outError = nullptr);

    QMap<QString, QString> listInstances(QString* outError = nullptr);
    QMap<QString, QString> collectNetworkInfosJson(QString* outError = nullptr);

    et::VpnPortalSummary fetchVpnPortalInfo(const QString& instanceName, QString* outError = nullptr);

    bool startConfigServerClient(const QString& url,
                                 const QString& hostname,
                                 const QString& machineId,
                                 bool secureMode,
                                 std::function<void(const QString&)> onEvent = {},
                                 QString* outError = nullptr);
    bool stopConfigServerClient(QString* outError = nullptr);
    bool isConfigServerConnected() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace net
