#include "net/NetController.h"

#include "net/Protocol.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <QUuid>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <vector>

namespace net {
namespace {

QString pickOpenTomlDialog()
{
    std::vector<wchar_t> fileBuf(4096, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"EasyTier TOML (*.toml)\0*.toml\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrTitle = L"导入 EasyTier TOML 配置";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (::GetOpenFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf.data());
    }
    return {};
}

QString pickSaveTomlDialog(const QString& suggestedName)
{
    std::vector<wchar_t> fileBuf(4096, L'\0');
    const QString initial = suggestedName.trimmed().isEmpty()
        ? QStringLiteral("easytier.toml")
        : (suggestedName.endsWith(QLatin1String(".toml"), Qt::CaseInsensitive)
            ? suggestedName
            : suggestedName + QStringLiteral(".toml"));
    const std::wstring initW = initial.toStdWString();
    const std::size_t copyLen = std::min<std::size_t>(initW.size(), fileBuf.size() - 1);
    std::copy_n(initW.data(), copyLen, fileBuf.data());

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"EasyTier TOML (*.toml)\0*.toml\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrDefExt = L"toml";
    ofn.lpstrTitle = L"导出 EasyTier TOML 配置";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (::GetSaveFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf.data());
    }
    return {};
}

bool isP2pPeer(const et::PeerRuntimeInfo& peer)
{
    if (peer.isSelf || peer.isPublicServer) {
        return false;
    }
    const QString rt = peer.routeType.toLower();
    if (rt.contains(QLatin1String("relay"))
        || peer.routeType.contains(QStringLiteral("中继"))
        || peer.routeType.contains(QStringLiteral("中转"))) {
        return false;
    }
    return peer.cost == 1 || rt.contains(QLatin1String("p2p")) || peer.routeType.contains(QStringLiteral("直连"));
}

} // namespace

QString NetController::meshCoreVersion() const
{
    const et::NetworkRuntimeInfo* rt = runtimeForSelectedNetwork();
    if (rt && !rt->version.trimmed().isEmpty()) {
        return rt->version;
    }
    for (auto it = m_meshRuntimes.constBegin(); it != m_meshRuntimes.constEnd(); ++it) {
        if (!it.value().version.trimmed().isEmpty()) {
            return it.value().version;
        }
    }
    return QStringLiteral("EasyTier");
}

int NetController::findNetworkIndexById(const QString& instanceId) const
{
    for (int i = 0; i < m_networks.size(); ++i) {
        if (m_networks.at(i).instanceId == instanceId) {
            return i;
        }
    }
    return -1;
}

int NetController::findNetworkIndexByName(const QString& instanceName, const QString& excludeId) const
{
    for (int i = 0; i < m_networks.size(); ++i) {
        const et::NetworkProfile& p = m_networks.at(i);
        if (!excludeId.isEmpty() && p.instanceId == excludeId) {
            continue;
        }
        if (p.instanceName.compare(instanceName, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

QString NetController::makeUniqueInstanceName(const QString& baseName, const QString& excludeId) const
{
    const QString clean = baseName.trimmed().isEmpty() ? QStringLiteral("default") : baseName.trimmed();
    if (findNetworkIndexByName(clean, excludeId) < 0) {
        return clean;
    }
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = QStringLiteral("%1-%2").arg(clean).arg(i);
        if (findNetworkIndexByName(candidate, excludeId) < 0) {
            return candidate;
        }
    }
    return clean + QStringLiteral("-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(4);
}

const et::NetworkRuntimeInfo* NetController::runtimeForNetwork(const et::NetworkProfile& profile) const
{
    auto it = m_meshRuntimes.constFind(profile.instanceName);
    if (it != m_meshRuntimes.constEnd()) {
        return &it.value();
    }
    it = m_meshRuntimes.constFind(profile.instanceId);
    if (it != m_meshRuntimes.constEnd()) {
        return &it.value();
    }
    return nullptr;
}

const et::NetworkRuntimeInfo* NetController::runtimeForSelectedNetwork() const
{
    const int idx = findNetworkIndexById(m_selectedInstanceId);
    if (idx >= 0) {
        return runtimeForNetwork(m_networks.at(idx));
    }
    if (!m_meshRuntimes.isEmpty()) {
        const auto it = m_meshRuntimes.constFind(m_selectedInstanceId);
        if (it != m_meshRuntimes.constEnd()) {
            return &it.value();
        }
        return &m_meshRuntimes.constBegin().value();
    }
    return nullptr;
}

bool NetController::isNetworkRunning(const et::NetworkProfile& profile) const
{
    const et::NetworkRuntimeInfo* rt = runtimeForNetwork(profile);
    return rt && rt->running;
}

QString NetController::meshDisplayName() const
{
    if (m_remoteMode && !m_remoteConfig.serverUrl.trimmed().isEmpty()) {
        QString label = m_remoteConfig.hostname.trimmed();
        if (label.isEmpty()) {
            const QUrl u(m_remoteConfig.serverUrl.trimmed());
            label = u.host().trimmed();
        }
        if (label.isEmpty()) {
            label = m_remoteConfig.serverUrl.trimmed();
        }
        return QStringLiteral("远程托管 · %1").arg(label);
    }
    const int idx = findNetworkIndexById(m_selectedInstanceId);
    if (idx >= 0 && !m_networks.at(idx).instanceName.trimmed().isEmpty()) {
        return m_networks.at(idx).instanceName;
    }
    if (!m_networks.isEmpty() && !m_networks.first().instanceName.trimmed().isEmpty()) {
        return m_networks.first().instanceName;
    }
    return QStringLiteral("未配置组网");
}

QString NetController::meshConfigSummary() const
{
    if (m_remoteMode && !m_remoteConfig.serverUrl.trimmed().isEmpty()) {
        return QStringLiteral("远程配置服务器 · 外出自动连");
    }
    if (!m_networks.isEmpty()) {
        return QStringLiteral("%1 个组网实例").arg(m_networks.size());
    }
    return QStringLiteral("尚未添加组网实例");
}

QVariantMap NetController::selectedProfile() const
{
    const int idx = findNetworkIndexById(m_selectedInstanceId);
    if (idx >= 0) {
        return m_networks.at(idx).toVariantMap();
    }
    return et::defaultProfile().toVariantMap();
}

QVariantMap NetController::selectedRuntime() const
{
    if (const et::NetworkRuntimeInfo* rt = runtimeForSelectedNetwork()) {
        return rt->toVariantMap();
    }
    et::NetworkRuntimeInfo empty;
    return empty.toVariantMap();
}

void NetController::rebuildNetworkModel()
{
    QList<et::NetworkListItem> items;
    items.reserve(m_networks.size() + m_meshRuntimes.size());

    int runningCount = 0;
    QSet<QString> seenNames;

    for (const et::NetworkProfile& p : m_networks) {
        const et::NetworkRuntimeInfo* rt = runtimeForNetwork(p);
        et::NetworkListItem item;
        item.instanceId = p.instanceId;
        item.instanceName = p.instanceName;
        item.networkName = p.networkName;
        item.virtualIp = (rt && !rt->virtualIpv4.isEmpty()) ? rt->virtualIpv4 : p.ipv4;
        item.running = rt && rt->running;
        item.desiredEnabled = p.desiredEnabled;
        item.hasError = rt && !rt->errorMsg.trimmed().isEmpty();
        item.errorMsg = rt ? rt->errorMsg : QString();
        item.peerCount = rt ? static_cast<int>(rt->peers.size()) : 0;
        item.devName = rt ? rt->devName : p.devName;
        item.isSelected = (p.instanceId == m_selectedInstanceId);
        item.rawTomlMode = p.rawTomlMode;
        item.networkingMethod = p.networkingMethod;
        item.isRemoteManaged = false;
        if (item.running) {
            ++runningCount;
        }
        seenNames.insert(p.instanceName);
        items.append(std::move(item));
    }

    // Remote-managed instances not present in local m_networks
    for (auto it = m_meshRuntimes.constBegin(); it != m_meshRuntimes.constEnd(); ++it) {
        if (seenNames.contains(it.key())) {
            continue;
        }
        const et::NetworkRuntimeInfo& rt = it.value();
        et::NetworkListItem item;
        item.instanceId = it.key();
        item.instanceName = rt.instanceName.isEmpty() ? it.key() : rt.instanceName;
        item.networkName = item.instanceName;
        item.virtualIp = rt.virtualIpv4;
        item.running = rt.running;
        item.desiredEnabled = rt.running;
        item.hasError = !rt.errorMsg.trimmed().isEmpty();
        item.errorMsg = rt.errorMsg;
        item.peerCount = static_cast<int>(rt.peers.size());
        item.devName = rt.devName;
        item.isSelected = (item.instanceId == m_selectedInstanceId);
        item.isRemoteManaged = true;
        if (item.running) {
            ++runningCount;
        }
        items.append(std::move(item));
    }

    if (m_selectedInstanceId.isEmpty() && !items.isEmpty()) {
        m_selectedInstanceId = items.first().instanceId;
        items[0].isSelected = true;
    }

    m_meshRunningCount = runningCount;
    if (m_networkModel) {
        m_networkModel->setItems(std::move(items));
    }
    emit meshListChanged();
}

void NetController::syncSelectedMeshModels()
{
    const et::NetworkRuntimeInfo* rt = runtimeForSelectedNetwork();
    int p2p = 0;
    if (rt) {
        for (const et::PeerRuntimeInfo& peer : rt->peers) {
            if (isP2pPeer(peer)) {
                ++p2p;
            }
        }
        if (m_peerModel) {
            m_peerModel->setPeers(rt->peers);
        }
        if (m_eventModel) {
            m_eventModel->setEvents(rt->events);
        }
    } else {
        if (m_peerModel) {
            m_peerModel->setPeers({});
        }
        if (m_eventModel) {
            m_eventModel->setEvents({});
        }
    }
    m_meshP2pCount = p2p;
}

void NetController::applyMeshRuntimeSnapshot(
    const QMap<QString, et::NetworkRuntimeInfo>& runtimes,
    bool workerRunning,
    qint64 workerPid,
    double workerMemMb,
    bool ffiLoaded,
    const QString& ffiErr,
    bool remoteConnected)
{
    m_meshRuntimes = runtimes;
    m_meshWorkerRunning = workerRunning;
    m_meshWorkerPid = workerPid;
    m_meshMemoryMb = workerMemMb;
    m_meshFfiLoaded = ffiLoaded;
    m_meshFfiError = ffiErr;

    if (m_remoteConnected != remoteConnected) {
        m_remoteConnected = remoteConnected;
        emit remoteStateChanged();
    }

    // Compute aggregate mesh TX/RX rate from running runtimes
    quint64 txTotal = 0;
    quint64 rxTotal = 0;
    for (auto it = m_meshRuntimes.constBegin(); it != m_meshRuntimes.constEnd(); ++it) {
        txTotal += it.value().totalTxBytes;
        rxTotal += it.value().totalRxBytes;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (!workerRunning || m_meshRuntimes.isEmpty()) {
        m_meshLastTxRate = 0;
        m_meshLastRxRate = 0;
        m_meshPrevSampleMs = 0;
        m_meshPrevTxTotal = 0;
        m_meshPrevRxTotal = 0;
    } else if (m_meshPrevSampleMs > 0 && nowMs - m_meshPrevSampleMs >= 200
        && txTotal >= m_meshPrevTxTotal && rxTotal >= m_meshPrevRxTotal) {
        const double dtSec = static_cast<double>(nowMs - m_meshPrevSampleMs) / 1000.0;
        m_meshLastTxRate = static_cast<quint64>(static_cast<double>(txTotal - m_meshPrevTxTotal) / dtSec);
        m_meshLastRxRate = static_cast<quint64>(static_cast<double>(rxTotal - m_meshPrevRxTotal) / dtSec);
        m_meshPrevTxTotal = txTotal;
        m_meshPrevRxTotal = rxTotal;
        m_meshPrevSampleMs = nowMs;
    } else {
        m_meshPrevTxTotal = txTotal;
        m_meshPrevRxTotal = rxTotal;
        m_meshPrevSampleMs = nowMs;
    }

    m_meshTxHistory.append(static_cast<double>(m_meshLastTxRate));
    m_meshRxHistory.append(static_cast<double>(m_meshLastRxRate));
    while (m_meshTxHistory.size() > 30) {
        m_meshTxHistory.removeFirst();
    }
    while (m_meshRxHistory.size() > 30) {
        m_meshRxHistory.removeFirst();
    }

    rebuildNetworkModel();
    syncSelectedMeshModels();
    syncDynamicMeshRoutesIfChanged(true);

    emit meshRuntimeChanged();
    emit telemetryChanged();
}

void NetController::startMeshInstancesOnWorker()
{
    if (!m_meshWorker) {
        return;
    }
    QString err;
    if (!m_meshWorker->ensureRunning(&err)) {
        const QString msg = err;
        QMetaObject::invokeMethod(this, [this, msg]() {
            m_meshFfiError = msg;
            m_meshWorkerRunning = false;
            emit meshRuntimeChanged();
            setStatus(QStringLiteral("启动组网子进程失败: %1").arg(msg), true);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_remoteMode && !m_remoteConfig.serverUrl.trimmed().isEmpty()) {
        startRemoteServerOnWorker(false);
        return;
    }

    const QMap<QString, QString> existing = m_meshWorker->listInstances();
    for (const et::NetworkProfile& p : m_networks) {
        if (!p.desiredEnabled) {
            continue;
        }
        if (existing.contains(p.instanceName) || existing.contains(p.instanceId)) {
            continue;
        }
        const QString toml = et::generateTomlFromProfile(p);
        QString runErr;
        if (!m_meshWorker->runNetworkInstance(toml, &runErr)) {
            const QString errMsg = QStringLiteral("启动组网实例 %1 失败: %2").arg(p.instanceName, runErr);
            QMetaObject::invokeMethod(this, [this, errMsg]() {
                appendLogLine(QStringLiteral("error"), QStringLiteral("mesh"), errMsg);
            }, Qt::QueuedConnection);
        }
    }
}

void NetController::stopMeshForStandbyOnWorker(bool notifyUser)
{
    if (!m_meshWorker) {
        return;
    }
    const bool wasRunning = m_meshWorker->isWorkerRunning();
    m_meshWorker->stopWorker();

    QMetaObject::invokeMethod(this, [this, notifyUser, wasRunning]() {
        m_meshStandby = true;
        m_meshRuntimes.clear();
        m_observedMeshOuterCidrs.clear();
        m_meshWorkerRunning = false;
        m_meshWorkerPid = 0;
        m_meshMemoryMb = 0.0;
        m_meshRunningCount = 0;
        m_meshP2pCount = 0;
        m_remoteConnected = false;
        m_meshLastTxRate = 0;
        m_meshLastRxRate = 0;
        m_meshPrevSampleMs = 0;
        rebuildNetworkModel();
        syncSelectedMeshModels();
        emit sceneChanged();
        emit meshRuntimeChanged();
        emit remoteStateChanged();
        emit telemetryChanged();
        if (notifyUser && wasRunning) {
            setStatus(QStringLiteral("已进入内网场景，组网子进程已休眠释放内存"), false);
        }
    }, Qt::QueuedConnection);
}

void NetController::startRemoteServerOnWorker(bool forceRestart)
{
    if (!m_meshWorker) {
        return;
    }
    QString err;
    if (!m_meshWorker->ensureRunning(&err)) {
        return;
    }
    const et::RemoteConfigServerSettings rc = m_remoteConfig;
    if (rc.serverUrl.trimmed().isEmpty()) {
        return;
    }

    if (!forceRestart && m_meshWorker->isConfigServerConnected()) {
        QMetaObject::invokeMethod(this, [this]() {
            if (!m_remoteConnected) {
                m_remoteConnected = true;
                emit remoteStateChanged();
            }
        }, Qt::QueuedConnection);
        return;
    }

    if (forceRestart && m_meshWorker->isConfigServerConnected()) {
        m_meshWorker->stopConfigServerClient();
    }

    QString startErr;
    bool ok = m_meshWorker->startConfigServerClient(
        rc.serverUrl.trimmed(),
        rc.hostname.trimmed(),
        rc.machineId.trimmed(),
        rc.secureMode,
        {},
        &startErr);
    if (!ok && startErr.contains(QStringLiteral("already exists"), Qt::CaseInsensitive)) {
        if (forceRestart) {
            m_meshWorker->stopConfigServerClient();
            startErr.clear();
            ok = m_meshWorker->startConfigServerClient(
                rc.serverUrl.trimmed(),
                rc.hostname.trimmed(),
                rc.machineId.trimmed(),
                rc.secureMode,
                {},
                &startErr);
        } else {
            ok = true;
            startErr.clear();
        }
    }
    QMetaObject::invokeMethod(this, [this, ok, startErr]() {
        m_remoteConnected = ok;
        emit remoteStateChanged();
        if (!ok && !startErr.isEmpty()) {
            setStatus(QStringLiteral("连接远程配置服务器失败: %1").arg(startErr), true);
        }
    }, Qt::QueuedConnection);
}

void NetController::selectNetwork(const QString& instanceId)
{
    if (m_selectedInstanceId == instanceId) {
        return;
    }
    m_selectedInstanceId = instanceId;
    saveGeneralSettings();
    if (m_networkModel) {
        m_networkModel->setSelectedInstanceId(m_selectedInstanceId);
    }
    syncSelectedMeshModels();
    emit meshSelectionChanged();
    emit meshRuntimeChanged();
}

void NetController::createNetwork()
{
    et::NetworkProfile p = et::defaultProfile(makeUniqueInstanceName(QStringLiteral("mesh")));
    p.instanceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.desiredEnabled = false;
    m_networks.append(p);
    m_selectedInstanceId = p.instanceId;
    saveNetworksToDisk();
    saveGeneralSettings();
    rebuildNetworkModel();
    syncSelectedMeshModels();
    emit meshSelectionChanged();
    setStatus(QStringLiteral("已新建组网实例: %1").arg(p.instanceName), false);
}

void NetController::duplicateNetwork(const QString& instanceId)
{
    const int idx = findNetworkIndexById(instanceId);
    if (idx < 0) {
        return;
    }
    et::NetworkProfile copy = m_networks.at(idx);
    copy.instanceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.instanceName = makeUniqueInstanceName(copy.instanceName + QStringLiteral("-copy"));
    copy.desiredEnabled = false;
    m_networks.append(copy);
    m_selectedInstanceId = copy.instanceId;
    saveNetworksToDisk();
    saveGeneralSettings();
    rebuildNetworkModel();
    syncSelectedMeshModels();
    emit meshSelectionChanged();
    setStatus(QStringLiteral("已复制组网实例: %1").arg(copy.instanceName), false);
}

void NetController::deleteNetwork(const QString& instanceId)
{
    const int idx = findNetworkIndexById(instanceId);
    if (idx < 0) {
        return;
    }
    const QString instName = m_networks.at(idx).instanceName;
    m_networks.removeAt(idx);
    if (m_selectedInstanceId == instanceId) {
        m_selectedInstanceId = m_networks.isEmpty() ? QString() : m_networks.first().instanceId;
    }
    saveNetworksToDisk();
    saveGeneralSettings();
    rebuildNetworkModel();
    syncSelectedMeshModels();
    emit meshSelectionChanged();

    const QPointer<NetController> self(this);
    enqueueTask([this, self, instName]() {
        if (m_meshWorker && m_meshWorker->isWorkerRunning()) {
            m_meshWorker->deleteNetworkInstances({instName});
            const auto remaining = m_meshWorker->listInstances();
            if (remaining.isEmpty() && !m_remoteMode) {
                m_meshWorker->stopWorker();
            }
        }
        QMetaObject::invokeMethod(this, [self, instName]() {
            if (self) {
                self->setStatus(QStringLiteral("已删除组网实例: %1").arg(instName), false);
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    });
}

bool NetController::saveNetworkProfile(const QVariantMap& map, bool restartIfRunning)
{
    et::NetworkProfile incoming = et::NetworkProfile::fromVariantMap(map);
    if (incoming.instanceId.trimmed().isEmpty()) {
        incoming.instanceId = m_selectedInstanceId.isEmpty()
            ? QUuid::createUuid().toString(QUuid::WithoutBraces)
            : m_selectedInstanceId;
    }
    incoming.instanceName = makeUniqueInstanceName(incoming.instanceName, incoming.instanceId);

    const int idx = findNetworkIndexById(incoming.instanceId);
    QString oldName;
    bool wasRunning = false;
    if (idx >= 0) {
        oldName = m_networks.at(idx).instanceName;
        wasRunning = isNetworkRunning(m_networks.at(idx));
        incoming.desiredEnabled = m_networks.at(idx).desiredEnabled;
        m_networks[idx] = incoming;
    } else {
        m_networks.append(incoming);
    }

    m_selectedInstanceId = incoming.instanceId;
    saveNetworksToDisk();
    rebuildNetworkModel();
    syncDynamicMeshRoutesIfChanged(true);
    emit meshSelectionChanged();
    emit profileSaved(true, QStringLiteral("已保存组网配置: %1").arg(incoming.instanceName));
    setStatus(QStringLiteral("已保存组网配置: %1").arg(incoming.instanceName), false);

    if (restartIfRunning && wasRunning) {
        const QString toml = et::generateTomlFromProfile(incoming);
        const QPointer<NetController> self(this);
        enqueueTask([this, self, oldName, toml]() {
            if (m_meshWorker && m_meshWorker->ensureRunning()) {
                if (!oldName.isEmpty()) {
                    m_meshWorker->deleteNetworkInstances({oldName});
                }
                QString err;
                const bool ok = m_meshWorker->runNetworkInstance(toml, &err);
                QMetaObject::invokeMethod(this, [self, ok, err]() {
                    if (!self) {
                        return;
                    }
                    if (!ok) {
                        self->setStatus(QStringLiteral("重载组网实例失败: %1").arg(err), true);
                    }
                    self->pollTelemetryAsync(false);
                }, Qt::QueuedConnection);
            }
        });
    }
    return true;
}

void NetController::toggleNetwork(const QString& instanceId, bool start)
{
    const int idx = findNetworkIndexById(instanceId);
    if (idx < 0) {
        return;
    }
    m_networks[idx].desiredEnabled = start;
    saveNetworksToDisk();

    const et::NetworkProfile profile = m_networks.at(idx);
    const QString toml = et::generateTomlFromProfile(profile);
    const QPointer<NetController> self(this);

    if (start) {
        m_meshStandby = false;
        emit sceneChanged();
    }

    enqueueTask([this, self, profile, toml, start]() {
        QString err;
        bool ok = true;
        if (start) {
            if (!m_meshWorker || !m_meshWorker->ensureRunning(&err)) {
                ok = false;
            } else {
                ok = m_meshWorker->runNetworkInstance(toml, &err);
            }
        } else {
            if (m_meshWorker && m_meshWorker->isWorkerRunning()) {
                ok = m_meshWorker->deleteNetworkInstances({profile.instanceName}, &err);
                const auto alive = m_meshWorker->listInstances();
                if (alive.isEmpty() && !m_remoteMode) {
                    m_meshWorker->stopWorker();
                }
            }
        }
        QMetaObject::invokeMethod(this, [self, ok, err, start, name = profile.instanceName]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("%1组网 %2 失败: %3")
                    .arg(start ? QStringLiteral("启动") : QStringLiteral("停止"), name, err), true);
            } else {
                self->setStatus(QStringLiteral("已%1组网 %2")
                    .arg(start ? QStringLiteral("启动") : QStringLiteral("停止"), name), false);
            }
            self->pollTelemetryAsync(false);
        }, Qt::QueuedConnection);
    });
}

void NetController::restartNetwork(const QString& instanceId)
{
    const int idx = findNetworkIndexById(instanceId);
    if (idx < 0) {
        return;
    }
    m_networks[idx].desiredEnabled = true;
    saveNetworksToDisk();
    const et::NetworkProfile profile = m_networks.at(idx);
    const QString toml = et::generateTomlFromProfile(profile);
    const QPointer<NetController> self(this);

    enqueueTask([this, self, profile, toml]() {
        QString err;
        bool ok = false;
        if (m_meshWorker && m_meshWorker->ensureRunning(&err)) {
            m_meshWorker->deleteNetworkInstances({profile.instanceName});
            ok = m_meshWorker->runNetworkInstance(toml, &err);
        }
        QMetaObject::invokeMethod(this, [self, ok, err, name = profile.instanceName]() {
            if (!self) {
                return;
            }
            if (!ok) {
                self->setStatus(QStringLiteral("重启组网 %1 失败: %2").arg(name, err), true);
            } else {
                self->setStatus(QStringLiteral("已重启组网 %1").arg(name), false);
            }
            self->pollTelemetryAsync(false);
        }, Qt::QueuedConnection);
    });
}

void NetController::startAllNetworks()
{
    m_meshStandby = false;
    emit sceneChanged();
    for (et::NetworkProfile& p : m_networks) {
        p.desiredEnabled = true;
    }
    saveNetworksToDisk();

    const QList<et::NetworkProfile> list = m_networks;
    const QPointer<NetController> self(this);
    enqueueTask([this, self, list]() {
        QString err;
        if (!m_meshWorker || !m_meshWorker->ensureRunning(&err)) {
            QMetaObject::invokeMethod(this, [self, err]() {
                if (self) {
                    self->setStatus(QStringLiteral("启动组网子进程失败: %1").arg(err), true);
                }
            }, Qt::QueuedConnection);
            return;
        }
        int started = 0;
        for (const et::NetworkProfile& p : list) {
            if (m_meshWorker->runNetworkInstance(et::generateTomlFromProfile(p))) {
                ++started;
            }
        }
        QMetaObject::invokeMethod(this, [self, started]() {
            if (self) {
                self->setStatus(QStringLiteral("已启动 %1 个组网实例").arg(started), false);
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::stopAllNetworks()
{
    for (et::NetworkProfile& p : m_networks) {
        p.desiredEnabled = false;
    }
    saveNetworksToDisk();
    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        if (m_meshWorker) {
            m_meshWorker->stopWorker();
        }
        QMetaObject::invokeMethod(this, [self]() {
            if (!self) {
                return;
            }
            self->m_meshRuntimes.clear();
            self->m_meshWorkerRunning = false;
            self->m_meshWorkerPid = 0;
            self->m_meshMemoryMb = 0.0;
            self->m_meshRunningCount = 0;
            self->m_meshP2pCount = 0;
            self->m_remoteConnected = false;
            self->rebuildNetworkModel();
            self->syncSelectedMeshModels();
            emit self->meshRuntimeChanged();
            emit self->telemetryChanged();
            self->setStatus(QStringLiteral("已停止全部组网实例并释放内存"), false);
        }, Qt::QueuedConnection);
    });
}

QVariantMap NetController::validateToml(const QString& toml)
{
    et::NetworkProfile parsed;
    QString err;
    const bool ok = et::parseProfileFromToml(toml, &parsed, &err);
    return QVariantMap{
        {QStringLiteral("ok"), ok},
        {QStringLiteral("validOk"), ok},
        {QStringLiteral("error"), err},
    };
}

QString NetController::generateTomlPreview(const QVariantMap& map)
{
    const et::NetworkProfile p = et::NetworkProfile::fromVariantMap(map);
    return et::generateTomlFromProfile(p, true);
}

QVariantMap NetController::parseTomlToProfileMap(const QString& toml)
{
    et::NetworkProfile parsed;
    QString err;
    if (!et::parseProfileFromToml(toml, &parsed, &err)) {
        return QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), err},
        };
    }
    return QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("profile"), parsed.toVariantMap()},
    };
}

void NetController::importTomlFile()
{
    setDialogOpen(true);
    const QString path = pickOpenTomlDialog();
    setDialogOpen(false);
    if (path.isEmpty()) {
        return;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStatus(QStringLiteral("无法读取 TOML 文件: %1").arg(path), true);
        return;
    }
    importTomlText(QString::fromUtf8(f.readAll()), false);
}

void NetController::exportTomlFile(const QString& toml, const QString& suggestedName)
{
    setDialogOpen(true);
    const QString path = pickSaveTomlDialog(suggestedName);
    setDialogOpen(false);
    if (path.isEmpty()) {
        return;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("导出 TOML 失败: %1").arg(path), true);
        return;
    }
    f.write(toml.toUtf8());
    f.close();
    setStatus(QStringLiteral("已导出 TOML 到 %1").arg(QFileInfo(path).fileName()), false);
}

bool NetController::importTomlText(const QString& toml, bool replaceSelected)
{
    et::NetworkProfile parsed;
    QString err;
    if (!et::parseProfileFromToml(toml, &parsed, &err)) {
        setStatus(QStringLiteral("解析 TOML 失败: %1").arg(err), true);
        return false;
    }
    parsed.rawToml = toml;

    if (replaceSelected) {
        const int idx = findNetworkIndexById(m_selectedInstanceId);
        if (idx >= 0) {
            parsed.instanceId = m_networks.at(idx).instanceId;
            parsed.instanceName = makeUniqueInstanceName(parsed.instanceName, parsed.instanceId);
            parsed.desiredEnabled = m_networks.at(idx).desiredEnabled;
            m_networks[idx] = parsed;
            saveNetworksToDisk();
            rebuildNetworkModel();
            emit meshSelectionChanged();
            setStatus(QStringLiteral("已更新实例 TOML: %1").arg(parsed.instanceName), false);
            return true;
        }
    }

    parsed.instanceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    parsed.instanceName = makeUniqueInstanceName(parsed.instanceName);
    m_networks.append(parsed);
    m_selectedInstanceId = parsed.instanceId;
    saveNetworksToDisk();
    saveGeneralSettings();
    rebuildNetworkModel();
    syncSelectedMeshModels();
    emit meshSelectionChanged();
    setStatus(QStringLiteral("已导入组网实例: %1").arg(parsed.instanceName), false);
    return true;
}

void NetController::fetchVpnPortalInfo(const QString& instanceId)
{
    QString instName = instanceId;
    const int idx = findNetworkIndexById(instanceId);
    if (idx >= 0) {
        instName = m_networks.at(idx).instanceName;
    }
    const QPointer<NetController> self(this);
    enqueueTask([this, self, instName]() {
        et::VpnPortalSummary summary;
        QString err;
        if (m_meshWorker && m_meshWorker->isWorkerRunning()) {
            summary = m_meshWorker->fetchVpnPortalInfo(instName, &err);
            if (!summary.available && summary.errorMsg.isEmpty()) {
                summary.errorMsg = err;
            }
        } else {
            summary.errorMsg = QStringLiteral("组网子进程未运行");
        }
        const QVariantMap map = summary.toVariantMap();
        QMetaObject::invokeMethod(this, [self, map]() {
            if (self) {
                emit self->vpnPortalReady(map);
            }
        }, Qt::QueuedConnection);
    }, false);
}

void NetController::setRemoteMode(bool enabled)
{
    if (m_remoteMode == enabled) {
        return;
    }
    m_remoteMode = enabled;
    m_remoteConfig.enabled = enabled;
    saveRemoteConfigToDisk();
    saveGeneralSettings();
    emit remoteStateChanged();
    emit meshSelectionChanged();
}

void NetController::saveAndStartRemoteServer(const QVariantMap& cfg)
{
    m_remoteConfig = et::RemoteConfigServerSettings::fromVariantMap(cfg);
    m_remoteConfig.enabled = true;
    ensureRemoteMachineId();
    m_remoteMode = true;
    saveRemoteConfigToDisk();
    saveGeneralSettings();
    syncDynamicMeshRoutesIfChanged(true);
    emit remoteStateChanged();
    emit meshSelectionChanged();

    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        startRemoteServerOnWorker(true);
        QMetaObject::invokeMethod(this, [self]() {
            if (self) {
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::stopRemoteServer()
{
    m_remoteMode = false;
    m_remoteConfig.enabled = false;
    saveRemoteConfigToDisk();
    saveGeneralSettings();
    emit remoteStateChanged();
    emit meshSelectionChanged();

    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        if (m_meshWorker && m_meshWorker->isWorkerRunning()) {
            m_meshWorker->stopConfigServerClient();
            const auto alive = m_meshWorker->listInstances();
            if (alive.isEmpty()) {
                m_meshWorker->stopWorker();
            }
        }
        QMetaObject::invokeMethod(this, [self]() {
            if (self) {
                self->m_remoteConnected = false;
                emit self->remoteStateChanged();
                self->setStatus(QStringLiteral("已断开远程配置服务器"), false);
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::setAutoStartSaved(bool enabled)
{
    if (m_autoStartSaved == enabled) {
        return;
    }
    m_autoStartSaved = enabled;
    saveGeneralSettings();
    emit settingsChanged();
}

void NetController::restartMeshWorker()
{
    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        if (m_meshWorker) {
            m_meshWorker->stopWorker();
        }
        startMeshInstancesOnWorker();
        QMetaObject::invokeMethod(this, [self]() {
            if (self) {
                self->m_meshStandby = false;
                emit self->sceneChanged();
                self->setStatus(QStringLiteral("已重启 EasyTier 组网子进程"), false);
                self->pollTelemetryAsync(false);
            }
        }, Qt::QueuedConnection);
    });
}

void NetController::stopMeshWorker()
{
    const QPointer<NetController> self(this);
    enqueueTask([this, self]() {
        stopMeshForStandbyOnWorker(false);
        QMetaObject::invokeMethod(this, [self]() {
            if (self) {
                self->setStatus(QStringLiteral("已停止 EasyTier 组网子进程（内存归 0 MB）"), false);
            }
        }, Qt::QueuedConnection);
    });
}

} // namespace net
