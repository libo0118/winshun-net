#pragma once

#include "easytier/EasyTierModels.h"

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace et {

class PeerListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY totalCountChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)

public:
    enum Roles {
        PeerIdRole = Qt::UserRole + 1,
        IsSelfRole,
        IsPublicServerRole,
        AvoidRelayDataRole,
        Ipv4Role,
        HostnameRole,
        VersionRole,
        CostRole,
        RouteTypeRole,
        TunnelProtoRole,
        LatencyMsRole,
        LatencyTextRole,
        LossRateRole,
        LossRateTextRole,
        TxBytesRole,
        RxBytesRole,
        TxTextRole,
        RxTextRole,
        NatTypeRole,
        NatTypeRawRole,
        ProxyCidrsRole,
        ProxyCidrsTextRole,
        InstIdRole,
    };
    Q_ENUM(Roles)

    explicit PeerListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_filteredPeers.size()); }
    int totalCount() const { return static_cast<int>(m_allPeers.size()); }
    QString filterText() const { return m_filterText; }

    void setPeers(const QList<PeerRuntimeInfo>& peers);
    Q_INVOKABLE void setFilterText(const QString& text);
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();
    void totalCountChanged();
    void filterTextChanged();

private:
    void rebuildFiltered();
    bool matchesFilter(const PeerRuntimeInfo& peer, const QStringList& tokens) const;

    QList<PeerRuntimeInfo> m_allPeers;
    QList<PeerRuntimeInfo> m_filteredPeers;
    QString m_filterText;
};

} // namespace et
