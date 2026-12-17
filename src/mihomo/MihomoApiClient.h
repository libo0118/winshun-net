#pragma once

#include "mihomo/MihomoModels.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include <mutex>

namespace mh {

struct SubscriptionFetchResult {
    bool ok = false;
    QString yamlContent;
    SubscriptionUsage usage;
    QString suggestedName;
    QString error;
};

struct ProxySnapshotResult {
    bool ok = false;
    int statusCode = 0;
    QList<ProxyGroupInfo> groups;
    QString error;
};

struct ConnectionsSnapshotResult {
    bool ok = false;
    int statusCode = 0;
    quint64 totalUploadBytes = 0;
    quint64 totalDownloadBytes = 0;
    QList<ConnectionItem> connections;
    QStringList observedMeshOuterIps;
    QString error;
};

class MihomoApiClient {
public:
    MihomoApiClient() = default;
    ~MihomoApiClient();
    MihomoApiClient(const MihomoApiClient&) = delete;
    MihomoApiClient& operator=(const MihomoApiClient&) = delete;

    void configure(const QString& host, int port, const QString& secret);
    QString host() const;
    int port() const;

    bool getVersion(QString* outVersion, QString* outError = nullptr) const;
    bool getMode(QString* outMode, QString* outError = nullptr) const;
    bool patchConfig(const QJsonObject& patch, QString* outError = nullptr) const;
    bool getTrafficOnce(quint64* outUpPerSec, quint64* outDownPerSec, QString* outError = nullptr) const;
    ProxySnapshotResult getProxies() const;
    bool selectProxy(const QString& groupName, const QString& nodeName, QString* outError = nullptr) const;
    int testProxyDelay(const QString& nodeName, const QString& testUrl, int timeoutMs, QString* outError = nullptr) const;
    QMap<QString, int> testGroupDelay(const QString& groupName, const QString& testUrl, int timeoutMs, QString* outError = nullptr) const;
    ConnectionsSnapshotResult getConnections() const;
    bool closeAllConnections(QString* outError = nullptr) const;
    bool closeConnection(const QString& connId, QString* outError = nullptr) const;

    static SubscriptionFetchResult downloadSubscription(
        const QString& url,
        const QString& proxyServer = {},
        int timeoutMs = 15000);

    static int probeHttpsEndpointLatency(
        const QString& url,
        const QString& proxyServer = {},
        int timeoutMs = 3500);

private:
    struct EndpointSnapshot {
        QString host;
        int port = 19090;
        QString secret;
    };
    EndpointSnapshot snapshotEndpoint() const;
    void* ensureDirectSession() const;

    mutable std::mutex m_mutex;
    mutable void* m_directSession = nullptr;
    QString m_host = QStringLiteral("127.0.0.1");
    int m_port = 19090;
    QString m_secret;
};

} // namespace mh
