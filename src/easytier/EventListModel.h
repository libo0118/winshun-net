#pragma once

#include "easytier/EasyTierModels.h"

#include <QAbstractListModel>
#include <QList>
#include <QVariantMap>

namespace et {

class EventListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        TimeTextRole = Qt::UserRole + 1,
        RawTimeRole,
        EventTypeRole,
        TitleRole,
        SummaryRole,
        RawJsonRole,
        SeverityRole,
    };
    Q_ENUM(Roles)

    explicit EventListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_events.size()); }
    void setEvents(const QList<EventLogItem>& events);
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();

private:
    QList<EventLogItem> m_events;
};

} // namespace et
