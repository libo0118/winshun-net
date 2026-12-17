#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <functional>
#include <memory>

namespace mh {

class MihomoProcess {
public:
    using LogCallback = std::function<void(const QString& level, const QString& line)>;

    MihomoProcess();
    ~MihomoProcess();

    MihomoProcess(const MihomoProcess&) = delete;
    MihomoProcess& operator=(const MihomoProcess&) = delete;

    void setExecutablePath(const QString& exePath);
    QString executablePath() const;
    bool executableExists() const;

    void setLogCallback(LogCallback cb);

    bool validateConfig(const QString& workDir, const QString& configPath, QString* outError = nullptr) const;
    QString queryCoreVersion() const;

    bool start(const QString& workDir, const QString& configPath, QString* outError = nullptr, int goMemLimitMiB = 40);
    void stop();
    bool isRunning() const;
    quint32 processId() const;
    qint64 startedAtEpochMs() const;
    quint64 workingSetBytes() const;
    QString lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

quint64 currentProcessWorkingSetBytes();

} // namespace mh
