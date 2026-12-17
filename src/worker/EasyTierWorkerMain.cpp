#include "easytier/EasyTierFfiBridge.h"
#include "easytier/EasyTierModels.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QString>
#include <QStringList>

#include <cstdio>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

void writeJsonLine(const QJsonObject& obj)
{
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    std::fwrite(payload.constData(), 1, static_cast<size_t>(payload.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

QJsonObject serializeVpnPortalSummary(const et::VpnPortalSummary& summary)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("available"), summary.available);
    obj.insert(QStringLiteral("vpnType"), summary.vpnType);
    obj.insert(QStringLiteral("listener"), summary.listener);
    obj.insert(QStringLiteral("clientConfig"), summary.clientConfig);
    obj.insert(QStringLiteral("errorMsg"), summary.errorMsg);

    QJsonArray legacyArr;
    for (const QString& item : summary.connectedClients) {
        legacyArr.append(item);
    }
    obj.insert(QStringLiteral("connectedClients"), legacyArr);

    QJsonArray clientsArr;
    for (const et::VpnPortalClientSummary& c : summary.clients) {
        QJsonObject co;
        co.insert(QStringLiteral("name"), c.name);
        co.insert(QStringLiteral("virtualIp"), c.virtualIp);
        QJsonArray groupsArr;
        for (const QString& g : c.groups) {
            groupsArr.append(g);
        }
        co.insert(QStringLiteral("groups"), groupsArr);
        co.insert(QStringLiteral("state"), c.state);
        co.insert(QStringLiteral("stateRaw"), c.stateRaw);
        co.insert(QStringLiteral("peerId"), static_cast<qint64>(c.peerId));
        co.insert(QStringLiteral("hasPeerId"), c.hasPeerId);
        co.insert(QStringLiteral("endpoint"), c.endpoint);
        co.insert(QStringLiteral("tunnelIp"), c.tunnelIp);
        co.insert(QStringLiteral("clientConfig"), c.clientConfig);
        co.insert(QStringLiteral("error"), c.error);
        clientsArr.append(co);
    }
    obj.insert(QStringLiteral("clients"), clientsArr);
    return obj;
}

QStringList jsonArrayToStringList(const QJsonArray& arr)
{
    QStringList out;
    out.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty()) {
            out.append(s);
        }
    }
    return out;
}

} // namespace

int main(int argc, char* argv[])
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("EasyTierWorker"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));

    QString pluginDir = QCoreApplication::applicationDirPath();
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QStringLiteral("--plugin-dir") && i + 1 < args.size()) {
            pluginDir = args[i + 1];
            ++i;
        }
    }

    et::EasyTierFfiBridge ffi;
    QString loadErr;
    ffi.load(pluginDir, &loadErr);

    const qint64 selfPid = QCoreApplication::applicationPid();

    std::string rawLine;
    while (std::getline(std::cin, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.pop_back();
        }
        if (rawLine.empty()) {
            continue;
        }

        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(
            QByteArray(rawLine.data(), static_cast<qsizetype>(rawLine.size())),
            &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            writeJsonLine(QJsonObject{
                {QStringLiteral("id"), 0},
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("invalid JSON request: ") + parseErr.errorString()},
                {QStringLiteral("data"), QJsonObject{}},
            });
            continue;
        }

        const QJsonObject req = doc.object();
        const QJsonValue idVal = req.value(QStringLiteral("id"));
        const QString cmd = req.value(QStringLiteral("cmd")).toString().trimmed();
        const QJsonObject params = req.value(QStringLiteral("params")).toObject();

        bool ok = false;
        QString err;
        QJsonObject data;
        bool shouldExit = false;

        if (cmd == QStringLiteral("ping")) {
            ok = true;
            data.insert(QStringLiteral("pid"), selfPid);
            data.insert(QStringLiteral("ffiLoaded"), ffi.isLoaded());
            data.insert(QStringLiteral("loadError"), ffi.loadError());
            data.insert(QStringLiteral("remoteConnected"), ffi.isConfigServerConnected());
        } else if (cmd == QStringLiteral("parse_config")) {
            const QString toml = params.value(QStringLiteral("toml")).toString();
            ok = ffi.parseConfig(toml, &err);
        } else if (cmd == QStringLiteral("run_instance")) {
            const QString toml = params.value(QStringLiteral("toml")).toString();
            ok = ffi.runNetworkInstance(toml, &err);
        } else if (cmd == QStringLiteral("retain_instances")) {
            const QStringList names = jsonArrayToStringList(params.value(QStringLiteral("names")).toArray());
            ok = ffi.retainNetworkInstances(names, &err);
        } else if (cmd == QStringLiteral("delete_instances")) {
            const QStringList names = jsonArrayToStringList(params.value(QStringLiteral("names")).toArray());
            ok = ffi.deleteNetworkInstances(names, &err);
        } else if (cmd == QStringLiteral("list_instances")) {
            const QMap<QString, QString> map = ffi.listInstances(&err);
            ok = err.isEmpty();
            QJsonObject instObj;
            for (auto it = map.cbegin(); it != map.cend(); ++it) {
                instObj.insert(it.key(), it.value());
            }
            data.insert(QStringLiteral("instances"), instObj);
        } else if (cmd == QStringLiteral("collect_infos")) {
            const QMap<QString, QString> map = ffi.collectNetworkInfosJson(&err);
            ok = err.isEmpty();
            QJsonObject infoObj;
            for (auto it = map.cbegin(); it != map.cend(); ++it) {
                infoObj.insert(it.key(), it.value());
            }
            data.insert(QStringLiteral("infos"), infoObj);
            data.insert(QStringLiteral("remoteConnected"), ffi.isConfigServerConnected());
        } else if (cmd == QStringLiteral("fetch_vpn_portal")) {
            const QString name = params.value(QStringLiteral("instanceName")).toString();
            const et::VpnPortalSummary summary = ffi.fetchVpnPortalInfo(name, &err);
            ok = err.isEmpty();
            data = serializeVpnPortalSummary(summary);
        } else if (cmd == QStringLiteral("start_remote")) {
            const QString url = params.value(QStringLiteral("url")).toString();
            const QString hostname = params.value(QStringLiteral("hostname")).toString();
            const QString machineId = params.value(QStringLiteral("machineId")).toString();
            const bool secureMode = params.value(QStringLiteral("secureMode")).toBool(true);
            ok = ffi.startConfigServerClient(url, hostname, machineId, secureMode, {}, &err);
            data.insert(QStringLiteral("remoteConnected"), ffi.isConfigServerConnected());
        } else if (cmd == QStringLiteral("stop_remote")) {
            ok = ffi.stopConfigServerClient(&err);
            data.insert(QStringLiteral("remoteConnected"), ffi.isConfigServerConnected());
        } else if (cmd == QStringLiteral("shutdown")) {
            ffi.shutdownAll();
            ok = true;
            data.insert(QStringLiteral("bye"), true);
            shouldExit = true;
        } else {
            ok = false;
            err = QStringLiteral("unknown command: ") + cmd;
        }

        writeJsonLine(QJsonObject{
            {QStringLiteral("id"), idVal},
            {QStringLiteral("ok"), ok},
            {QStringLiteral("error"), err},
            {QStringLiteral("data"), data},
        });

        if (shouldExit) {
            break;
        }
    }

    ffi.shutdownAll();
    return 0;
}
