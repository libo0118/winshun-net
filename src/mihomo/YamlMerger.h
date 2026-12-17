#pragma once

#include "mihomo/MihomoModels.h"

#include <QString>

namespace mh {

struct RuntimeConfigRequest {
    QString kind = QStringLiteral("l3_full"); // "l2_relay" | "l3_full"
    QString relayHost;
    int relayPort = 7890;
    QString controllerListen = QStringLiteral("127.0.0.1:19090");
    QString controllerSecret;
    int mixedPort = 7890;
    bool allowLan = false;
    QString mode = QStringLiteral("rule");
    bool enableTun = true;
    QString tunStack = QStringLiteral("mixed");
    bool easytierCoexist = true;
    QStringList excludeCidrs;
    QStringList bypassProcesses;
    QStringList fakeIpFilters;
    QString customOverrideYaml;
};

QString generateL2RelayConfig(const RuntimeConfigRequest& req);
QString mergeL3RuntimeConfig(const QString& baseProfileYaml, const RuntimeConfigRequest& req);
int countProxiesInYaml(const QString& yamlText);
QList<ProxyGroupInfo> parseProfileProxiesFromYaml(const QString& yamlText);
QString buildDefaultTemplateProfileYaml();

} // namespace mh
