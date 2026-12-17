#include "easytier/PeerListModel.h"

#include <QRegularExpression>

#include <algorithm>

namespace et {

namespace {

bool peerOrderLess(const PeerRuntimeInfo& a, const PeerRuntimeInfo& b)
{
    if (a.isSelf != b.isSelf) {
        return a.isSelf;
    }
    if (a.cost != b.cost) {
        return a.cost < b.cost;
    }
    if (a.ipv4 != b.ipv4) {
        return a.ipv4 < b.ipv4;
    }
    if (a.hostname != b.hostname) {
        return a.hostname.compare(b.hostname, Qt::CaseInsensitive) < 0;
    }
    return a.peerId < b.peerId;
}

bool peerInfoEqual(const PeerRuntimeInfo& a, const PeerRuntimeInfo& b)
{
    return a.peerId == b.peerId
        && a.isSelf == b.isSelf
        && a.isPublicServer == b.isPublicServer
        && a.avoidRelayData == b.avoidRelayData
        && a.ipv4 == b.ipv4
        && a.hostname == b.hostname
        && a.version == b.version
        && a.cost == b.cost
        && a.routeType == b.routeType
        && a.tunnelProto == b.tunnelProto
        && a.latencyText == b.latencyText
        && a.lossRateText == b.lossRateText
        && a.txBytes == b.txBytes
        && a.rxBytes == b.rxBytes
        && a.natType == b.natType
        && a.natTypeRaw == b.natTypeRaw
        && a.proxyCidrs == b.proxyCidrs
        && a.instId == b.instId;
}

} // namespace

PeerListModel::PeerListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int PeerListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_filteredPeers.size());
}

QVariant PeerListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_filteredPeers.size()) {
        return {};
    }

    const PeerRuntimeInfo& p = m_filteredPeers.at(index.row());
    switch (role) {
    case PeerIdRole:
        return static_cast<qulonglong>(p.peerId);
    case IsSelfRole:
        return p.isSelf;
    case IsPublicServerRole:
        return p.isPublicServer;
    case AvoidRelayDataRole:
        return p.avoidRelayData;
    case Ipv4Role:
        return p.ipv4;
    case HostnameRole:
    case Qt::DisplayRole:
        return p.hostname;
    case VersionRole:
        return p.version;
    case CostRole:
        return p.cost;
    case RouteTypeRole:
        return p.routeType;
    case TunnelProtoRole:
        return p.tunnelProto;
    case LatencyMsRole:
        return p.latencyMs;
    case LatencyTextRole:
        return p.latencyText;
    case LossRateRole:
        return p.lossRate;
    case LossRateTextRole:
        return p.lossRateText;
    case TxBytesRole:
        return static_cast<qulonglong>(p.txBytes);
    case RxBytesRole:
        return static_cast<qulonglong>(p.rxBytes);
    case TxTextRole:
        return p.txText;
    case RxTextRole:
        return p.rxText;
    case NatTypeRole:
        return p.natType;
    case NatTypeRawRole:
        return p.natTypeRaw;
    case ProxyCidrsRole:
        return p.proxyCidrs;
    case ProxyCidrsTextRole:
        return p.proxyCidrs.join(QStringLiteral(", "));
    case InstIdRole:
        return p.instId;
    default:
        return {};
    }
}

QHash<int, QByteArray> PeerListModel::roleNames() const
{
    return {
        {PeerIdRole, "peerId"},
        {IsSelfRole, "isSelf"},
        {IsPublicServerRole, "isPublicServer"},
        {AvoidRelayDataRole, "avoidRelayData"},
        {Ipv4Role, "ipv4"},
        {HostnameRole, "hostname"},
        {VersionRole, "version"},
        {CostRole, "cost"},
        {RouteTypeRole, "routeType"},
        {TunnelProtoRole, "tunnelProto"},
        {LatencyMsRole, "latencyMs"},
        {LatencyTextRole, "latencyText"},
        {LossRateRole, "lossRate"},
        {LossRateTextRole, "lossRateText"},
        {TxBytesRole, "txBytes"},
        {RxBytesRole, "rxBytes"},
        {TxTextRole, "txText"},
        {RxTextRole, "rxText"},
        {NatTypeRole, "natType"},
        {NatTypeRawRole, "natTypeRaw"},
        {ProxyCidrsRole, "proxyCidrs"},
        {ProxyCidrsTextRole, "proxyCidrsText"},
        {InstIdRole, "instId"},
    };
}

void PeerListModel::setPeers(const QList<PeerRuntimeInfo>& peers)
{
    const int oldTotal = static_cast<int>(m_allPeers.size());
    m_allPeers = peers;
    std::stable_sort(m_allPeers.begin(), m_allPeers.end(), peerOrderLess);
    if (oldTotal != m_allPeers.size()) {
        emit totalCountChanged();
    }
    rebuildFiltered();
}

void PeerListModel::setFilterText(const QString& text)
{
    if (m_filterText == text) {
        return;
    }
    m_filterText = text;
    emit filterTextChanged();
    rebuildFiltered();
}

QVariantMap PeerListModel::get(int row) const
{
    if (row < 0 || row >= m_filteredPeers.size()) {
        return {};
    }
    QVariantMap map = m_filteredPeers.at(row).toVariantMap();
    map.insert(QStringLiteral("proxyCidrsText"),
               m_filteredPeers.at(row).proxyCidrs.join(QStringLiteral(", ")));
    return map;
}

void PeerListModel::rebuildFiltered()
{
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
    const QString trimmed = m_filterText.trimmed();
    const QStringList tokens = trimmed.isEmpty()
        ? QStringList{}
        : trimmed.split(kWhitespace, Qt::SkipEmptyParts);

    QList<PeerRuntimeInfo> next;
    next.reserve(m_allPeers.size());
    for (const PeerRuntimeInfo& peer : m_allPeers) {
        if (tokens.isEmpty() || matchesFilter(peer, tokens)) {
            next.append(peer);
        }
    }

    if (m_filteredPeers.size() == next.size()) {
        bool same = true;
        for (int i = 0; i < m_filteredPeers.size(); ++i) {
            if (!peerInfoEqual(m_filteredPeers.at(i), next.at(i))) {
                same = false;
                break;
            }
        }
        if (same) {
            return;
        }
        m_filteredPeers = std::move(next);
        if (!m_filteredPeers.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_filteredPeers.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_filteredPeers = std::move(next);
    endResetModel();
    emit countChanged();
}

bool PeerListModel::matchesFilter(const PeerRuntimeInfo& peer, const QStringList& tokens) const
{
    const QString cidrs = peer.proxyCidrs.join(QStringLiteral(", "));
    const QString peerIdStr = QString::number(peer.peerId);
    for (const QString& token : tokens) {
        const bool hit = peer.ipv4.contains(token, Qt::CaseInsensitive)
            || peer.hostname.contains(token, Qt::CaseInsensitive)
            || peer.version.contains(token, Qt::CaseInsensitive)
            || peer.routeType.contains(token, Qt::CaseInsensitive)
            || peer.tunnelProto.contains(token, Qt::CaseInsensitive)
            || peer.natType.contains(token, Qt::CaseInsensitive)
            || peer.natTypeRaw.contains(token, Qt::CaseInsensitive)
            || cidrs.contains(token, Qt::CaseInsensitive)
            || peerIdStr.contains(token, Qt::CaseInsensitive);
        if (!hit) {
            return false;
        }
    }
    return true;
}

} // namespace et
