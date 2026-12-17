#include "mihomo/MihomoProcess.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace mh {
namespace {

QString quoteWindowsArg(const QString& arg)
{
    if (arg.isEmpty()) {
        return QStringLiteral("\"\"");
    }
    bool needsQuotes = false;
    for (const QChar ch : arg) {
        if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t') || ch == QLatin1Char('"')) {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return arg;
    }

    QString out;
    out.reserve(arg.size() + 4);
    out.append(QLatin1Char('"'));
    int backslashes = 0;
    for (const QChar ch : arg) {
        if (ch == QLatin1Char('\\')) {
            ++backslashes;
        } else if (ch == QLatin1Char('"')) {
            out.append(QString(backslashes * 2 + 1, QLatin1Char('\\')));
            out.append(QLatin1Char('"'));
            backslashes = 0;
        } else {
            if (backslashes > 0) {
                out.append(QString(backslashes, QLatin1Char('\\')));
                backslashes = 0;
            }
            out.append(ch);
        }
    }
    if (backslashes > 0) {
        out.append(QString(backslashes * 2, QLatin1Char('\\')));
    }
    out.append(QLatin1Char('"'));
    return out;
}

QString buildCommandLine(const QString& exePath, const QStringList& args)
{
    QStringList parts;
    parts.reserve(args.size() + 1);
    parts.push_back(quoteWindowsArg(QDir::toNativeSeparators(exePath)));
    for (const QString& arg : args) {
        parts.push_back(quoteWindowsArg(arg));
    }
    return parts.join(QLatin1Char(' '));
}

QString stripAnsiEscapes(const QString& input)
{
    static const QRegularExpression ansiRe(QStringLiteral("\\x1B\\[[0-9;?]*[ -/]*[@-~]"));
    QString out = input;
    out.remove(ansiRe);
    return out;
}

QString parseLogLevel(const QString& line)
{
    static const QRegularExpression kvRe(
        QStringLiteral("(?:^|\\s)level\\s*=\\s*\"?([a-zA-Z]+)\"?"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = kvRe.match(line);
    if (m.hasMatch()) {
        const QString lvl = m.captured(1).toLower();
        if (lvl == QLatin1String("warning") || lvl == QLatin1String("warn")) {
            return QStringLiteral("warn");
        }
        if (lvl == QLatin1String("error") || lvl == QLatin1String("fatal") || lvl == QLatin1String("panic")) {
            return QStringLiteral("error");
        }
        if (lvl == QLatin1String("debug") || lvl == QLatin1String("trace")) {
            return QStringLiteral("debug");
        }
        return QStringLiteral("info");
    }

    const QString lower = line.toLower();
    if (lower.contains(QLatin1String("[fatal]")) || lower.contains(QLatin1String("[error]"))
        || lower.contains(QLatin1String("fatal:")) || lower.contains(QLatin1String("error:"))) {
        return QStringLiteral("error");
    }
    if (lower.contains(QLatin1String("[warn]")) || lower.contains(QLatin1String("[warning]"))) {
        return QStringLiteral("warn");
    }
    if (lower.contains(QLatin1String("[debug]"))) {
        return QStringLiteral("debug");
    }
    return QStringLiteral("info");
}

QString formatWin32Error(DWORD code)
{
    wchar_t* msgBuf = nullptr;
    const DWORD len = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        code,
        0,
        reinterpret_cast<LPWSTR>(&msgBuf),
        0,
        nullptr);
    QString msg;
    if (len > 0 && msgBuf) {
        msg = QString::fromWCharArray(msgBuf, static_cast<int>(len)).trimmed();
        ::LocalFree(msgBuf);
    }
    if (msg.isEmpty()) {
        return QStringLiteral("Win32 error %1").arg(code);
    }
    return QStringLiteral("%1 (code %2)").arg(msg).arg(code);
}

HANDLE createKillOnCloseJob()
{
    HANDLE hJob = ::CreateJobObjectW(nullptr, nullptr);
    if (!hJob) {
        return nullptr;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!::SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &info, sizeof(info))) {
        ::CloseHandle(hJob);
        return nullptr;
    }
    return hJob;
}

std::vector<wchar_t> buildChildEnvBlock(int goMemLimitMiB)
{
    if (goMemLimitMiB <= 0) {
        return {};
    }

    LPWCH rawEnv = ::GetEnvironmentStringsW();
    std::vector<std::wstring> entries;
    if (rawEnv) {
        for (const wchar_t* p = rawEnv; *p != L'\0'; ) {
            const std::wstring item(p);
            p += item.size() + 1;
            const std::size_t eq = item.find(L'=');
            if (eq != std::wstring::npos && eq > 0) {
                const QString key = QString::fromStdWString(item.substr(0, eq));
                if (key.compare(QLatin1String("GOMEMLIMIT"), Qt::CaseInsensitive) == 0
                    || key.compare(QLatin1String("GOGC"), Qt::CaseInsensitive) == 0) {
                    continue;
                }
            }
            entries.push_back(item);
        }
        ::FreeEnvironmentStringsW(rawEnv);
    }

    entries.push_back(QStringLiteral("GOMEMLIMIT=%1MiB").arg(goMemLimitMiB).toStdWString());
    entries.push_back(std::wstring(L"GOGC=50"));

    std::sort(entries.begin(), entries.end(), [](const std::wstring& a, const std::wstring& b) {
        const std::size_t eqA = a.find(L'=', a.empty() ? 0 : (a[0] == L'=' ? 1 : 0));
        const std::size_t eqB = b.find(L'=', b.empty() ? 0 : (b[0] == L'=' ? 1 : 0));
        const std::wstring keyA = (eqA == std::wstring::npos) ? a : a.substr(0, eqA);
        const std::wstring keyB = (eqB == std::wstring::npos) ? b : b.substr(0, eqB);
        return ::_wcsicmp(keyA.c_str(), keyB.c_str()) < 0;
    });

    std::vector<wchar_t> block;
    std::size_t totalChars = 1;
    for (const std::wstring& entry : entries) {
        totalChars += entry.size() + 1;
    }
    block.reserve(totalChars);
    for (const std::wstring& entry : entries) {
        block.insert(block.end(), entry.begin(), entry.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

bool spawnWithCapturedPipe(
    const QString& exePath,
    const QStringList& args,
    const QString& workDir,
    bool startSuspended,
    PROCESS_INFORMATION* outPi,
    HANDLE* outPipeRead,
    QString* outError,
    const std::vector<wchar_t>* envBlock = nullptr)
{
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE pipeRead = nullptr;
    HANDLE pipeWrite = nullptr;
    if (!::CreatePipe(&pipeRead, &pipeWrite, &sa, 0)) {
        if (outError) {
            *outError = QStringLiteral("创建管道失败: %1").arg(formatWin32Error(::GetLastError()));
        }
        return false;
    }
    ::SetHandleInformation(pipeRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE nulRead = ::CreateFileW(
        L"NUL",
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        &sa,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    const QString cmdLineStr = buildCommandLine(exePath, args);
    std::wstring cmdLine = cmdLineStr.toStdWString();
    cmdLine.push_back(L'\0');

    std::wstring workDirW;
    const wchar_t* workDirPtr = nullptr;
    if (!workDir.trimmed().isEmpty()) {
        workDirW = QDir::toNativeSeparators(workDir.trimmed()).toStdWString();
        workDirPtr = workDirW.c_str();
    }

    STARTUPINFOEXW siEx{};
    siEx.StartupInfo.cb = sizeof(siEx);
    siEx.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    siEx.StartupInfo.wShowWindow = SW_HIDE;
    siEx.StartupInfo.hStdInput = (nulRead != INVALID_HANDLE_VALUE) ? nulRead : nullptr;
    siEx.StartupInfo.hStdOutput = pipeWrite;
    siEx.StartupInfo.hStdError = pipeWrite;

    std::vector<HANDLE> inheritList;
    inheritList.push_back(pipeWrite);
    if (nulRead != INVALID_HANDLE_VALUE) {
        inheritList.push_back(nulRead);
    }

    std::vector<BYTE> attrBuf;
    bool hasAttrList = false;
    SIZE_T attrSize = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    if (attrSize > 0) {
        attrBuf.resize(attrSize);
        auto* attrList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
        if (::InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize)) {
            if (::UpdateProcThreadAttribute(
                    attrList,
                    0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    inheritList.data(),
                    inheritList.size() * sizeof(HANDLE),
                    nullptr,
                    nullptr)) {
                siEx.lpAttributeList = attrList;
                hasAttrList = true;
            } else {
                ::DeleteProcThreadAttributeList(attrList);
            }
        }
    }

    DWORD flags = CREATE_NO_WINDOW;
    if (startSuspended) {
        flags |= CREATE_SUSPENDED;
    }
    if (hasAttrList) {
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    } else {
        siEx.StartupInfo.cb = sizeof(STARTUPINFOW);
    }

    LPVOID envPtr = nullptr;
    if (envBlock && !envBlock->empty()) {
        flags |= CREATE_UNICODE_ENVIRONMENT;
        envPtr = const_cast<wchar_t*>(envBlock->data());
    }

    PROCESS_INFORMATION pi{};
    const BOOL ok = ::CreateProcessW(
        nullptr,
        cmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        flags,
        envPtr,
        workDirPtr,
        &siEx.StartupInfo,
        &pi);
    const DWORD lastErr = ok ? 0 : ::GetLastError();

    if (hasAttrList && siEx.lpAttributeList) {
        ::DeleteProcThreadAttributeList(siEx.lpAttributeList);
    }
    ::CloseHandle(pipeWrite);
    if (nulRead != INVALID_HANDLE_VALUE) {
        ::CloseHandle(nulRead);
    }

    if (!ok) {
        ::CloseHandle(pipeRead);
        if (outError) {
            *outError = QStringLiteral("启动 mihomo 进程失败: %1").arg(formatWin32Error(lastErr));
        }
        return false;
    }

    *outPi = pi;
    *outPipeRead = pipeRead;
    return true;
}

bool runShortCommand(
    const QString& exePath,
    const QStringList& args,
    const QString& workDir,
    DWORD timeoutMs,
    DWORD* outExitCode,
    QString* outCombinedOutput,
    QString* outLaunchError)
{
    PROCESS_INFORMATION pi{};
    HANDLE pipeRead = nullptr;
    if (!spawnWithCapturedPipe(exePath, args, workDir, true, &pi, &pipeRead, outLaunchError)) {
        return false;
    }

    HANDLE hJob = createKillOnCloseJob();
    if (hJob) {
        if (!::AssignProcessToJobObject(hJob, pi.hProcess)) {
            ::CloseHandle(hJob);
            hJob = nullptr;
        }
    }
    ::ResumeThread(pi.hThread);
    ::CloseHandle(pi.hThread);

    std::string rawOut;
    std::thread reader([pipeRead, &rawOut]() {
        char buf[4096];
        for (;;) {
            DWORD got = 0;
            if (!::ReadFile(pipeRead, buf, sizeof(buf), &got, nullptr) || got == 0) {
                break;
            }
            if (rawOut.size() < 256 * 1024) {
                rawOut.append(buf, got);
            }
        }
    });

    const DWORD waitRes = ::WaitForSingleObject(pi.hProcess, timeoutMs);
    bool timedOut = false;
    if (waitRes == WAIT_TIMEOUT) {
        timedOut = true;
        if (hJob) {
            ::TerminateJobObject(hJob, 1);
        }
        ::TerminateProcess(pi.hProcess, 1);
        ::WaitForSingleObject(pi.hProcess, 1500);
        ::CancelIoEx(pipeRead, nullptr);
    }

    DWORD exitCode = 1;
    if (!timedOut) {
        ::GetExitCodeProcess(pi.hProcess, &exitCode);
    }

    if (reader.joinable()) {
        reader.join();
    }
    ::CloseHandle(pipeRead);
    ::CloseHandle(pi.hProcess);
    if (hJob) {
        ::CloseHandle(hJob);
    }

    if (outCombinedOutput) {
        *outCombinedOutput = stripAnsiEscapes(QString::fromUtf8(rawOut.data(), static_cast<qsizetype>(rawOut.size())));
    }
    if (timedOut) {
        if (outLaunchError) {
            *outLaunchError = QStringLiteral("命令执行超时 (%1 ms)").arg(timeoutMs);
        }
        return false;
    }
    if (outExitCode) {
        *outExitCode = exitCode;
    }
    return true;
}

struct EnumCloseCtx {
    DWORD pid = 0;
    bool posted = false;
};

BOOL CALLBACK postCloseToPidWindows(HWND hwnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<EnumCloseCtx*>(lParam);
    DWORD windowPid = 0;
    ::GetWindowThreadProcessId(hwnd, &windowPid);
    if (windowPid == ctx->pid) {
        ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        ctx->posted = true;
    }
    return TRUE;
}

QString pickMostUsefulErrorLine(const QStringList& lines)
{
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        const QString trimmed = it->trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        const QString lvl = parseLogLevel(trimmed);
        if (lvl == QLatin1String("error")) {
            return trimmed;
        }
    }
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        const QString trimmed = it->trimmed();
        if (!trimmed.isEmpty()) {
            return trimmed;
        }
    }
    return {};
}

} // namespace

struct MihomoProcess::Impl {
    mutable std::mutex mutex;
    QString exePath;
    LogCallback logCallback;

    HANDLE hJob = nullptr;
    HANDLE hProcess = nullptr;
    HANDLE pipeRead = nullptr;
    quint32 pid = 0;
    qint64 startedAtEpochMs = 0;
    QString lastError;
    std::deque<QString> recentLines;
    std::atomic<bool> stopping{false};
    std::thread readerThread;

    void pushRecentLineLocked(const QString& line)
    {
        recentLines.push_back(line);
        while (recentLines.size() > 32) {
            recentLines.pop_front();
        }
    }

    QStringList snapshotRecentLinesLocked() const
    {
        QStringList out;
        out.reserve(static_cast<qsizetype>(recentLines.size()));
        for (const QString& l : recentLines) {
            out.push_back(l);
        }
        return out;
    }
};

MihomoProcess::MihomoProcess()
    : m_impl(std::make_unique<Impl>())
{
}

MihomoProcess::~MihomoProcess()
{
    stop();
}

void MihomoProcess::setExecutablePath(const QString& exePath)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->exePath = QDir::cleanPath(exePath.trimmed());
}

QString MihomoProcess::executablePath() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->exePath;
}

bool MihomoProcess::executableExists() const
{
    const QString path = executablePath();
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo fi(path);
    return fi.exists() && fi.isFile();
}

void MihomoProcess::setLogCallback(LogCallback cb)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->logCallback = std::move(cb);
}

bool MihomoProcess::validateConfig(const QString& workDir, const QString& configPath, QString* outError) const
{
    const QString exe = executablePath();
    if (exe.isEmpty() || !QFileInfo::exists(exe)) {
        if (outError) {
            *outError = QStringLiteral("未找到 mihomo 可执行文件: %1").arg(exe);
        }
        return false;
    }
    if (configPath.trimmed().isEmpty() || !QFileInfo::exists(configPath)) {
        if (outError) {
            *outError = QStringLiteral("配置文件不存在: %1").arg(configPath);
        }
        return false;
    }

    const QStringList args{
        QStringLiteral("-t"),
        QStringLiteral("-d"),
        QDir::toNativeSeparators(workDir),
        QStringLiteral("-f"),
        QDir::toNativeSeparators(configPath)
    };

    DWORD exitCode = 1;
    QString output;
    QString launchError;
    if (!runShortCommand(exe, args, workDir, 45000, &exitCode, &output, &launchError)) {
        if (outError) {
            *outError = launchError;
        }
        return false;
    }

    if (exitCode == 0) {
        if (outError) {
            outError->clear();
        }
        return true;
    }

    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QString detail = pickMostUsefulErrorLine(lines);
    if (detail.isEmpty()) {
        detail = QStringLiteral("配置校验失败，退出码 %1").arg(exitCode);
    }
    if (outError) {
        *outError = detail;
    }
    return false;
}

QString MihomoProcess::queryCoreVersion() const
{
    const QString exe = executablePath();
    if (exe.isEmpty() || !QFileInfo::exists(exe)) {
        return {};
    }

    DWORD exitCode = 1;
    QString output;
    QString launchError;
    if (!runShortCommand(exe, {QStringLiteral("-v")}, QFileInfo(exe).absolutePath(), 4000, &exitCode, &output, &launchError)) {
        return {};
    }

    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        static const QRegularExpression verRe(
            QStringLiteral("^((?:Mihomo|Clash)[^\\r\\n]*?\\bv[0-9A-Za-z._-]+)"),
            QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch m = verRe.match(line);
        if (m.hasMatch()) {
            return m.captured(1).trimmed();
        }
        return line;
    }
    return {};
}

bool MihomoProcess::start(const QString& workDir, const QString& configPath, QString* outError, int goMemLimitMiB)
{
    stop();

    const QString exe = executablePath();
    if (exe.isEmpty() || !QFileInfo::exists(exe)) {
        const QString err = QStringLiteral("未找到 mihomo 可执行文件: %1").arg(exe);
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            m_impl->lastError = err;
        }
        if (outError) {
            *outError = err;
        }
        return false;
    }

    if (configPath.trimmed().isEmpty() || !QFileInfo::exists(configPath)) {
        const QString err = QStringLiteral("运行配置文件不存在: %1").arg(configPath);
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            m_impl->lastError = err;
        }
        if (outError) {
            *outError = err;
        }
        return false;
    }

    QDir().mkpath(workDir);

    const QStringList args{
        QStringLiteral("-d"),
        QDir::toNativeSeparators(workDir),
        QStringLiteral("-f"),
        QDir::toNativeSeparators(configPath)
    };

    const std::vector<wchar_t> envBlock = buildChildEnvBlock(goMemLimitMiB);

    PROCESS_INFORMATION pi{};
    HANDLE pipeRead = nullptr;
    QString launchError;
    if (!spawnWithCapturedPipe(
            exe,
            args,
            workDir,
            true,
            &pi,
            &pipeRead,
            &launchError,
            envBlock.empty() ? nullptr : &envBlock)) {
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            m_impl->lastError = launchError;
        }
        if (outError) {
            *outError = launchError;
        }
        return false;
    }

    HANDLE hJob = createKillOnCloseJob();
    if (hJob) {
        if (!::AssignProcessToJobObject(hJob, pi.hProcess)) {
            ::CloseHandle(hJob);
            hJob = nullptr;
        }
    }

    ::ResumeThread(pi.hThread);
    ::CloseHandle(pi.hThread);

    Impl* impl = m_impl.get();
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->hJob = hJob;
        m_impl->hProcess = pi.hProcess;
        m_impl->pipeRead = pipeRead;
        m_impl->pid = static_cast<quint32>(pi.dwProcessId);
        m_impl->startedAtEpochMs = QDateTime::currentMSecsSinceEpoch();
        m_impl->lastError.clear();
        m_impl->recentLines.clear();
        m_impl->stopping.store(false, std::memory_order_release);
        m_impl->readerThread = std::thread([impl, pipeRead]() {
            std::string buffer;
            char chunk[4096];

            auto emitLine = [impl](const std::string& raw) {
                const QString cleaned = stripAnsiEscapes(
                    QString::fromUtf8(raw.data(), static_cast<qsizetype>(raw.size()))).trimmed();
                if (cleaned.isEmpty()) {
                    return;
                }
                const QString level = parseLogLevel(cleaned);
                LogCallback cb;
                {
                    std::lock_guard<std::mutex> lock(impl->mutex);
                    impl->pushRecentLineLocked(cleaned);
                    cb = impl->logCallback;
                }
                if (cb) {
                    cb(level, cleaned);
                }
            };

            for (;;) {
                DWORD got = 0;
                if (!::ReadFile(pipeRead, chunk, sizeof(chunk), &got, nullptr) || got == 0) {
                    break;
                }
                buffer.append(chunk, got);
                for (;;) {
                    const std::size_t nl = buffer.find('\n');
                    if (nl == std::string::npos) {
                        break;
                    }
                    std::string line = buffer.substr(0, nl);
                    buffer.erase(0, nl + 1);
                    if (!line.empty() && line.back() == '\r') {
                        line.pop_back();
                    }
                    emitLine(line);
                }
            }

            if (!buffer.empty()) {
                if (buffer.back() == '\r') {
                    buffer.pop_back();
                }
                emitLine(buffer);
            }
        });
    }

    // Brief health check to catch immediate startup crash (e.g., port conflict / invalid YAML / TUN failure)
    const DWORD waitRes = ::WaitForSingleObject(pi.hProcess, 150);
    if (waitRes == WAIT_OBJECT_0) {
        DWORD exitCode = 1;
        ::GetExitCodeProcess(pi.hProcess, &exitCode);

        // Give reader thread a moment to drain the final stderr/stdout lines before tearing down
        std::thread readerToJoin;
        HANDLE procToClose = nullptr;
        HANDLE jobToClose = nullptr;
        HANDLE pipeToClose = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            m_impl->stopping.store(true, std::memory_order_release);
            procToClose = m_impl->hProcess;
            jobToClose = m_impl->hJob;
            pipeToClose = m_impl->pipeRead;
            m_impl->hProcess = nullptr;
            m_impl->hJob = nullptr;
            m_impl->pipeRead = nullptr;
            m_impl->pid = 0;
            m_impl->startedAtEpochMs = 0;
            readerToJoin = std::move(m_impl->readerThread);
        }

        if (jobToClose) {
            ::TerminateJobObject(jobToClose, exitCode);
        }
        if (readerToJoin.joinable()) {
            readerToJoin.join();
        }
        if (pipeToClose) {
            ::CloseHandle(pipeToClose);
        }
        if (procToClose) {
            ::CloseHandle(procToClose);
        }
        if (jobToClose) {
            ::CloseHandle(jobToClose);
        }

        QString detail;
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            detail = pickMostUsefulErrorLine(m_impl->snapshotRecentLinesLocked());
        }
        const QString err = detail.isEmpty()
            ? QStringLiteral("mihomo 内核启动后立即退出 (退出码 %1)").arg(exitCode)
            : QStringLiteral("mihomo 内核启动失败 (退出码 %1): %2").arg(exitCode).arg(detail);
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            m_impl->lastError = err;
        }
        if (outError) {
            *outError = err;
        }
        return false;
    }

    if (outError) {
        outError->clear();
    }
    return true;
}

void MihomoProcess::stop()
{
    HANDLE hProcess = nullptr;
    HANDLE hJob = nullptr;
    HANDLE pipeRead = nullptr;
    DWORD pid = 0;
    std::thread readerToJoin;

    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->stopping.store(true, std::memory_order_release);
        hProcess = m_impl->hProcess;
        hJob = m_impl->hJob;
        pipeRead = m_impl->pipeRead;
        pid = static_cast<DWORD>(m_impl->pid);
        m_impl->hProcess = nullptr;
        m_impl->hJob = nullptr;
        m_impl->pipeRead = nullptr;
        m_impl->pid = 0;
        m_impl->startedAtEpochMs = 0;
        readerToJoin = std::move(m_impl->readerThread);
    }

    if (hProcess) {
        if (::WaitForSingleObject(hProcess, 0) == WAIT_TIMEOUT) {
            bool exitedGracefully = false;
            if (pid != 0) {
                EnumCloseCtx ctx{pid, false};
                ::EnumWindows(postCloseToPidWindows, reinterpret_cast<LPARAM>(&ctx));
                if (ctx.posted && ::WaitForSingleObject(hProcess, 300) == WAIT_OBJECT_0) {
                    exitedGracefully = true;
                }
            }
            if (!exitedGracefully) {
                if (hJob) {
                    ::TerminateJobObject(hJob, 0);
                }
                ::TerminateProcess(hProcess, 0);
                ::WaitForSingleObject(hProcess, 2000);
            }
        }
    } else if (hJob) {
        ::TerminateJobObject(hJob, 0);
    }

    if (pipeRead) {
        ::CancelIoEx(pipeRead, nullptr);
    }

    if (readerToJoin.joinable()) {
        const HANDLE hThread = static_cast<HANDLE>(readerToJoin.native_handle());
        if (hThread) {
            ::CancelSynchronousIo(hThread);
        }
        readerToJoin.join();
    }

    if (pipeRead) {
        ::CloseHandle(pipeRead);
    }
    if (hProcess) {
        ::CloseHandle(hProcess);
    }
    if (hJob) {
        ::CloseHandle(hJob);
    }
}

bool MihomoProcess::isRunning() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->hProcess) {
        return false;
    }
    return ::WaitForSingleObject(m_impl->hProcess, 0) == WAIT_TIMEOUT;
}

quint32 MihomoProcess::processId() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->hProcess || ::WaitForSingleObject(m_impl->hProcess, 0) != WAIT_TIMEOUT) {
        return 0;
    }
    return m_impl->pid;
}

qint64 MihomoProcess::startedAtEpochMs() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->hProcess || ::WaitForSingleObject(m_impl->hProcess, 0) != WAIT_TIMEOUT) {
        return 0;
    }
    return m_impl->startedAtEpochMs;
}

quint64 MihomoProcess::workingSetBytes() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (!m_impl->hProcess || ::WaitForSingleObject(m_impl->hProcess, 0) != WAIT_TIMEOUT) {
        return 0;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (!::K32GetProcessMemoryInfo(m_impl->hProcess, &pmc, sizeof(pmc))) {
        return 0;
    }
    return static_cast<quint64>(pmc.WorkingSetSize);
}

QString MihomoProcess::lastError() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->lastError;
}

quint64 currentProcessWorkingSetBytes()
{
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (!::K32GetProcessMemoryInfo(::GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return 0;
    }
    return static_cast<quint64>(pmc.WorkingSetSize);
}

} // namespace mh
