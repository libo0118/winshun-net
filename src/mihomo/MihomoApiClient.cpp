#include "mihomo/MihomoApiClient.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <string>
#include <type_traits>
#include <vector>

static_assert(std::is_same_v<HINTERNET, void*>, "HINTERNET must be void*");

namespace mh {
namespace {

struct WinHttpHandle {
    HINTERNET h = nullptr;
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
    ~WinHttpHandle()
    {
        if (h) {
            ::WinHttpCloseHandle(h);
        }
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    explicit operator bool() const { return h != nullptr; }
};

struct HttpRequestOptions {
    QString method = QStringLiteral("GET");
    QString url;
    QString userAgent = QStringLiteral("WinShun-Mihomo/0.2.0");
    QString bearerToken;
    QString proxyServer;
    bool bypassProxy = false;
    QByteArray body;
    QString contentType;
    int timeoutMs = 5000;
    bool firstLineOnly = false;
    bool followRedirects = true;
    qsizetype maxBodyBytes = 16 * 1024 * 1024;
};

struct HttpResponse {
    bool ok = false;
    int statusCode = 0;
    QByteArray body;
    QString subscriptionUserinfo;
    QString contentDisposition;
    QString contentType;
    QString error;
};

QString formatWinHttpError(DWORD err)
{
    switch (err) {
    case ERROR_WINHTTP_TIMEOUT:
        return QStringLiteral("请求超时 (ERROR_WINHTTP_TIMEOUT)");
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:
        return QStringLiteral("域名解析失败 (ERROR_WINHTTP_NAME_NOT_RESOLVED)");
    case ERROR_WINHTTP_CANNOT_CONNECT:
        return QStringLiteral("无法连接到目标服务器 (ERROR_WINHTTP_CANNOT_CONNECT)");
    case ERROR_WINHTTP_CONNECTION_ERROR:
        return QStringLiteral("连接中断或重置 (ERROR_WINHTTP_CONNECTION_ERROR)");
    case ERROR_WINHTTP_SECURE_FAILURE:
        return QStringLiteral("TLS/HTTPS 握手或证书校验失败 (ERROR_WINHTTP_SECURE_FAILURE)");
    case ERROR_WINHTTP_INVALID_URL:
        return QStringLiteral("无效的 URL 地址 (ERROR_WINHTTP_INVALID_URL)");
    case ERROR_WINHTTP_UNRECOGNIZED_SCHEME:
        return QStringLiteral("不支持的协议类型 (ERROR_WINHTTP_UNRECOGNIZED_SCHEME)");
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
        return QStringLiteral("服务器返回了无效的 HTTP 响应");
    default:
        return QStringLiteral("WinHTTP 错误 (code %1)").arg(err);
    }
}

QString queryCustomHeader(HINTERNET hRequest, const wchar_t* headerName)
{
    DWORD sizeBytes = 0;
    ::WinHttpQueryHeaders(
        hRequest,
        WINHTTP_QUERY_CUSTOM,
        headerName,
        WINHTTP_NO_OUTPUT_BUFFER,
        &sizeBytes,
        WINHTTP_NO_HEADER_INDEX);
    if (::GetLastError() != ERROR_INSUFFICIENT_BUFFER || sizeBytes == 0) {
        return {};
    }
    std::vector<wchar_t> buf(sizeBytes / sizeof(wchar_t) + 2, L'\0');
    if (!::WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_CUSTOM,
            headerName,
            buf.data(),
            &sizeBytes,
            WINHTTP_NO_HEADER_INDEX)) {
        return {};
    }
    return QString::fromWCharArray(buf.data(), static_cast<int>(sizeBytes / sizeof(wchar_t))).trimmed();
}

QString normalizeWinHttpProxy(const QString& rawProxy)
{
    QString p = rawProxy.trimmed();
    if (p.isEmpty()) {
        return {};
    }
    if (p.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        p = p.mid(7);
    } else if (p.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        p = p.mid(8);
    }
    const qsizetype slash = p.indexOf(QLatin1Char('/'));
    if (slash > 0) {
        p = p.left(slash);
    }
    return p.trimmed();
}

HttpResponse winhttpRequest(const HttpRequestOptions& opts, HINTERNET sharedDirectSession = nullptr)
{
    HttpResponse resp;
    const std::wstring urlW = opts.url.trimmed().toStdWString();
    if (urlW.empty()) {
        resp.error = QStringLiteral("URL 为空");
        return resp;
    }

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = static_cast<DWORD>(-1);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!::WinHttpCrackUrl(urlW.c_str(), static_cast<DWORD>(urlW.size()), 0, &uc)) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    if (uc.nScheme != INTERNET_SCHEME_HTTP && uc.nScheme != INTERNET_SCHEME_HTTPS) {
        resp.error = QStringLiteral("仅支持 HTTP/HTTPS 协议");
        return resp;
    }

    const std::wstring hostW(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring pathAndQueryW;
    if (uc.dwUrlPathLength > 0 && uc.lpszUrlPath) {
        pathAndQueryW.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    } else {
        pathAndQueryW = L"/";
    }
    if (uc.dwExtraInfoLength > 0 && uc.lpszExtraInfo) {
        pathAndQueryW.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }

    const std::wstring uaW = opts.userAgent.toStdWString();
    WinHttpHandle ownedSession;
    HINTERNET activeSession = nullptr;

    if (opts.bypassProxy && sharedDirectSession != nullptr) {
        activeSession = sharedDirectSession;
    } else if (opts.bypassProxy) {
        ownedSession.h = ::WinHttpOpen(
            uaW.c_str(),
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        activeSession = ownedSession.h;
    } else {
        const QString proxyStr = normalizeWinHttpProxy(opts.proxyServer);
        if (!proxyStr.isEmpty()) {
            const std::wstring proxyW = proxyStr.toStdWString();
            ownedSession.h = ::WinHttpOpen(
                uaW.c_str(),
                WINHTTP_ACCESS_TYPE_NAMED_PROXY,
                proxyW.c_str(),
                WINHTTP_NO_PROXY_BYPASS,
                0);
        } else {
#ifdef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
            ownedSession.h = ::WinHttpOpen(
                uaW.c_str(),
                WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                WINHTTP_NO_PROXY_NAME,
                WINHTTP_NO_PROXY_BYPASS,
                0);
#endif
            if (!ownedSession) {
                ownedSession.h = ::WinHttpOpen(
                    uaW.c_str(),
                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                    WINHTTP_NO_PROXY_NAME,
                    WINHTTP_NO_PROXY_BYPASS,
                    0);
            }
        }
        activeSession = ownedSession.h;
    }

    if (!activeSession) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    const int timeoutMs = std::clamp(opts.timeoutMs, 200, 120000);
    if (ownedSession) {
        ::WinHttpSetTimeouts(ownedSession.h, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
    }

    WinHttpHandle hConnect(::WinHttpConnect(activeSession, hostW.c_str(), uc.nPort, 0));
    if (!hConnect) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    const std::wstring methodW = opts.method.toUpper().toStdWString();
    const DWORD openFlags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle hRequest(::WinHttpOpenRequest(
        hConnect.h,
        methodW.c_str(),
        pathAndQueryW.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        openFlags));
    if (!hRequest) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    ::WinHttpSetTimeouts(hRequest.h, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

#ifdef WINHTTP_OPTION_DECOMPRESSION
    if (!opts.firstLineOnly && opts.method.compare(QLatin1String("HEAD"), Qt::CaseInsensitive) != 0) {
        DWORD decompFlags = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
        ::WinHttpSetOption(hRequest.h, WINHTTP_OPTION_DECOMPRESSION, &decompFlags, sizeof(decompFlags));
    }
#endif

    DWORD redirectPolicy = opts.followRedirects
        ? WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS
        : WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    ::WinHttpSetOption(hRequest.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    auto addHeader = [&](const QString& headerLine) {
        const std::wstring w = headerLine.toStdWString();
        ::WinHttpAddRequestHeaders(
            hRequest.h,
            w.c_str(),
            static_cast<DWORD>(w.size()),
            WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    };
    if (!opts.bearerToken.isEmpty()) {
        addHeader(QStringLiteral("Authorization: Bearer %1\r\n").arg(opts.bearerToken));
    }
    if (!opts.contentType.isEmpty()) {
        addHeader(QStringLiteral("Content-Type: %1\r\n").arg(opts.contentType));
    }

    LPVOID bodyPtr = opts.body.isEmpty()
        ? WINHTTP_NO_REQUEST_DATA
        : const_cast<char*>(opts.body.constData());
    const DWORD bodyLen = static_cast<DWORD>(opts.body.size());

    if (!::WinHttpSendRequest(
            hRequest.h,
            WINHTTP_NO_ADDITIONAL_HEADERS,
            0,
            bodyPtr,
            bodyLen,
            bodyLen,
            0)) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    if (!::WinHttpReceiveResponse(hRequest.h, nullptr)) {
        resp.error = formatWinHttpError(::GetLastError());
        return resp;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (::WinHttpQueryHeaders(
            hRequest.h,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX)) {
        resp.statusCode = static_cast<int>(statusCode);
    }

    resp.subscriptionUserinfo = queryCustomHeader(hRequest.h, L"Subscription-Userinfo");
    resp.contentDisposition = queryCustomHeader(hRequest.h, L"Content-Disposition");
    resp.contentType = queryCustomHeader(hRequest.h, L"Content-Type");

    if (opts.method.compare(QLatin1String("HEAD"), Qt::CaseInsensitive) != 0) {
        std::vector<char> chunk(opts.firstLineOnly ? 1024 : 16384);
        for (;;) {
            DWORD toRead = static_cast<DWORD>(chunk.size());
            if (opts.firstLineOnly) {
                DWORD avail = 0;
                if (!::WinHttpQueryDataAvailable(hRequest.h, &avail)) {
                    const DWORD qErr = ::GetLastError();
                    if (resp.body.isEmpty()) {
                        resp.error = formatWinHttpError(qErr);
                        return resp;
                    }
                    break;
                }
                if (avail == 0) {
                    break;
                }
                toRead = std::min<DWORD>(avail, static_cast<DWORD>(chunk.size()));
            }
            DWORD bytesRead = 0;
            if (!::WinHttpReadData(
                    hRequest.h,
                    chunk.data(),
                    toRead,
                    &bytesRead)) {
                const DWORD readErr = ::GetLastError();
                if (resp.body.isEmpty()) {
                    resp.error = formatWinHttpError(readErr);
                    return resp;
                }
                break;
            }
            if (bytesRead == 0) {
                break;
            }
            resp.body.append(chunk.data(), static_cast<qsizetype>(bytesRead));
            if (opts.firstLineOnly) {
                if (resp.body.contains('\n') || resp.body.size() >= 65536) {
                    break;
                }
            } else if (resp.body.size() >= opts.maxBodyBytes) {
                break;
            }
        }
    }

    resp.ok = (resp.statusCode >= 200 && resp.statusCode < 300);
    if (!resp.ok && resp.error.isEmpty()) {
        QString detail;
        const QJsonDocument errDoc = QJsonDocument::fromJson(resp.body);
        if (errDoc.isObject()) {
            detail = errDoc.object().value(QStringLiteral("message")).toString().trimmed();
        }
        if (detail.isEmpty() && !resp.body.isEmpty()) {
            detail = QString::fromUtf8(resp.body.left(240)).trimmed();
        }
        resp.error = detail.isEmpty()
            ? QStringLiteral("HTTP %1").arg(resp.statusCode)
            : QStringLiteral("HTTP %1: %2").arg(resp.statusCode).arg(detail);
    }
    return resp;
}

QString encodePathSegment(const QString& segment)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(segment));
}

QString encodeQueryParam(const QString& value)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(value));
}

bool isProxyGroupType(const QString& type)
{
    return type.compare(QLatin1String("Selector"), Qt::CaseInsensitive) == 0
        || type.compare(QLatin1String("URLTest"), Qt::CaseInsensitive) == 0
        || type.compare(QLatin1String("Fallback"), Qt::CaseInsensitive) == 0
        || type.compare(QLatin1String("LoadBalance"), Qt::CaseInsensitive) == 0;
}

QString parseFilenameFromContentDisposition(const QString& header)
{
    if (header.trimmed().isEmpty()) {
        return {};
    }

    // RFC 5987: filename*=UTF-8''%E4%B8%AD%E6%96%87.yaml
    static const QRegularExpression extRe(
        QStringLiteral("filename\\*\\s*=\\s*(?:UTF-8|utf-8)?''([^;\\r\\n]+)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch extMatch = extRe.match(header);
    if (extMatch.hasMatch()) {
        QString raw = extMatch.captured(1).trimmed();
        raw.remove(QLatin1Char('"'));
        const QString decoded = QUrl::fromPercentEncoding(raw.toUtf8()).trimmed();
        const QString base = QFileInfo(decoded).fileName().trimmed();
        if (!base.isEmpty()) {
            return base;
        }
    }

    // Standard: filename="MyProfile.yaml" or filename=MyProfile.yaml
    static const QRegularExpression stdRe(
        QStringLiteral("filename\\s*=\\s*\"([^\"]+)\"|filename\\s*=\\s*([^;\\r\\n]+)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch stdMatch = stdRe.match(header);
    if (stdMatch.hasMatch()) {
        QString raw = !stdMatch.captured(1).isEmpty() ? stdMatch.captured(1) : stdMatch.captured(2);
        raw = raw.trimmed();
        if (raw.contains(QLatin1Char('%'))) {
            const QString unescaped = QUrl::fromPercentEncoding(raw.toUtf8());
            if (!unescaped.trimmed().isEmpty()) {
                raw = unescaped.trimmed();
            }
        }
        const QString base = QFileInfo(raw).fileName().trimmed();
        if (!base.isEmpty()) {
            return base;
        }
    }

    return {};
}

bool looksLikeYamlConfig(const QString& text)
{
    static const QRegularExpression yamlKeyRe(
        QStringLiteral("(^|\\n)\\s*(proxies|proxy-groups|proxy-providers|rules|mixed-port|port|dns|tun)\\s*:"),
        QRegularExpression::CaseInsensitiveOption);
    return yamlKeyRe.match(text).hasMatch();
}

bool looksLikeBase64NodeList(const QString& text)
{
    QString compact;
    compact.reserve(text.size());
    for (const QChar ch : text) {
        if (!ch.isSpace()) {
            compact.append(ch);
        }
    }
    if (compact.size() < 16) {
        return false;
    }
    for (const QChar ch : compact) {
        const ushort u = ch.unicode();
        const bool isB64 = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')
            || u == '+' || u == '/' || u == '=' || u == '-' || u == '_';
        if (!isB64) {
            return false;
        }
    }

    QByteArray b64 = compact.toLatin1();
    b64.replace('-', '+');
    b64.replace('_', '/');
    while (b64.size() % 4 != 0) {
        b64.append('=');
    }
    const QByteArray decoded = QByteArray::fromBase64(b64);
    if (decoded.isEmpty()) {
        return false;
    }
    const QString decodedText = QString::fromUtf8(decoded);
    static const QRegularExpression uriRe(
        QStringLiteral("(^|\\n)(vmess|vless|ss|ssr|trojan|hysteria|hysteria2|hy2|tuic|socks5?)://"),
        QRegularExpression::CaseInsensitiveOption);
    return uriRe.match(decodedText).hasMatch();
}

QString makeApiUrl(const QString& host, int port, const QString& pathAndQuery)
{
    QString hostPart = host;
    if (hostPart.contains(QLatin1Char(':')) && !hostPart.startsWith(QLatin1Char('['))) {
        hostPart = QStringLiteral("[%1]").arg(hostPart);
    }
    return QStringLiteral("http://%1:%2%3").arg(hostPart).arg(port).arg(pathAndQuery);
}

} // namespace

MihomoApiClient::~MihomoApiClient()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_directSession) {
        ::WinHttpCloseHandle(m_directSession);
        m_directSession = nullptr;
    }
}

void MihomoApiClient::configure(const QString& host, int port, const QString& secret)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_host = host.trimmed().isEmpty() ? QStringLiteral("127.0.0.1") : host.trimmed();
    m_port = (port > 0 && port <= 65535) ? port : 19090;
    m_secret = secret;
}

QString MihomoApiClient::host() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_host;
}

int MihomoApiClient::port() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_port;
}

MihomoApiClient::EndpointSnapshot MihomoApiClient::snapshotEndpoint() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return EndpointSnapshot{m_host, m_port, m_secret};
}

void* MihomoApiClient::ensureDirectSession() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_directSession) {
        m_directSession = ::WinHttpOpen(
            L"WinShun-Mihomo/0.2.0",
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (m_directSession) {
            ::WinHttpSetTimeouts(m_directSession, 5000, 5000, 5000, 5000);
        }
    }
    return m_directSession;
}

bool MihomoApiClient::getVersion(QString* outVersion, QString* outError) const
{
    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/version"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 2500;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("解析 /version 响应失败: %1").arg(err.errorString());
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    QString ver = obj.value(QStringLiteral("version")).toString().trimmed();
    const bool isMeta = obj.value(QStringLiteral("meta")).toBool(false);
    if (ver.isEmpty()) {
        ver = QStringLiteral("Mihomo Meta");
    } else if (isMeta
        && !ver.contains(QLatin1String("Mihomo"), Qt::CaseInsensitive)
        && !ver.contains(QLatin1String("Clash"), Qt::CaseInsensitive)) {
        ver = QStringLiteral("Mihomo Meta %1").arg(ver);
    }

    if (outVersion) {
        *outVersion = ver;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

bool MihomoApiClient::getMode(QString* outMode, QString* outError) const
{
    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/configs"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 3000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("解析 /configs 响应失败: %1").arg(err.errorString());
        }
        return false;
    }

    const QString mode = doc.object().value(QStringLiteral("mode")).toString().trimmed().toLower();
    if (mode != QLatin1String("rule") && mode != QLatin1String("global") && mode != QLatin1String("direct")) {
        if (outError) {
            *outError = QStringLiteral("无效的代理模式: %1").arg(mode);
        }
        return false;
    }

    if (outMode) {
        *outMode = mode;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

bool MihomoApiClient::patchConfig(const QJsonObject& patch, QString* outError) const
{
    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("PATCH");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/configs"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.contentType = QStringLiteral("application/json");
    opts.body = QJsonDocument(patch).toJson(QJsonDocument::Compact);
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

bool MihomoApiClient::getTrafficOnce(quint64* outUpPerSec, quint64* outDownPerSec, QString* outError) const
{
    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/traffic"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 1800;
    opts.firstLineOnly = true;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }

    const qsizetype nl = resp.body.indexOf('\n');
    const QByteArray firstLine = (nl >= 0 ? resp.body.left(nl) : resp.body).trimmed();
    if (firstLine.isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("/traffic 未返回有效数据");
        }
        return false;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(firstLine, &err);
    if (!doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("解析 /traffic JSON 失败: %1").arg(err.errorString());
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    const qint64 up = obj.value(QStringLiteral("up")).toInteger(0);
    const qint64 down = obj.value(QStringLiteral("down")).toInteger(0);
    if (outUpPerSec) {
        *outUpPerSec = static_cast<quint64>(std::max<qint64>(0, up));
    }
    if (outDownPerSec) {
        *outDownPerSec = static_cast<quint64>(std::max<qint64>(0, down));
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

ProxySnapshotResult MihomoApiClient::getProxies() const
{
    ProxySnapshotResult result;

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/proxies"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    result.statusCode = resp.statusCode;
    if (!resp.ok) {
        result.error = resp.error;
        return result;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        result.error = QStringLiteral("解析 /proxies 响应失败: %1").arg(err.errorString());
        return result;
    }

    const QJsonObject proxiesObj = doc.object().value(QStringLiteral("proxies")).toObject();
    if (proxiesObj.isEmpty()) {
        result.ok = true;
        return result;
    }

    // Preserve YAML proxy-group ordering via GLOBAL.all when available, placing GLOBAL itself last
    QStringList orderedGroupNames;
    QSet<QString> seenGroups;

    const QJsonObject globalObj = proxiesObj.value(QStringLiteral("GLOBAL")).toObject();
    if (!globalObj.isEmpty()) {
        const QJsonArray globalAll = globalObj.value(QStringLiteral("all")).toArray();
        for (const QJsonValue& itemVal : globalAll) {
            const QString name = itemVal.toString();
            if (name.isEmpty() || name == QLatin1String("GLOBAL") || seenGroups.contains(name)) {
                continue;
            }
            const QJsonObject candidate = proxiesObj.value(name).toObject();
            if (isProxyGroupType(candidate.value(QStringLiteral("type")).toString())) {
                orderedGroupNames.push_back(name);
                seenGroups.insert(name);
            }
        }
    }

    QStringList remainingNames;
    for (auto it = proxiesObj.constBegin(); it != proxiesObj.constEnd(); ++it) {
        const QString name = it.key();
        if (name == QLatin1String("GLOBAL") || seenGroups.contains(name)) {
            continue;
        }
        const QJsonObject candidate = it.value().toObject();
        if (isProxyGroupType(candidate.value(QStringLiteral("type")).toString())) {
            remainingNames.push_back(name);
            seenGroups.insert(name);
        }
    }
    remainingNames.sort(Qt::CaseInsensitive);
    orderedGroupNames.append(remainingNames);

    if (!globalObj.isEmpty() && isProxyGroupType(globalObj.value(QStringLiteral("type")).toString())) {
        orderedGroupNames.push_back(QStringLiteral("GLOBAL"));
    }

    for (const QString& groupName : orderedGroupNames) {
        const QJsonObject gObj = proxiesObj.value(groupName).toObject();
        ProxyGroupInfo group;
        group.name = groupName;
        group.type = gObj.value(QStringLiteral("type")).toString();
        group.current = gObj.value(QStringLiteral("now")).toString();
        group.selectable = (group.type.compare(QLatin1String("Selector"), Qt::CaseInsensitive) == 0);

        const QJsonArray allArr = gObj.value(QStringLiteral("all")).toArray();
        group.nodes.reserve(allArr.size());
        for (const QJsonValue& nodeVal : allArr) {
            const QString nodeName = nodeVal.toString();
            if (nodeName.isEmpty()) {
                continue;
            }
            const QJsonObject nObj = proxiesObj.value(nodeName).toObject();
            ProxyNodeInfo node;
            node.name = nodeName;
            node.type = nObj.value(QStringLiteral("type")).toString();
            if (node.type.isEmpty()) {
                node.type = QStringLiteral("Unknown");
            }
            node.alive = nObj.value(QStringLiteral("alive")).toBool(true);
            node.selected = (nodeName == group.current);

            const QJsonArray history = nObj.value(QStringLiteral("history")).toArray();
            if (!history.isEmpty()) {
                const QJsonObject latest = history.last().toObject();
                node.delayMs = latest.value(QStringLiteral("delay")).toInt(-1);
            } else {
                node.delayMs = -1;
            }
            group.nodes.push_back(std::move(node));
        }

        result.groups.push_back(std::move(group));
    }

    result.ok = true;
    return result;
}

bool MihomoApiClient::selectProxy(const QString& groupName, const QString& nodeName, QString* outError) const
{
    if (groupName.trimmed().isEmpty() || nodeName.trimmed().isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("代理组或节点名称为空");
        }
        return false;
    }

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("PUT");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/proxies/%1").arg(encodePathSegment(groupName)));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.contentType = QStringLiteral("application/json");
    opts.body = QJsonDocument(QJsonObject{{QStringLiteral("name"), nodeName}}).toJson(QJsonDocument::Compact);
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

int MihomoApiClient::testProxyDelay(
    const QString& nodeName,
    const QString& testUrl,
    int timeoutMs,
    QString* outError) const
{
    if (nodeName.trimmed().isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("节点名称为空");
        }
        return 0;
    }

    const int effectiveTimeout = (timeoutMs > 0) ? timeoutMs : 5000;
    const QString effectiveUrl = testUrl.trimmed().isEmpty()
        ? QStringLiteral("https://www.gstatic.com/generate_204")
        : testUrl.trimmed();

    const QString path = QStringLiteral("/proxies/%1/delay?timeout=%2&url=%3")
        .arg(encodePathSegment(nodeName))
        .arg(effectiveTimeout)
        .arg(encodeQueryParam(effectiveUrl));

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, path);
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = effectiveTimeout + 2500;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return 0;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("解析延迟响应失败: %1").arg(err.errorString());
        }
        return 0;
    }

    const int delay = doc.object().value(QStringLiteral("delay")).toInt(0);
    if (outError) {
        outError->clear();
    }
    return delay > 0 ? delay : 0;
}

QMap<QString, int> MihomoApiClient::testGroupDelay(
    const QString& groupName,
    const QString& testUrl,
    int timeoutMs,
    QString* outError) const
{
    QMap<QString, int> delays;
    if (groupName.trimmed().isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("代理组名称为空");
        }
        return delays;
    }

    const int effectiveTimeout = (timeoutMs > 0) ? timeoutMs : 5000;
    const QString effectiveUrl = testUrl.trimmed().isEmpty()
        ? QStringLiteral("https://www.gstatic.com/generate_204")
        : testUrl.trimmed();

    const QString path = QStringLiteral("/group/%1/delay?timeout=%2&url=%3")
        .arg(encodePathSegment(groupName))
        .arg(effectiveTimeout)
        .arg(encodeQueryParam(effectiveUrl));

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, path);
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = effectiveTimeout + 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return delays;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("解析代理组测速响应失败: %1").arg(err.errorString());
        }
        return delays;
    }

    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const int ms = it.value().toInt(0);
        delays.insert(it.key(), ms > 0 ? ms : 0);
    }

    if (outError) {
        outError->clear();
    }
    return delays;
}

ConnectionsSnapshotResult MihomoApiClient::getConnections() const
{
    ConnectionsSnapshotResult result;

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/connections"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    result.statusCode = resp.statusCode;
    if (!resp.ok) {
        result.error = resp.error;
        return result;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body, &err);
    if (!doc.isObject()) {
        result.error = QStringLiteral("解析 /connections 响应失败: %1").arg(err.errorString());
        return result;
    }

    const QJsonObject root = doc.object();
    result.totalUploadBytes = static_cast<quint64>(std::max<qint64>(0, root.value(QStringLiteral("uploadTotal")).toInteger(0)));
    result.totalDownloadBytes = static_cast<quint64>(std::max<qint64>(0, root.value(QStringLiteral("downloadTotal")).toInteger(0)));

    const QJsonArray arr = root.value(QStringLiteral("connections")).toArray();
    const qsizetype limit = std::min<qsizetype>(arr.size(), 100);
    result.connections.reserve(limit);
    QSet<QString> seenMeshIps;

    for (qsizetype i = 0; i < arr.size(); ++i) {
        const QJsonObject c = arr.at(i).toObject();
        const QJsonObject meta = c.value(QStringLiteral("metadata")).toObject();

        QString procName = meta.value(QStringLiteral("process")).toString().trimmed();
        if (procName.isEmpty()) {
            const QString procPath = meta.value(QStringLiteral("processPath")).toString().trimmed();
            if (!procPath.isEmpty()) {
                procName = QFileInfo(procPath).fileName();
            }
        }
        const QString procLower = procName.toLower();
        if (procLower == QLatin1String("easytierworker.exe")
            || procLower == QLatin1String("easytierplugin.exe")
            || procLower == QLatin1String("easytier-core.exe")) {
            QString dstIp = meta.value(QStringLiteral("destinationIP")).toString().trimmed();
            if (dstIp.isEmpty()) {
                dstIp = meta.value(QStringLiteral("host")).toString().trimmed();
            }
            if (!dstIp.isEmpty() && !seenMeshIps.contains(dstIp)) {
                seenMeshIps.insert(dstIp);
                result.observedMeshOuterIps.append(dstIp);
            }
        }

        if (i >= limit) {
            continue;
        }

        ConnectionItem item;
        item.id = c.value(QStringLiteral("id")).toString();

        QString host = meta.value(QStringLiteral("host")).toString().trimmed();
        if (host.isEmpty()) {
            host = meta.value(QStringLiteral("destinationIP")).toString().trimmed();
        }
        const QString port = meta.value(QStringLiteral("destinationPort")).toString().trimmed();
        if (!host.isEmpty() && !port.isEmpty()) {
            item.host = QStringLiteral("%1:%2").arg(host, port);
        } else {
            item.host = host;
        }

        item.network = meta.value(QStringLiteral("network")).toString().toUpper();
        if (item.network.isEmpty()) {
            item.network = meta.value(QStringLiteral("type")).toString();
        }

        const QString rule = c.value(QStringLiteral("rule")).toString().trimmed();
        const QString rulePayload = c.value(QStringLiteral("rulePayload")).toString().trimmed();
        if (!rule.isEmpty() && !rulePayload.isEmpty()) {
            item.rule = QStringLiteral("%1(%2)").arg(rule, rulePayload);
        } else {
            item.rule = rule;
        }

        QStringList chainList;
        const QJsonArray chainsArr = c.value(QStringLiteral("chains")).toArray();
        chainList.reserve(chainsArr.size());
        for (qsizetype j = chainsArr.size() - 1; j >= 0; --j) {
            const QString ch = chainsArr.at(j).toString().trimmed();
            if (!ch.isEmpty()) {
                chainList.push_back(ch);
            }
        }
        item.chains = chainList.join(QStringLiteral(" -> "));

        item.processName = procName;

        item.uploadBytes = static_cast<quint64>(std::max<qint64>(0, c.value(QStringLiteral("upload")).toInteger(0)));
        item.downloadBytes = static_cast<quint64>(std::max<qint64>(0, c.value(QStringLiteral("download")).toInteger(0)));
        item.startTime = c.value(QStringLiteral("start")).toString();

        result.connections.push_back(std::move(item));
    }

    result.ok = true;
    return result;
}

bool MihomoApiClient::closeAllConnections(QString* outError) const
{
    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("DELETE");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/connections"));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

bool MihomoApiClient::closeConnection(const QString& connId, QString* outError) const
{
    if (connId.trimmed().isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("连接 ID 为空");
        }
        return false;
    }

    const EndpointSnapshot ep = snapshotEndpoint();
    HttpRequestOptions opts;
    opts.method = QStringLiteral("DELETE");
    opts.url = makeApiUrl(ep.host, ep.port, QStringLiteral("/connections/%1").arg(encodePathSegment(connId)));
    opts.bearerToken = ep.secret;
    opts.bypassProxy = true;
    opts.timeoutMs = 4000;

    const HttpResponse resp = winhttpRequest(opts, static_cast<HINTERNET>(ensureDirectSession()));
    if (!resp.ok) {
        if (outError) {
            *outError = resp.error;
        }
        return false;
    }
    if (outError) {
        outError->clear();
    }
    return true;
}

SubscriptionFetchResult MihomoApiClient::downloadSubscription(
    const QString& url,
    const QString& proxyServer,
    int timeoutMs)
{
    SubscriptionFetchResult result;
    const QString cleanUrl = url.trimmed();
    if (!cleanUrl.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        && !cleanUrl.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        result.error = QStringLiteral("订阅地址必须以 http:// 或 https:// 开头");
        return result;
    }

    HttpRequestOptions opts;
    opts.method = QStringLiteral("GET");
    opts.url = cleanUrl;
    opts.userAgent = QStringLiteral("clash.meta/1.19.35 FlClash/0.8.90");
    opts.proxyServer = proxyServer;
    opts.bypassProxy = false;
    opts.timeoutMs = (timeoutMs > 0) ? timeoutMs : 15000;
    opts.followRedirects = true;

    const HttpResponse resp = winhttpRequest(opts);
    if (!resp.ok) {
        result.error = resp.error.isEmpty()
            ? QStringLiteral("拉取订阅失败 (HTTP %1)").arg(resp.statusCode)
            : resp.error;
        return result;
    }

    if (!resp.subscriptionUserinfo.isEmpty()) {
        result.usage = parseSubscriptionUserinfo(resp.subscriptionUserinfo);
    }
    result.suggestedName = parseFilenameFromContentDisposition(resp.contentDisposition);

    QByteArray raw = resp.body;
    if (raw.startsWith("\xEF\xBB\xBF")) {
        raw.remove(0, 3);
    }
    const QString text = QString::fromUtf8(raw);
    if (text.trimmed().isEmpty()) {
        result.error = QStringLiteral("订阅返回内容为空");
        return result;
    }

    const QString headLower = text.trimmed().left(256).toLower();
    if (headLower.startsWith(QLatin1String("<!doctype html")) || headLower.startsWith(QLatin1String("<html"))) {
        result.error = QStringLiteral("订阅返回了 HTML 页面而非 Clash/Mihomo YAML 配置，请检查订阅链接是否有效");
        return result;
    }

    if (!looksLikeYamlConfig(text) && looksLikeBase64NodeList(text)) {
        result.yamlContent = text;
        result.error = QStringLiteral("订阅返回的是纯 Base64 节点列表而非 Clash/Mihomo YAML 配置，请改用 Clash/Mihomo 订阅链接");
        return result;
    }

    result.ok = true;
    result.yamlContent = text;
    return result;
}

int MihomoApiClient::probeHttpsEndpointLatency(
    const QString& url,
    const QString& proxyServer,
    int timeoutMs)
{
    const QString cleanUrl = url.trimmed();
    if (cleanUrl.isEmpty()) {
        return -1;
    }

    HttpRequestOptions opts;
    opts.method = QStringLiteral("HEAD");
    opts.url = cleanUrl;
    opts.userAgent = QStringLiteral("clash.meta/1.19.35 FlClash/0.8.90");
    opts.proxyServer = proxyServer;
    opts.bypassProxy = false;
    opts.timeoutMs = (timeoutMs > 0) ? timeoutMs : 3500;
    opts.followRedirects = false;
    opts.maxBodyBytes = 4096;

    QElapsedTimer timer;
    timer.start();
    const HttpResponse resp = winhttpRequest(opts);
    if (resp.statusCode <= 0) {
        return -1;
    }
    return std::max(1, static_cast<int>(timer.elapsed()));
}

} // namespace mh
