#include "easytier/NetworkListModel.h"

#include <utility>

namespace et {

NetworkListModel::NetworkListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int NetworkListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant NetworkListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const NetworkListItem& item = m_items.at(index.row());
    switch (role) {
    case InstanceIdRole:
        return item.instanceId;
    case InstanceNameRole:
    case Qt::DisplayRole:
        return item.instanceName;
    case NetworkNameRole:
        return item.networkName;
    case VirtualIpRole:
        return item.virtualIp;
    case RunningRole:
        return item.running;
    case DesiredEnabledRole:
        return item.desiredEnabled;
    case HasErrorRole:
        return item.hasError;
    case ErrorMsgRole:
        return item.errorMsg;
    case PeerCountRole:
        return item.peerCount;
    case DevNameRole:
        return item.devName;
    case IsSelectedRole:
        return item.isSelected;
    case RawTomlModeRole:
        return item.rawTomlMode;
    case NetworkingMethodRole:
        return item.networkingMethod;
    case IsRemoteManagedRole:
        return item.isRemoteManaged;
    default:
        return {};
    }
}

QHash<int, QByteArray> NetworkListModel::roleNames() const
{
    return {
        {InstanceIdRole, "instanceId"},
        {InstanceNameRole, "instanceName"},
        {NetworkNameRole, "networkName"},
        {VirtualIpRole, "virtualIp"},
        {RunningRole, "running"},
        {DesiredEnabledRole, "desiredEnabled"},
        {HasErrorRole, "hasError"},
        {ErrorMsgRole, "errorMsg"},
        {PeerCountRole, "peerCount"},
        {DevNameRole, "devName"},
        {IsSelectedRole, "isSelected"},
        {RawTomlModeRole, "rawTomlMode"},
        {NetworkingMethodRole, "networkingMethod"},
        {IsRemoteManagedRole, "isRemoteManaged"},
    };
}

void NetworkListModel::setItems(QList<NetworkListItem> items)
{
    if (m_items.size() == items.size()) {
        if (m_items == items) {
            return;
        }
        m_items = std::move(items);
        if (!m_items.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_items.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    emit countChanged();
}

void NetworkListModel::setSelectedInstanceId(const QString& instanceId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        const bool nextSelected = !instanceId.isEmpty() && m_items.at(i).instanceId == instanceId;
        if (m_items.at(i).isSelected != nextSelected) {
            m_items[i].isSelected = nextSelected;
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, {IsSelectedRole});
        }
    }
}

QVariantMap NetworkListModel::get(int row) const
{
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    const NetworkListItem& item = m_items.at(row);
    return {
        {QStringLiteral("instanceId"), item.instanceId},
        {QStringLiteral("instanceName"), item.instanceName},
        {QStringLiteral("networkName"), item.networkName},
        {QStringLiteral("virtualIp"), item.virtualIp},
        {QStringLiteral("running"), item.running},
        {QStringLiteral("desiredEnabled"), item.desiredEnabled},
        {QStringLiteral("hasError"), item.hasError},
        {QStringLiteral("errorMsg"), item.errorMsg},
        {QStringLiteral("peerCount"), item.peerCount},
        {QStringLiteral("devName"), item.devName},
        {QStringLiteral("isSelected"), item.isSelected},
        {QStringLiteral("rawTomlMode"), item.rawTomlMode},
        {QStringLiteral("networkingMethod"), item.networkingMethod},
        {QStringLiteral("isRemoteManaged"), item.isRemoteManaged},
    };
}

} // namespace et
