#include "mihomo/SystemProxy.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wininet.h>

#ifdef _MSC_VER
#pragma comment(lib, "advapi32.lib")
#endif

#include <string>
#include <vector>

namespace mh {
namespace {

constexpr wchar_t kInternetSettingsKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";

QString readRegStringValue(HKEY hKey, const wchar_t* valueName)
{
    DWORD type = 0;
    DWORD byteSize = 0;
    const LONG rc1 = ::RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &byteSize);
    if (rc1 != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || byteSize == 0) {
        return {};
    }
    std::vector<wchar_t> buf((byteSize / sizeof(wchar_t)) + 2, L'\0');
    DWORD readBytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    const LONG rc2 = ::RegQueryValueExW(
        hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &readBytes);
    if (rc2 != ERROR_SUCCESS) {
        return {};
    }
    return QString::fromWCharArray(buf.data());
}

LONG writeRegStringValue(HKEY hKey, const wchar_t* valueName, const QString& value)
{
    const std::wstring wide = value.toStdWString();
    const DWORD byteSize = static_cast<DWORD>((wide.size() + 1) * sizeof(wchar_t));
    return ::RegSetValueExW(
        hKey, valueName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(wide.c_str()), byteSize);
}

void notifyInternetSettingsChanged()
{
    ::InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    ::InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
}

} // namespace

QString defaultProxyOverrideList()
{
    return QStringLiteral(
        "localhost;127.*;10.*;172.16.*;172.17.*;172.18.*;172.19.*;172.20.*;172.21.*;"
        "172.22.*;172.23.*;172.24.*;172.25.*;172.26.*;172.27.*;172.28.*;172.29.*;"
        "172.30.*;172.31.*;192.168.*;*.local;*.lan;*.siasunagv.cn;*.coder-libo.com;<local>");
}

SystemProxyState readSystemProxyState()
{
    SystemProxyState state;
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kInternetSettingsKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return state;
    }

    DWORD enabledVal = 0;
    DWORD type = 0;
    DWORD size = sizeof(enabledVal);
    if (::RegQueryValueExW(hKey, L"ProxyEnable", nullptr, &type,
                           reinterpret_cast<LPBYTE>(&enabledVal), &size) == ERROR_SUCCESS
        && type == REG_DWORD) {
        state.enabled = (enabledVal != 0);
    }

    state.server = readRegStringValue(hKey, L"ProxyServer");
    state.overrideList = readRegStringValue(hKey, L"ProxyOverride");
    ::RegCloseKey(hKey);
    return state;
}

bool applySystemProxy(const QString& hostPort, const QString& overrideList, QString* outError)
{
    const QString trimmedServer = hostPort.trimmed();
    if (trimmedServer.isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("代理服务器地址为空");
        }
        return false;
    }

    HKEY hKey = nullptr;
    LONG rc = ::RegOpenKeyExW(HKEY_CURRENT_USER, kInternetSettingsKey, 0, KEY_SET_VALUE, &hKey);
    if (rc != ERROR_SUCCESS) {
        if (outError) {
            *outError = QStringLiteral("打开注册表 Internet Settings 失败 (code=%1)").arg(rc);
        }
        return false;
    }

    const QString effectiveOverride = overrideList.trimmed().isEmpty()
        ? defaultProxyOverrideList()
        : overrideList.trimmed();

    const DWORD enableVal = 1;
    rc = ::RegSetValueExW(
        hKey, L"ProxyEnable", 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&enableVal), sizeof(enableVal));
    if (rc == ERROR_SUCCESS) {
        rc = writeRegStringValue(hKey, L"ProxyServer", trimmedServer);
    }
    if (rc == ERROR_SUCCESS) {
        rc = writeRegStringValue(hKey, L"ProxyOverride", effectiveOverride);
    }
    ::RegCloseKey(hKey);

    if (rc != ERROR_SUCCESS) {
        if (outError) {
            *outError = QStringLiteral("写入系统代理注册表失败 (code=%1)").arg(rc);
        }
        return false;
    }

    notifyInternetSettingsChanged();
    return true;
}

bool clearSystemProxy(QString* outError)
{
    HKEY hKey = nullptr;
    LONG rc = ::RegOpenKeyExW(HKEY_CURRENT_USER, kInternetSettingsKey, 0, KEY_SET_VALUE, &hKey);
    if (rc != ERROR_SUCCESS) {
        if (outError) {
            *outError = QStringLiteral("打开注册表 Internet Settings 失败 (code=%1)").arg(rc);
        }
        return false;
    }

    const DWORD enableVal = 0;
    rc = ::RegSetValueExW(
        hKey, L"ProxyEnable", 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&enableVal), sizeof(enableVal));
    if (rc == ERROR_SUCCESS) {
        writeRegStringValue(hKey, L"ProxyServer", QString());
    }
    ::RegCloseKey(hKey);

    if (rc != ERROR_SUCCESS) {
        if (outError) {
            *outError = QStringLiteral("关闭系统代理失败 (code=%1)").arg(rc);
        }
        return false;
    }

    notifyInternetSettingsChanged();
    return true;
}

bool flushWindowsDnsCache()
{
    HMODULE dnsMod = ::LoadLibraryW(L"dnsapi.dll");
    if (!dnsMod) {
        return false;
    }
    using DnsFlushResolverCacheFn = BOOL(WINAPI*)();
    const auto flushFn = reinterpret_cast<DnsFlushResolverCacheFn>(
        ::GetProcAddress(dnsMod, "DnsFlushResolverCache"));
    bool ok = false;
    if (flushFn) {
        ok = (flushFn() != FALSE);
    }
    ::FreeLibrary(dnsMod);
    return ok;
}

} // namespace mh
