#pragma once

#include "mihomo/MihomoModels.h"

#include <functional>
#include <memory>

namespace mh {

bool isVirtualOrTunnelAdapterName(const QString& friendlyName, const QString& description);
bool isIpInSameSubnet(const QString& localIpv4, int prefixLength, const QString& targetIpv4);

NetworkEnvironmentSnapshot captureNetworkEnvironment(
    const AdaptiveSettings& settings,
    bool forceRunProbes = false,
    bool includeWifiSsid = false);

AdaptiveDecision evaluateAdaptiveDecision(
    const AdaptiveSettings& settings,
    const QString& overrideMode, // "auto" | "force_local" | "force_standby"
    const NetworkEnvironmentSnapshot& snapshot,
    bool hasLocalProfile);

class NetworkChangeWatcher {
public:
    using Callback = std::function<void()>;

    NetworkChangeWatcher();
    ~NetworkChangeWatcher();

    NetworkChangeWatcher(const NetworkChangeWatcher&) = delete;
    NetworkChangeWatcher& operator=(const NetworkChangeWatcher&) = delete;

    bool start(Callback onChange);
    void stop();
    bool isRunning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace mh
