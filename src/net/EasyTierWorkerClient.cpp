#include "net/EasyTierWorkerClient.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

namespace net {

namespace {

#ifdef _WIN32
QString quoteWinArg(const QString& arg)
{
    if (arg.isEmpty()) {
        return QStringLiteral("\"\"");
    }
    if (!arg.contains(QLatin1Char(' ')) && !arg.contains(QLatin1Char('\t')) && !arg.contains(QLatin1Char('"'))) {
        return arg;
    }
    QString escaped = arg;
    escaped.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

double queryProcessPrivateMb(HANDLE hProcess)
{
    if (!hProcess) {
        return 0.0;
    }
    using K32GetProcessMemoryInfoFn = BOOL(WINAPI*)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
    static K32GetProcessMemoryInfoFn fn = []() -> K32GetProcessMemoryInfoFn {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (!k32) {
            return nullptr;
        }
        return reinterpret_cast<K32GetProcessMemoryInfoFn>(
            GetProcAddress(k32, "K32GetProcessMemoryInfo"));
    }();
    if (!fn) {
        return 0.0;
    }
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (!fn(hProcess, reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&pmc), sizeof(pmc))) {
        return 0.0;
    }
    const SIZE_T bytes = pmc.PrivateUsage > 0 ? pmc.PrivateUsage : pmc.WorkingSetSize;
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}
#endif

et::VpnPortalSummary parseVpnPortalData(const QJsonObject& obj)
{
    et::VpnPortalSummary out;
    out.available = obj.value(QStringLiteral("available")).toBool(false);
    out.vpnType = obj.value(QStringLiteral("vpnType")).toString();
    out.listener = obj.value(QStringLiteral("listener")).toString();
    out.clientConfig = obj.value(QStringLiteral("clientConfig")).toString();
    out.errorMsg = obj.value(QStringLiteral("errorMsg")).toString();

    const QJsonArray legacyArr = obj.value(QStringLiteral("connectedClients")).toArray();
    for (const QJsonValue& v : legacyArr) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty()) {
            out.connectedClients.append(s);
        }
    }

    const QJsonArray clientsArr = obj.value(QStringLiteral("clients")).toArray();
    for (const QJsonValue& v : clientsArr) {
        if (!v.isObject()) {
            continue;
        }
        const QJsonObject co = v.toObject();
        et::VpnPortalClientSummary c;
        c.name = co.value(QStringLiteral("name")).toString();
        c.virtualIp = co.value(QStringLiteral("virtualIp")).toString();
        const QJsonArray groups = co.value(QStringLiteral("groups")).toArray();
        for (const QJsonValue& gv : groups) {
            const QString gs = gv.toString().trimmed();
            if (!gs.isEmpty()) {
                c.groups.append(gs);
            }
        }
        c.state = co.value(QStringLiteral("state")).toString();
        c.stateRaw = co.value(QStringLiteral("stateRaw")).toString();
        c.peerId = static_cast<quint32>(co.value(QStringLiteral("peerId")).toInteger(0));
        c.hasPeerId = co.value(QStringLiteral("hasPeerId")).toBool(false);
        c.endpoint = co.value(QStringLiteral("endpoint")).toString();
        c.tunnelIp = co.value(QStringLiteral("tunnelIp")).toString();
        c.clientConfig = co.value(QStringLiteral("clientConfig")).toString();
        c.error = co.value(QStringLiteral("error")).toString();
        out.clients.append(std::move(c));
    }
    return out;
}

} // namespace

struct EasyTierWorkerClient::Impl {
    explicit Impl(QString dir)
        : pluginDir(std::move(dir))
    {
    }

    ~Impl()
    {
        stopLocked();
    }

    QString workerExePath() const
    {
        return QDir(pluginDir).filePath(QStringLiteral("EasyTierWorker.exe"));
    }

    bool isAliveLocked() const
    {
#ifdef _WIN32
        if (!hProcess) {
            return false;
        }
        DWORD code = 0;
        if (!GetExitCodeProcess(hProcess, &code)) {
            return false;
        }
        return code == STILL_ACTIVE;
#else
        return false;
#endif
    }

    void cleanupHandlesLocked()
    {
#ifdef _WIN32
        if (hStdinWrite) {
            CloseHandle(hStdinWrite);
            hStdinWrite = nullptr;
        }
        if (hStdoutRead) {
            CloseHandle(hStdoutRead);
            hStdoutRead = nullptr;
        }
        if (hProcess) {
            CloseHandle(hProcess);
            hProcess = nullptr;
        }
#endif
        pid = 0;
        readBuf.clear();
        remoteConnected = false;
    }

    bool ensureRunningLocked(QString* outError)
    {
        if (isAliveLocked()) {
            return true;
        }
        cleanupHandlesLocked();

#ifdef _WIN32
        const QString exePath = workerExePath();
        if (!QFileInfo::exists(exePath)) {
            lastLoadError = QStringLiteral("未找到 EasyTierWorker.exe: ") + exePath;
            ffiLoadedFlag = false;
            if (outError) {
                *outError = lastLoadError;
            }
            return false;
        }

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE stdinRead = nullptr;
        HANDLE stdinWrite = nullptr;
        HANDLE stdoutRead = nullptr;
        HANDLE stdoutWrite = nullptr;

        if (!CreatePipe(&stdinRead, &stdinWrite, &sa, 0)) {
            lastLoadError = QStringLiteral("创建 Worker stdin 管道失败");
            if (outError) *outError = lastLoadError;
            return false;
        }
        if (!SetHandleInformation(stdinWrite, HANDLE_FLAG_INHERIT, 0)) {
            CloseHandle(stdinRead);
            CloseHandle(stdinWrite);
            lastLoadError = QStringLiteral("配置 Worker stdin 管道失败");
            if (outError) *outError = lastLoadError;
            return false;
        }

        if (!CreatePipe(&stdoutRead, &stdoutWrite, &sa, 0)) {
            CloseHandle(stdinRead);
            CloseHandle(stdinWrite);
            lastLoadError = QStringLiteral("创建 Worker stdout 管道失败");
            if (outError) *outError = lastLoadError;
            return false;
        }
        if (!SetHandleInformation(stdoutRead, HANDLE_FLAG_INHERIT, 0)) {
            CloseHandle(stdinRead);
            CloseHandle(stdinWrite);
            CloseHandle(stdoutRead);
            CloseHandle(stdoutWrite);
            lastLoadError = QStringLiteral("配置 Worker stdout 管道失败");
            if (outError) *outError = lastLoadError;
            return false;
        }

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = stdinRead;
        si.hStdOutput = stdoutWrite;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

        PROCESS_INFORMATION pi{};
        const QString cmdLine = quoteWinArg(exePath)
            + QStringLiteral(" --plugin-dir ")
            + quoteWinArg(pluginDir);
        std::wstring cmdBuf = cmdLine.toStdWString();
        cmdBuf.push_back(L'\0');
        const std::wstring workDir = QDir::toNativeSeparators(pluginDir).toStdWString();

        const BOOL created = CreateProcessW(
            nullptr,
            cmdBuf.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_NO_WINDOW,
            nullptr,
            workDir.empty() ? nullptr : workDir.c_str(),
            &si,
            &pi);

        CloseHandle(stdinRead);
        CloseHandle(stdoutWrite);

        if (!created) {
            const DWORD errCode = GetLastError();
            CloseHandle(stdinWrite);
            CloseHandle(stdoutRead);
            lastLoadError = QStringLiteral("启动 EasyTierWorker.exe 失败 (Win32 error %1)").arg(errCode);
            ffiLoadedFlag = false;
            if (outError) *outError = lastLoadError;
            return false;
        }

        CloseHandle(pi.hThread);
        hProcess = pi.hProcess;
        hStdinWrite = stdinWrite;
        hStdoutRead = stdoutRead;
        pid = static_cast<qint64>(pi.dwProcessId);
        readBuf.clear();

        // Immediate ping to synchronize FFI status
        QJsonObject pingData;
        QString pingErr;
        if (!sendRequestLocked(QStringLiteral("ping"), QJsonObject{}, &pingData, &pingErr, 5000)) {
            lastLoadError = pingErr.isEmpty() ? QStringLiteral("EasyTierWorker 握手失败") : pingErr;
            ffiLoadedFlag = false;
            stopLocked();
            if (outError) *outError = lastLoadError;
            return false;
        }
        ffiLoadedFlag = pingData.value(QStringLiteral("ffiLoaded")).toBool(false);
        lastLoadError = pingData.value(QStringLiteral("loadError")).toString();
        remoteConnected = pingData.value(QStringLiteral("remoteConnected")).toBool(false);
        return true;
#else
        lastLoadError = QStringLiteral("EasyTierWorkerClient 仅支持 Windows 平台");
        if (outError) *outError = lastLoadError;
        return false;
#endif
    }

    bool writeAllLocked(const QByteArray& bytes, QString* outError)
    {
#ifdef _WIN32
        if (!hStdinWrite) {
            if (outError) *outError = QStringLiteral("Worker stdin 未连接");
            return false;
        }
        qsizetype writtenTotal = 0;
        while (writtenTotal < bytes.size()) {
            DWORD written = 0;
            const DWORD chunk = static_cast<DWORD>(bytes.size() - writtenTotal);
            if (!WriteFile(hStdinWrite, bytes.constData() + writtenTotal, chunk, &written, nullptr)) {
                if (outError) *outError = QStringLiteral("写入 Worker 请求失败");
                return false;
            }
            writtenTotal += static_cast<qsizetype>(written);
        }
        return true;
#else
        Q_UNUSED(bytes);
        if (outError) *outError = QStringLiteral("Unsupported platform");
        return false;
#endif
    }

    bool readLineLocked(QByteArray* outLine, int timeoutMs, QString* outError)
    {
#ifdef _WIN32
        if (!hStdoutRead) {
            if (outError) *outError = QStringLiteral("Worker stdout 未连接");
            return false;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        char chunk[4096];

        while (true) {
            const qsizetype nl = readBuf.indexOf('\n');
            if (nl >= 0) {
                QByteArray line = readBuf.left(nl);
                readBuf.remove(0, nl + 1);
                if (!line.isEmpty() && line.endsWith('\r')) {
                    line.chop(1);
                }
                if (outLine) *outLine = std::move(line);
                return true;
            }

            DWORD avail = 0;
            if (!PeekNamedPipe(hStdoutRead, nullptr, 0, nullptr, &avail, nullptr)) {
                if (outError) *outError = QStringLiteral("Worker 进程已断开");
                return false;
            }
            if (avail > 0) {
                DWORD readBytes = 0;
                const DWORD toRead = avail < sizeof(chunk) ? avail : static_cast<DWORD>(sizeof(chunk));
                if (!ReadFile(hStdoutRead, chunk, toRead, &readBytes, nullptr) || readBytes == 0) {
                    if (outError) *outError = QStringLiteral("读取 Worker 响应失败");
                    return false;
                }
                readBuf.append(chunk, static_cast<qsizetype>(readBytes));
                continue;
            }

            if (!isAliveLocked()) {
                if (outError) *outError = QStringLiteral("Worker 进程意外退出");
                return false;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                if (outError) *outError = QStringLiteral("等待 Worker 响应超时");
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
#else
        Q_UNUSED(outLine);
        Q_UNUSED(timeoutMs);
        if (outError) *outError = QStringLiteral("Unsupported platform");
        return false;
#endif
    }

    bool sendRequestLocked(
        const QString& cmd,
        const QJsonObject& params,
        QJsonObject* outData,
        QString* outError,
        int timeoutMs = 10000)
    {
        const qint64 reqId = ++nextRequestId;
        const QJsonObject req{
            {QStringLiteral("id"), reqId},
            {QStringLiteral("cmd"), cmd},
            {QStringLiteral("params"), params},
        };
        QByteArray wire = QJsonDocument(req).toJson(QJsonDocument::Compact);
        wire.append('\n');

        if (!writeAllLocked(wire, outError)) {
            cleanupHandlesLocked();
            return false;
        }

        QByteArray line;
        if (!readLineLocked(&line, timeoutMs, outError)) {
            if (!isAliveLocked()) {
                cleanupHandlesLocked();
            }
            return false;
        }

        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (outError) {
                *outError = QStringLiteral("Worker 返回非法 JSON: ") + parseErr.errorString();
            }
            return false;
        }

        const QJsonObject resp = doc.object();
        const bool ok = resp.value(QStringLiteral("ok")).toBool(false);
        const QString errStr = resp.value(QStringLiteral("error")).toString();
        if (outData) {
            *outData = resp.value(QStringLiteral("data")).toObject();
        }
        if (!ok) {
            if (outError) {
                *outError = errStr.isEmpty() ? QStringLiteral("Worker 命令执行失败: ") + cmd : errStr;
            }
            return false;
        }
        if (outError) {
            outError->clear();
        }
        return true;
    }

    void stopLocked()
    {
#ifdef _WIN32
        if (hProcess) {
            if (isAliveLocked() && hStdinWrite) {
                QJsonObject unusedData;
                QString unusedErr;
                sendRequestLocked(QStringLiteral("shutdown"), QJsonObject{}, &unusedData, &unusedErr, 1500);
            }
            if (hStdinWrite) {
                CloseHandle(hStdinWrite);
                hStdinWrite = nullptr;
            }
            const DWORD waitRes = WaitForSingleObject(hProcess, 2500);
            if (waitRes == WAIT_TIMEOUT) {
                TerminateProcess(hProcess, 0);
                WaitForSingleObject(hProcess, 1000);
            }
        }
#endif
        cleanupHandlesLocked();
    }

    mutable std::mutex mutex;
    QString pluginDir;
#ifdef _WIN32
    HANDLE hProcess = nullptr;
    HANDLE hStdinWrite = nullptr;
    HANDLE hStdoutRead = nullptr;
#endif
    qint64 pid = 0;
    qint64 nextRequestId = 0;
    QByteArray readBuf;
    bool ffiLoadedFlag = false;
    bool remoteConnected = false;
    QString lastLoadError;
};

EasyTierWorkerClient::EasyTierWorkerClient(QString pluginDir)
    : m_impl(std::make_unique<Impl>(std::move(pluginDir)))
{
}

EasyTierWorkerClient::~EasyTierWorkerClient() = default;

bool EasyTierWorkerClient::ensureRunning(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->ensureRunningLocked(outError);
}

void EasyTierWorkerClient::stopWorker()
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->stopLocked();
}

bool EasyTierWorkerClient::isWorkerRunning() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->isAliveLocked();
}

qint64 EasyTierWorkerClient::workerPid() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->isAliveLocked() ? m_impl->pid : 0;
}

double EasyTierWorkerClient::workerMemoryMb() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
#ifdef _WIN32
    if (!m_impl->isAliveLocked()) {
        return 0.0;
    }
    return queryProcessPrivateMb(m_impl->hProcess);
#else
    return 0.0;
#endif
}

bool EasyTierWorkerClient::ffiLoaded() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (m_impl->isAliveLocked()) {
        return m_impl->ffiLoadedFlag;
    }
    // Before lazy launch, report true if easytier_ffi.dll exists beside EasyTierWorker.exe
    return QFileInfo::exists(QDir(m_impl->pluginDir).filePath(QStringLiteral("easytier_ffi.dll")));
}

QString EasyTierWorkerClient::loadError() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->lastLoadError;
}

bool EasyTierWorkerClient::ping(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->ensureRunningLocked(outError)) {
        return false;
    }
    QJsonObject data;
    if (!m_impl->sendRequestLocked(QStringLiteral("ping"), QJsonObject{}, &data, outError, 5000)) {
        return false;
    }
    m_impl->ffiLoadedFlag = data.value(QStringLiteral("ffiLoaded")).toBool(false);
    m_impl->lastLoadError = data.value(QStringLiteral("loadError")).toString();
    m_impl->remoteConnected = data.value(QStringLiteral("remoteConnected")).toBool(false);
    return true;
}

bool EasyTierWorkerClient::parseConfig(const QString& toml, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->ensureRunningLocked(outError)) {
        return false;
    }
    return m_impl->sendRequestLocked(
        QStringLiteral("parse_config"),
        QJsonObject{{QStringLiteral("toml"), toml}},
        nullptr,
        outError,
        8000);
}

bool EasyTierWorkerClient::runNetworkInstance(const QString& toml, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->ensureRunningLocked(outError)) {
        return false;
    }
    return m_impl->sendRequestLocked(
        QStringLiteral("run_instance"),
        QJsonObject{{QStringLiteral("toml"), toml}},
        nullptr,
        outError,
        15000);
}

bool EasyTierWorkerClient::retainNetworkInstances(const QStringList& instanceNames, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->isAliveLocked()) {
        if (instanceNames.isEmpty()) {
            return true;
        }
        if (!m_impl->ensureRunningLocked(outError)) {
            return false;
        }
    }
    QJsonArray arr;
    for (const QString& name : instanceNames) {
        arr.append(name);
    }
    return m_impl->sendRequestLocked(
        QStringLiteral("retain_instances"),
        QJsonObject{{QStringLiteral("names"), arr}},
        nullptr,
        outError,
        10000);
}

bool EasyTierWorkerClient::deleteNetworkInstances(const QStringList& instanceNames, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->isAliveLocked()) {
        return true;
    }
    QJsonArray arr;
    for (const QString& name : instanceNames) {
        arr.append(name);
    }
    return m_impl->sendRequestLocked(
        QStringLiteral("delete_instances"),
        QJsonObject{{QStringLiteral("names"), arr}},
        nullptr,
        outError,
        10000);
}

QMap<QString, QString> EasyTierWorkerClient::listInstances(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    QMap<QString, QString> out;
    if (!m_impl->isAliveLocked()) {
        if (outError) outError->clear();
        return out;
    }
    QJsonObject data;
    if (!m_impl->sendRequestLocked(QStringLiteral("list_instances"), QJsonObject{}, &data, outError, 8000)) {
        return out;
    }
    const QJsonObject instObj = data.value(QStringLiteral("instances")).toObject();
    for (auto it = instObj.constBegin(); it != instObj.constEnd(); ++it) {
        out.insert(it.key(), it.value().toString());
    }
    return out;
}

QMap<QString, QString> EasyTierWorkerClient::collectNetworkInfosJson(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    QMap<QString, QString> out;
    if (!m_impl->isAliveLocked()) {
        if (outError) outError->clear();
        return out;
    }
    QJsonObject data;
    if (!m_impl->sendRequestLocked(QStringLiteral("collect_infos"), QJsonObject{}, &data, outError, 10000)) {
        return out;
    }
    m_impl->remoteConnected = data.value(QStringLiteral("remoteConnected")).toBool(m_impl->remoteConnected);
    const QJsonObject infoObj = data.value(QStringLiteral("infos")).toObject();
    for (auto it = infoObj.constBegin(); it != infoObj.constEnd(); ++it) {
        out.insert(it.key(), it.value().toString());
    }
    return out;
}

et::VpnPortalSummary EasyTierWorkerClient::fetchVpnPortalInfo(const QString& instanceName, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    et::VpnPortalSummary empty;
    if (!m_impl->isAliveLocked()) {
        empty.errorMsg = QStringLiteral("EasyTier 子进程未运行");
        if (outError) *outError = empty.errorMsg;
        return empty;
    }
    QJsonObject data;
    if (!m_impl->sendRequestLocked(
            QStringLiteral("fetch_vpn_portal"),
            QJsonObject{{QStringLiteral("instanceName"), instanceName}},
            &data,
            outError,
            8000)) {
        if (outError && !outError->isEmpty()) {
            empty.errorMsg = *outError;
        }
        return empty;
    }
    return parseVpnPortalData(data);
}

bool EasyTierWorkerClient::startConfigServerClient(
    const QString& url,
    const QString& hostname,
    const QString& machineId,
    bool secureMode,
    std::function<void(const QString&)> onEvent,
    QString* outError)
{
    Q_UNUSED(onEvent);
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->ensureRunningLocked(outError)) {
        return false;
    }
    QJsonObject data;
    const bool ok = m_impl->sendRequestLocked(
        QStringLiteral("start_remote"),
        QJsonObject{
            {QStringLiteral("url"), url},
            {QStringLiteral("hostname"), hostname},
            {QStringLiteral("machineId"), machineId},
            {QStringLiteral("secureMode"), secureMode},
        },
        &data,
        outError,
        15000);
    if (ok) {
        m_impl->remoteConnected = data.value(QStringLiteral("remoteConnected")).toBool(true);
    }
    return ok;
}

bool EasyTierWorkerClient::stopConfigServerClient(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->isAliveLocked()) {
        m_impl->remoteConnected = false;
        if (outError) outError->clear();
        return true;
    }
    QJsonObject data;
    const bool ok = m_impl->sendRequestLocked(QStringLiteral("stop_remote"), QJsonObject{}, &data, outError, 8000);
    m_impl->remoteConnected = data.value(QStringLiteral("remoteConnected")).toBool(false);
    return ok;
}

bool EasyTierWorkerClient::isConfigServerConnected() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->isAliveLocked() && m_impl->remoteConnected;
}

} // namespace net
