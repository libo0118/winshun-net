#include "easytier/EventListModel.h"

#include <algorithm>

namespace et {

namespace {

bool eventItemEqual(const EventLogItem& a, const EventLogItem& b)
{
    return a.timeText == b.timeText
        && a.rawTime == b.rawTime
        && a.eventType == b.eventType
        && a.title == b.title
        && a.summary == b.summary
        && a.rawJson == b.rawJson
        && a.severity == b.severity;
}

} // namespace

EventListModel::EventListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int EventListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_events.size());
}

QVariant EventListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_events.size()) {
        return {};
    }

    const EventLogItem& ev = m_events.at(index.row());
    switch (role) {
    case TimeTextRole:
        return ev.timeText;
    case RawTimeRole:
        return ev.rawTime;
    case EventTypeRole:
        return ev.eventType;
    case TitleRole:
    case Qt::DisplayRole:
        return ev.title;
    case SummaryRole:
        return ev.summary;
    case RawJsonRole:
        return ev.rawJson;
    case SeverityRole:
        return ev.severity;
    default:
        return {};
    }
}

QHash<int, QByteArray> EventListModel::roleNames() const
{
    return {
        {TimeTextRole, "timeText"},
        {RawTimeRole, "rawTime"},
        {EventTypeRole, "eventType"},
        {TitleRole, "title"},
        {SummaryRole, "summary"},
        {RawJsonRole, "rawJson"},
        {SeverityRole, "severity"},
    };
}

void EventListModel::setEvents(const QList<EventLogItem>& events)
{
    QList<EventLogItem> ordered = events;
    if (ordered.size() >= 2 && !ordered.first().rawTime.isEmpty()
        && !ordered.last().rawTime.isEmpty() && ordered.first().rawTime < ordered.last().rawTime) {
        std::reverse(ordered.begin(), ordered.end());
    }

    if (m_events.size() == ordered.size()) {
        bool same = true;
        for (int i = 0; i < m_events.size(); ++i) {
            if (!eventItemEqual(m_events.at(i), ordered.at(i))) {
                same = false;
                break;
            }
        }
        if (same) {
            return;
        }
        m_events = std::move(ordered);
        if (!m_events.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_events.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_events = std::move(ordered);
    endResetModel();
    emit countChanged();
}

QVariantMap EventListModel::get(int row) const
{
    if (row < 0 || row >= m_events.size()) {
        return {};
    }
    return m_events.at(row).toVariantMap();
}

} // namespace et
