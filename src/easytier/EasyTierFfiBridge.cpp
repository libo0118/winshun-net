#include "easytier/EasyTierFfiBridge.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace et {
namespace {

struct FfiKeyValuePair {
    const char* key = nullptr;
    const char* value = nullptr;
};

using ConfigServerEventCallbackFn = void (*)(const char* event_json, void* user_data);

using ParseConfigFn = int (*)(const char* cfg_str);
using RunNetworkInstanceFn = int (*)(const char* cfg_str);
using RetainNetworkInstanceFn = int (*)(const char* const* inst_names, std::size_t length);
using DeleteNetworkInstanceFn = int (*)(const char* const* inst_names, std::size_t length);
using ListInstanceFn = int (*)(FfiKeyValuePair* infos, std::size_t max_length);
using CollectNetworkInfosFn = int (*)(FfiKeyValuePair* infos, std::size_t max_length);
using SetTunFdFn = int (*)(const char* inst_name, int fd);
using CallJsonRpcFn = int (*)(const char* service_name,
                              const char* method_name,
                              const char* domain_name,
                              const char* payload_json,
                              const char** out_response_json);
using StartConfigServerClientFn = int (*)(const char* config_server_url,
                                          const char* hostname,
                                          const char* machine_id,
                                          bool secure_mode,
                                          ConfigServerEventCallbackFn callback,
                                          void* user_data);
using StopConfigServerClientFn = int (*)();
using IsConfigServerClientConnectedFn = int (*)();
using GetErrorMsgFn = void (*)(const char** out);
using FreeStringFn = void (*)(const char* s);

void assignError(QString* outError, const QString& msg)
{
    if (outError) {
        *outError = msg;
    }
}

#ifdef _WIN32
QString formatWin32Error(DWORD code)
{
    wchar_t* buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
                        | FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD len = ::FormatMessageW(flags, nullptr, code, 0,
                                       reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    QString detail;
    if (len > 0 && buffer) {
        detail = QString::fromWCharArray(buffer, static_cast<int>(len)).trimmed();
        ::LocalFree(buffer);
    }
    if (detail.isEmpty()) {
        return QStringLiteral("Win32 错误码 %1").arg(static_cast<qulonglong>(code));
    }
    return QStringLiteral("%1 (Win32 错误码 %2)").arg(detail).arg(static_cast<qulonglong>(code));
}
#endif

} // namespace

struct EasyTierFfiBridge::Impl {
    mutable std::mutex ffiMutex;
    std::mutex callbackMutex;
    std::atomic<bool> loaded{false};
    QString loadError;
    std::function<void(const QString&)> eventCallback;

#ifdef _WIN32
    HMODULE module = nullptr;
#endif

    ParseConfigFn parseConfig = nullptr;
    RunNetworkInstanceFn runNetworkInstance = nullptr;
    RetainNetworkInstanceFn retainNetworkInstance = nullptr;
    DeleteNetworkInstanceFn deleteNetworkInstance = nullptr;
    ListInstanceFn listInstance = nullptr;
    CollectNetworkInfosFn collectNetworkInfos = nullptr;
    SetTunFdFn setTunFd = nullptr;
    CallJsonRpcFn callJsonRpc = nullptr;
    StartConfigServerClientFn startConfigServerClient = nullptr;
    StopConfigServerClientFn stopConfigServerClient = nullptr;
    IsConfigServerClientConnectedFn isConfigServerClientConnected = nullptr;
    GetErrorMsgFn getErrorMsg = nullptr;
    FreeStringFn freeString = nullptr;

    QString takeLastErrorLocked(const QString& fallback) const
    {
        if (!getErrorMsg || !freeString) {
            return fallback;
        }
        const char* errPtr = nullptr;
        getErrorMsg(&errPtr);
        if (!errPtr) {
            return fallback;
        }
        const QString msg = QString::fromUtf8(errPtr);
        freeString(errPtr);
        return msg.isEmpty() ? fallback : msg;
    }

    template <typename Fn>
    QMap<QString, QString> collectKeyValueMapLocked(Fn fn, const QString& opName,
                                                    QString* outError) const
    {
        QMap<QString, QString> result;
        static constexpr std::size_t kCapacities[] = {128, 512, 2048};
        for (const std::size_t cap : kCapacities) {
            std::vector<FfiKeyValuePair> pairs(cap);
            const int count = fn(pairs.data(), pairs.size());
            if (count < 0) {
                assignError(outError, takeLastErrorLocked(
                                          QStringLiteral("%1 失败").arg(opName)));
                return {};
            }
            const std::size_t validCount = static_cast<std::size_t>(count);
            result.clear();
            for (std::size_t i = 0; i < validCount && i < pairs.size(); ++i) {
                const QString k = pairs[i].key ? QString::fromUtf8(pairs[i].key) : QString();
                const QString v = pairs[i].value ? QString::fromUtf8(pairs[i].value) : QString();
                if (pairs[i].key) {
                    freeString(pairs[i].key);
                }
                if (pairs[i].value) {
                    freeString(pairs[i].value);
                }
                if (!k.isEmpty()) {
                    result.insert(k, v);
                }
            }
            if (validCount < cap) {
                break;
            }
        }
        assignError(outError, QString());
        return result;
    }

    static void onConfigServerEvent(const char* eventJson, void* userData)
    {
        if (!userData) {
            return;
        }
        auto* self = static_cast<Impl*>(userData);
        const QString payload = eventJson ? QString::fromUtf8(eventJson) : QString();
        std::function<void(const QString&)> cb;
        {
            std::lock_guard<std::mutex> lock(self->callbackMutex);
            cb = self->eventCallback;
        }
        if (!cb) {
            return;
        }
        try {
            cb(payload);
        } catch (...) {
            // Never allow C++ exceptions to unwind across the Rust FFI boundary.
        }
    }
};

EasyTierFfiBridge::EasyTierFfiBridge() : m_impl(std::make_unique<Impl>()) {}

EasyTierFfiBridge::~EasyTierFfiBridge()
{
    shutdownAll();
}

bool EasyTierFfiBridge::load(const QString& pluginDir, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QString());
        return true;
    }

#ifndef _WIN32
    m_impl->loadError = QStringLiteral("当前平台不支持动态加载 easytier_ffi.dll");
    assignError(outError, m_impl->loadError);
    return false;
#else
    QString dirPath = pluginDir.trimmed();
    QString dllPath;
    if (dirPath.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive) && QFileInfo::exists(dirPath)) {
        const QFileInfo fi(dirPath);
        dllPath = fi.absoluteFilePath();
        dirPath = fi.absolutePath();
    } else {
        const QDir dir(dirPath);
        dirPath = dir.absolutePath();
        dllPath = dir.filePath(QStringLiteral("easytier_ffi.dll"));
    }

    if (dirPath.isEmpty() || !QFileInfo::exists(dllPath)) {
        m_impl->loadError = QStringLiteral("未找到 easytier_ffi.dll: %1")
                                .arg(QDir::toNativeSeparators(dllPath));
        assignError(outError, m_impl->loadError);
        return false;
    }

    const std::wstring nativeDir = QDir::toNativeSeparators(dirPath).toStdWString();
    const std::wstring nativeDll = QDir::toNativeSeparators(dllPath).toStdWString();

    ::SetDllDirectoryW(nativeDir.c_str());
    HMODULE mod = ::LoadLibraryExW(nativeDll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!mod) {
        const DWORD errCode = ::GetLastError();
        ::SetDllDirectoryW(nullptr);
        m_impl->loadError = QStringLiteral("加载 easytier_ffi.dll 失败: %1")
                                .arg(formatWin32Error(errCode));
        assignError(outError, m_impl->loadError);
        return false;
    }

    QStringList missing;
    auto resolve = [&](auto& target, const char* symbolName) {
        FARPROC proc = ::GetProcAddress(mod, symbolName);
        if (!proc) {
            missing.append(QLatin1String(symbolName));
            return;
        }
        target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(proc);
    };

    resolve(m_impl->parseConfig, "parse_config");
    resolve(m_impl->runNetworkInstance, "run_network_instance");
    resolve(m_impl->retainNetworkInstance, "retain_network_instance");
    resolve(m_impl->deleteNetworkInstance, "delete_network_instance");
    resolve(m_impl->listInstance, "list_instance");
    resolve(m_impl->collectNetworkInfos, "collect_network_infos");
    resolve(m_impl->setTunFd, "set_tun_fd");
    resolve(m_impl->callJsonRpc, "call_json_rpc");
    resolve(m_impl->startConfigServerClient, "start_config_server_client");
    resolve(m_impl->stopConfigServerClient, "stop_config_server_client");
    resolve(m_impl->isConfigServerClientConnected, "is_config_server_client_connected");
    resolve(m_impl->getErrorMsg, "get_error_msg");
    resolve(m_impl->freeString, "free_string");

    if (!missing.isEmpty()) {
        ::FreeLibrary(mod);
        ::SetDllDirectoryW(nullptr);
        m_impl->loadError = QStringLiteral("easytier_ffi.dll 缺少导出符号: %1")
                                .arg(missing.join(QStringLiteral(", ")));
        assignError(outError, m_impl->loadError);
        return false;
    }

    m_impl->module = mod;
    m_impl->loadError.clear();
    m_impl->loaded.store(true, std::memory_order_release);
    assignError(outError, QString());
    return true;
#endif
}

bool EasyTierFfiBridge::isLoaded() const
{
    return m_impl->loaded.load(std::memory_order_acquire);
}

QString EasyTierFfiBridge::loadError() const
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    return m_impl->loadError;
}

bool EasyTierFfiBridge::parseConfig(const QString& toml, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }
    const QByteArray utf8 = toml.toUtf8();
    const int ret = m_impl->parseConfig(utf8.constData());
    if (ret != 0) {
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("配置校验失败")));
        return false;
    }
    assignError(outError, QString());
    return true;
}

bool EasyTierFfiBridge::runNetworkInstance(const QString& toml, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }
    const QByteArray utf8 = toml.toUtf8();
    const int ret = m_impl->runNetworkInstance(utf8.constData());
    if (ret != 0) {
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("启动网络实例失败")));
        return false;
    }
    assignError(outError, QString());
    return true;
}

bool EasyTierFfiBridge::retainNetworkInstances(const QStringList& instanceNames, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }
    std::vector<QByteArray> storage;
    std::vector<const char*> ptrs;
    storage.reserve(static_cast<std::size_t>(instanceNames.size()));
    ptrs.reserve(static_cast<std::size_t>(instanceNames.size()));
    for (const QString& name : instanceNames) {
        if (!name.isEmpty()) {
            storage.push_back(name.toUtf8());
            ptrs.push_back(storage.back().constData());
        }
    }
    const int ret = m_impl->retainNetworkInstance(
        ptrs.empty() ? nullptr : ptrs.data(), ptrs.size());
    if (ret != 0) {
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("保留网络实例失败")));
        return false;
    }
    assignError(outError, QString());
    return true;
}

bool EasyTierFfiBridge::deleteNetworkInstances(const QStringList& instanceNames, QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }
    if (instanceNames.isEmpty()) {
        assignError(outError, QString());
        return true;
    }
    std::vector<QByteArray> storage;
    std::vector<const char*> ptrs;
    storage.reserve(static_cast<std::size_t>(instanceNames.size()));
    ptrs.reserve(static_cast<std::size_t>(instanceNames.size()));
    for (const QString& name : instanceNames) {
        if (!name.isEmpty()) {
            storage.push_back(name.toUtf8());
            ptrs.push_back(storage.back().constData());
        }
    }
    const int ret = m_impl->deleteNetworkInstance(
        ptrs.empty() ? nullptr : ptrs.data(), ptrs.size());
    if (ret != 0) {
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("停止网络实例失败")));
        return false;
    }
    assignError(outError, QString());
    return true;
}

QMap<QString, QString> EasyTierFfiBridge::listInstances(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return {};
    }
    return m_impl->collectKeyValueMapLocked(m_impl->listInstance, QStringLiteral("枚举实例"), outError);
}

QMap<QString, QString> EasyTierFfiBridge::collectNetworkInfosJson(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return {};
    }
    return m_impl->collectKeyValueMapLocked(
        m_impl->collectNetworkInfos, QStringLiteral("采集网络运行态"), outError);
}

bool EasyTierFfiBridge::callJsonRpc(const QString& serviceName,
                                    const QString& methodName,
                                    const QString& domainName,
                                    const QString& payloadJson,
                                    QString* outResponseJson,
                                    QString* outError)
{
    if (outResponseJson) {
        outResponseJson->clear();
    }
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }

    const QByteArray svcUtf8 = serviceName.toUtf8();
    const QByteArray methodUtf8 = methodName.toUtf8();
    const QByteArray domainUtf8 = domainName.toUtf8();
    const QByteArray payloadUtf8 = payloadJson.isEmpty() ? QByteArray("{}") : payloadJson.toUtf8();
    const char* domainPtr = domainName.isEmpty() ? nullptr : domainUtf8.constData();
    const char* respPtr = nullptr;

    const int ret = m_impl->callJsonRpc(
        svcUtf8.constData(),
        methodUtf8.constData(),
        domainPtr,
        payloadUtf8.constData(),
        &respPtr);

    if (ret != 0) {
        if (respPtr) {
            m_impl->freeString(respPtr);
        }
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("JSON-RPC 调用失败")));
        return false;
    }

    if (respPtr) {
        if (outResponseJson) {
            *outResponseJson = QString::fromUtf8(respPtr);
        }
        m_impl->freeString(respPtr);
    }
    assignError(outError, QString());
    return true;
}

VpnPortalSummary EasyTierFfiBridge::fetchVpnPortalInfo(const QString& instanceName,
                                                       QString* outError)
{
    QJsonObject payload;
    const QString trimmedName = instanceName.trimmed();
    if (!trimmedName.isEmpty()) {
        QJsonObject selector;
        selector.insert(QStringLiteral("name"), trimmedName);
        QJsonObject inst;
        inst.insert(QStringLiteral("instance_selector"), selector);
        payload.insert(QStringLiteral("instance"), inst);
    }
    const QString payloadJson = QString::fromUtf8(
        QJsonDocument(payload).toJson(QJsonDocument::Compact));

    QString responseJson;
    QString rpcErr;
    if (!callJsonRpc(QStringLiteral("api.instance.VpnPortalRpcService"),
                     QStringLiteral("get_vpn_portal_info"),
                     QString(),
                     payloadJson,
                     &responseJson,
                     &rpcErr)) {
        VpnPortalSummary summary;
        summary.available = false;
        summary.errorMsg = rpcErr;
        assignError(outError, rpcErr);
        return summary;
    }

    VpnPortalSummary summary = parseVpnPortalInfoJson(responseJson);
    assignError(outError, summary.errorMsg);
    return summary;
}

bool EasyTierFfiBridge::startConfigServerClient(const QString& url,
                                                const QString& hostname,
                                                const QString& machineId,
                                                bool secureMode,
                                                std::function<void(const QString&)> onEvent,
                                                QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        assignError(outError, QStringLiteral("EasyTier FFI 未加载"));
        return false;
    }

    const QByteArray urlUtf8 = url.trimmed().toUtf8();
    const QByteArray hostUtf8 = hostname.trimmed().toUtf8();
    const QByteArray machineIdUtf8 = machineId.trimmed().toUtf8();
    if (urlUtf8.isEmpty()) {
        assignError(outError, QStringLiteral("远程配置服务器地址不能为空"));
        return false;
    }
    if (machineIdUtf8.isEmpty()) {
        assignError(outError, QStringLiteral("机器 ID 不能为空"));
        return false;
    }

    {
        std::lock_guard<std::mutex> cbLock(m_impl->callbackMutex);
        m_impl->eventCallback = std::move(onEvent);
    }

    const char* hostPtr = hostUtf8.isEmpty() ? nullptr : hostUtf8.constData();
    const int ret = m_impl->startConfigServerClient(
        urlUtf8.constData(),
        hostPtr,
        machineIdUtf8.constData(),
        secureMode,
        &Impl::onConfigServerEvent,
        m_impl.get());

    if (ret != 0) {
        {
            std::lock_guard<std::mutex> cbLock(m_impl->callbackMutex);
            m_impl->eventCallback = nullptr;
        }
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("启动远程配置客户端失败")));
        return false;
    }

    assignError(outError, QString());
    return true;
}

bool EasyTierFfiBridge::stopConfigServerClient(QString* outError)
{
    std::lock_guard<std::mutex> lock(m_impl->ffiMutex);
    if (!m_impl->loaded.load(std::memory_order_acquire)) {
        {
            std::lock_guard<std::mutex> cbLock(m_impl->callbackMutex);
            m_impl->eventCallback = nullptr;
        }
        assignError(outError, QString());
        return true;
    }

    const int ret = m_impl->stopConfigServerClient();
    {
        std::lock_guard<std::mutex> cbLock(m_impl->callbackMutex);
        m_impl->eventCallback = nullptr;
    }
    if (ret != 0) {
        assignError(outError, m_impl->takeLastErrorLocked(QStringLiteral("停止远程配置客户端失败")));
        return false;
    }

    assignError(outError, QString());
    return true;
}

bool EasyTierFfiBridge::isConfigServerConnected() const
{
    if (!m_impl->loaded.load(std::memory_order_acquire) || !m_impl->isConfigServerClientConnected) {
        return false;
    }
    return m_impl->isConfigServerClientConnected() == 1;
}

void EasyTierFfiBridge::shutdownAll()
{
    if (!m_impl || !m_impl->loaded.load(std::memory_order_acquire)) {
        return;
    }
    QString ignored;
    stopConfigServerClient(&ignored);
    retainNetworkInstances(QStringList{}, &ignored);
}

} // namespace et
