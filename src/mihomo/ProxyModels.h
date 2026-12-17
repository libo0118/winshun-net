#pragma once

#include "mihomo/MihomoModels.h"

#include <QAbstractListModel>
#include <QList>

namespace mh {

class ProfileListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        SourceTypeRole,
        SubscriptionUrlRole,
        LastUpdatedRole,
        ProxyCountRole,
        IsSelectedRole,
        UsedPercentRole,
        UsageTextRole,
        ExpireTextRole,
        LastErrorRole,
    };

    explicit ProfileListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return static_cast<int>(m_items.size()); }

    void setProfiles(const QList<ProfileEntry>& profiles, const QString& selectedId);

signals:
    void countChanged();

private:
    QList<ProfileEntry> m_items;
    QString m_selectedId;
};

class ProxyGroupListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        TypeRole,
        CurrentRole,
        SelectableRole,
        NodeCountRole,
        MonogramRole,
    };

    explicit ProxyGroupListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return static_cast<int>(m_items.size()); }

    void setGroups(const QList<ProxyGroupInfo>& groups);

signals:
    void countChanged();

private:
    QList<ProxyGroupInfo> m_items;
};

class ProxyNodeListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        TypeRole,
        DelayMsRole,
        DelayTextRole,
        DelayLevelRole, // "none" | "good" | "warn" | "bad"
        SelectedRole,
    };

    explicit ProxyNodeListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return static_cast<int>(m_items.size()); }

    void setNodes(const QList<ProxyNodeInfo>& nodes);

signals:
    void countChanged();

private:
    QList<ProxyNodeInfo> m_items;
};

class ConnectionListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        HostRole,
        NetworkRole,
        RuleRole,
        ChainsRole,
        ProcessNameRole,
        UploadTextRole,
        DownloadTextRole,
        StartTimeRole,
    };

    explicit ConnectionListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return static_cast<int>(m_items.size()); }

    void setConnections(const QList<ConnectionItem>& items);

signals:
    void countChanged();

private:
    QList<ConnectionItem> m_items;
};

class LogListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        TimeRole = Qt::UserRole + 1,
        LevelRole,
        SourceRole,
        MessageRole,
    };

    explicit LogListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return static_cast<int>(m_items.size()); }

    void appendLog(const LogEntry& entry);
    void clearLogs();

signals:
    void countChanged();

private:
    QList<LogEntry> m_items;
};

} // namespace mh
