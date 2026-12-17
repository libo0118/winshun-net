#include "mihomo/ProxyModels.h"

#include <QDateTime>
#include <QList>

#include <algorithm>

namespace mh {

namespace {

constexpr int kMaxLogEntries = 300;

QString formatProfileTimestamp(const QString& isoUtc)
{
    const QString trimmed = isoUtc.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("未更新");
    }
    const QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODate);
    if (!dt.isValid()) {
        return trimmed;
    }
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

double computeUsedPercent(const SubscriptionUsage& usage)
{
    if (!usage.valid || usage.totalBytes == 0) {
        return 0.0;
    }
    const quint64 used = usage.uploadBytes + usage.downloadBytes;
    const double pct = (static_cast<double>(used) * 100.0) / static_cast<double>(usage.totalBytes);
    return std::clamp(pct, 0.0, 100.0);
}

QString formatUsageText(const ProfileEntry& profile)
{
    const SubscriptionUsage& u = profile.usage;
    if (u.valid && u.totalBytes > 0) {
        const quint64 used = u.uploadBytes + u.downloadBytes;
        return QStringLiteral("%1 / %2").arg(formatHumanBytes(used), formatHumanBytes(u.totalBytes));
    }
    if (u.valid && (u.uploadBytes > 0 || u.downloadBytes > 0)) {
        return QStringLiteral("已用 %1").arg(formatHumanBytes(u.uploadBytes + u.downloadBytes));
    }
    return profile.sourceType == QLatin1String("remote")
        ? QStringLiteral("无流量统计")
        : QStringLiteral("本地配置文件");
}

QString formatExpireText(const SubscriptionUsage& usage)
{
    if (!usage.valid) {
        return QStringLiteral("--");
    }
    if (usage.expireEpoch <= 0) {
        return QStringLiteral("长期有效");
    }
    const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
    const qint64 diffSec = usage.expireEpoch - nowSec;
    if (diffSec <= 0) {
        return QStringLiteral("已过期");
    }
    const qint64 days = (diffSec + 86399) / 86400;
    return QStringLiteral("剩余 %1 天").arg(days);
}

QString extractGroupMonogram(const QString& groupName)
{
    const QList<uint> codePoints = groupName.toUcs4();
    for (const uint rawCp : codePoints) {
        const char32_t cp = static_cast<char32_t>(rawCp);
        // Skip ASCII whitespace, control, punctuation, symbols, and astral emoji/flags
        if (cp <= 0x20 || cp == 0x200D || (cp >= 0xFE00 && cp <= 0xFE0F) || cp >= 0x1F000) {
            continue;
        }
        if (QChar::isSpace(cp) || QChar::isPunct(cp) || QChar::isSymbol(cp) || QChar::isMark(cp)) {
            continue;
        }
        if (QChar::isLetter(cp) || QChar::isDigit(cp)) {
            const QString ch = QString::fromUcs4(&cp, 1);
            return (cp < 0x0250) ? ch.toUpper() : ch;
        }
    }
    return QStringLiteral("P");
}

QString formatDelayText(int delayMs)
{
    if (delayMs < 0) {
        return {};
    }
    if (delayMs == 0) {
        return QStringLiteral("超时");
    }
    return QStringLiteral("%1 ms").arg(delayMs);
}

QString formatDelayLevel(int delayMs)
{
    if (delayMs < 0) {
        return QStringLiteral("none");
    }
    if (delayMs == 0) {
        return QStringLiteral("bad");
    }
    if (delayMs <= 180) {
        return QStringLiteral("good");
    }
    if (delayMs <= 450) {
        return QStringLiteral("warn");
    }
    return QStringLiteral("bad");
}

bool proxyGroupEqual(const ProxyGroupInfo& a, const ProxyGroupInfo& b)
{
    return a.name == b.name
        && a.type == b.type
        && a.current == b.current
        && a.selectable == b.selectable
        && a.nodes.size() == b.nodes.size();
}

bool proxyNodeEqual(const ProxyNodeInfo& a, const ProxyNodeInfo& b)
{
    return a.name == b.name
        && a.type == b.type
        && a.delayMs == b.delayMs
        && a.alive == b.alive
        && a.selected == b.selected;
}

bool connectionEqual(const ConnectionItem& a, const ConnectionItem& b)
{
    return a.id == b.id
        && a.host == b.host
        && a.network == b.network
        && a.rule == b.rule
        && a.chains == b.chains
        && a.processName == b.processName
        && a.uploadBytes == b.uploadBytes
        && a.downloadBytes == b.downloadBytes
        && a.startTime == b.startTime;
}

} // namespace

// ============================================================================
// ProfileListModel
// ============================================================================

ProfileListModel::ProfileListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int ProfileListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant ProfileListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const ProfileEntry& p = m_items.at(index.row());
    switch (role) {
    case IdRole:
        return p.id;
    case NameRole:
    case Qt::DisplayRole:
        return p.name;
    case SourceTypeRole:
        return p.sourceType;
    case SubscriptionUrlRole:
        return p.subscriptionUrl;
    case LastUpdatedRole:
        return formatProfileTimestamp(p.lastUpdatedUtc);
    case ProxyCountRole:
        return p.proxyCount;
    case IsSelectedRole:
        return !m_selectedId.isEmpty() && p.id == m_selectedId;
    case UsedPercentRole:
        return computeUsedPercent(p.usage);
    case UsageTextRole:
        return formatUsageText(p);
    case ExpireTextRole:
        return formatExpireText(p.usage);
    case LastErrorRole:
        return p.lastError;
    default:
        return {};
    }
}

QHash<int, QByteArray> ProfileListModel::roleNames() const
{
    return {
        {IdRole, "id"},
        {NameRole, "name"},
        {SourceTypeRole, "sourceType"},
        {SubscriptionUrlRole, "subscriptionUrl"},
        {LastUpdatedRole, "lastUpdated"},
        {ProxyCountRole, "proxyCount"},
        {IsSelectedRole, "isSelected"},
        {UsedPercentRole, "usedPercent"},
        {UsageTextRole, "usageText"},
        {ExpireTextRole, "expireText"},
        {LastErrorRole, "lastError"},
    };
}

void ProfileListModel::setProfiles(const QList<ProfileEntry>& profiles, const QString& selectedId)
{
    if (m_items.size() == profiles.size()) {
        if (m_items == profiles && m_selectedId == selectedId) {
            return;
        }
        m_items = profiles;
        m_selectedId = selectedId;
        if (!m_items.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_items.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_items = profiles;
    m_selectedId = selectedId;
    endResetModel();
    emit countChanged();
}

// ============================================================================
// ProxyGroupListModel
// ============================================================================

ProxyGroupListModel::ProxyGroupListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int ProxyGroupListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant ProxyGroupListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const ProxyGroupInfo& g = m_items.at(index.row());
    switch (role) {
    case NameRole:
    case Qt::DisplayRole:
        return g.name;
    case TypeRole:
        return g.type;
    case CurrentRole:
        return g.current;
    case SelectableRole:
        return g.selectable;
    case NodeCountRole:
        return static_cast<int>(g.nodes.size());
    case MonogramRole:
        return extractGroupMonogram(g.name);
    default:
        return {};
    }
}

QHash<int, QByteArray> ProxyGroupListModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {TypeRole, "type"},
        {CurrentRole, "current"},
        {SelectableRole, "selectable"},
        {NodeCountRole, "nodeCount"},
        {MonogramRole, "monogram"},
    };
}

void ProxyGroupListModel::setGroups(const QList<ProxyGroupInfo>& groups)
{
    if (m_items.size() == groups.size()) {
        bool same = true;
        for (int i = 0; i < m_items.size(); ++i) {
            if (!proxyGroupEqual(m_items.at(i), groups.at(i))) {
                same = false;
                break;
            }
        }
        if (same) {
            return;
        }
        m_items = groups;
        if (!m_items.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_items.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_items = groups;
    endResetModel();
    emit countChanged();
}

// ============================================================================
// ProxyNodeListModel
// ============================================================================

ProxyNodeListModel::ProxyNodeListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int ProxyNodeListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant ProxyNodeListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const ProxyNodeInfo& n = m_items.at(index.row());
    switch (role) {
    case NameRole:
    case Qt::DisplayRole:
        return n.name;
    case TypeRole:
        return n.type;
    case DelayMsRole:
        return n.delayMs;
    case DelayTextRole:
        return formatDelayText(n.delayMs);
    case DelayLevelRole:
        return formatDelayLevel(n.delayMs);
    case SelectedRole:
        return n.selected;
    default:
        return {};
    }
}

QHash<int, QByteArray> ProxyNodeListModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {TypeRole, "type"},
        {DelayMsRole, "delayMs"},
        {DelayTextRole, "delayText"},
        {DelayLevelRole, "delayLevel"},
        {SelectedRole, "selected"},
    };
}

void ProxyNodeListModel::setNodes(const QList<ProxyNodeInfo>& nodes)
{
    if (m_items.size() == nodes.size()) {
        bool same = true;
        for (int i = 0; i < m_items.size(); ++i) {
            if (!proxyNodeEqual(m_items.at(i), nodes.at(i))) {
                same = false;
                break;
            }
        }
        if (same) {
            return;
        }
        m_items = nodes;
        if (!m_items.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_items.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_items = nodes;
    endResetModel();
    emit countChanged();
}

// ============================================================================
// ConnectionListModel
// ============================================================================

ConnectionListModel::ConnectionListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int ConnectionListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant ConnectionListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const ConnectionItem& c = m_items.at(index.row());
    switch (role) {
    case IdRole:
        return c.id;
    case HostRole:
    case Qt::DisplayRole:
        return c.host;
    case NetworkRole:
        return c.network;
    case RuleRole:
        return c.rule;
    case ChainsRole:
        return c.chains;
    case ProcessNameRole:
        return c.processName;
    case UploadTextRole:
        return formatHumanBytes(c.uploadBytes);
    case DownloadTextRole:
        return formatHumanBytes(c.downloadBytes);
    case StartTimeRole:
        return c.startTime;
    default:
        return {};
    }
}

QHash<int, QByteArray> ConnectionListModel::roleNames() const
{
    return {
        {IdRole, "id"},
        {HostRole, "host"},
        {NetworkRole, "network"},
        {RuleRole, "rule"},
        {ChainsRole, "chains"},
        {ProcessNameRole, "processName"},
        {UploadTextRole, "uploadText"},
        {DownloadTextRole, "downloadText"},
        {StartTimeRole, "startTime"},
    };
}

void ConnectionListModel::setConnections(const QList<ConnectionItem>& items)
{
    if (m_items.size() == items.size()) {
        bool same = true;
        for (int i = 0; i < m_items.size(); ++i) {
            if (!connectionEqual(m_items.at(i), items.at(i))) {
                same = false;
                break;
            }
        }
        if (same) {
            return;
        }
        m_items = items;
        if (!m_items.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_items.size()) - 1, 0));
        }
        return;
    }

    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}

// ============================================================================
// LogListModel
// ============================================================================

LogListModel::LogListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int LogListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant LogListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const LogEntry& e = m_items.at(index.row());
    switch (role) {
    case TimeRole:
        return e.timeText;
    case LevelRole:
        return e.level;
    case SourceRole:
        return e.source;
    case MessageRole:
    case Qt::DisplayRole:
        return e.message;
    default:
        return {};
    }
}

QHash<int, QByteArray> LogListModel::roleNames() const
{
    return {
        {TimeRole, "time"},
        {LevelRole, "level"},
        {SourceRole, "source"},
        {MessageRole, "message"},
    };
}

void LogListModel::appendLog(const LogEntry& entry)
{
    const int prevCount = static_cast<int>(m_items.size());
    if (prevCount >= kMaxLogEntries) {
        const int excess = prevCount - kMaxLogEntries + 1;
        beginRemoveRows(QModelIndex(), 0, excess - 1);
        m_items.erase(m_items.begin(), m_items.begin() + excess);
        endRemoveRows();
    }
    const int row = static_cast<int>(m_items.size());
    beginInsertRows(QModelIndex(), row, row);
    m_items.append(entry);
    endInsertRows();
    if (static_cast<int>(m_items.size()) != prevCount) {
        emit countChanged();
    }
}

void LogListModel::clearLogs()
{
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

} // namespace mh
