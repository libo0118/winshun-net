#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace et {

struct NetworkListItem {
    QString instanceId;
    QString instanceName;
    QString networkName;
    QString virtualIp;
    bool running = false;
    bool desiredEnabled = false;
    bool hasError = false;
    QString errorMsg;
    int peerCount = 0;
    QString devName;
    bool isSelected = false;
    bool rawTomlMode = false;
    QString networkingMethod;
    bool isRemoteManaged = false;

    bool operator==(const NetworkListItem&) const = default;
};

class NetworkListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        InstanceIdRole = Qt::UserRole + 1,
        InstanceNameRole,
        NetworkNameRole,
        VirtualIpRole,
        RunningRole,
        DesiredEnabledRole,
        HasErrorRole,
        ErrorMsgRole,
        PeerCountRole,
        DevNameRole,
        IsSelectedRole,
        RawTomlModeRole,
        NetworkingMethodRole,
        IsRemoteManagedRole,
    };
    Q_ENUM(Roles)

    explicit NetworkListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }
    const QList<NetworkListItem>& items() const { return m_items; }

    void setItems(QList<NetworkListItem> items);
    void setSelectedInstanceId(const QString& instanceId);

    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();

private:
    QList<NetworkListItem> m_items;
};

} // namespace et
