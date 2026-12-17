#pragma once

#include <QString>

namespace mh {

struct SystemProxyState {
    bool enabled = false;
    QString server;
    QString overrideList;
};

QString defaultProxyOverrideList();
SystemProxyState readSystemProxyState();
bool applySystemProxy(const QString& hostPort, const QString& overrideList = {}, QString* outError = nullptr);
bool clearSystemProxy(QString* outError = nullptr);
bool flushWindowsDnsCache();

} // namespace mh
