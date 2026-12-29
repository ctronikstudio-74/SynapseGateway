#pragma once

#include "gateway/core/Configuration.h"
#include "gateway/core/GatewayRouter.h"
#include "gateway/core/PaymentProcessor.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace gateway::core {

struct OperatorSnapshot {
    const Configuration* config = nullptr;
    std::string payment_wallet;
    bool accepting = true;
    std::uint64_t in_flight = 0;
    std::uint64_t uptime_seconds = 0;
    std::function<bool(Network)> network_healthy;
    std::optional<Network> preferred_network;
};

[[nodiscard]] std::string pathOnly(std::string_view target);
[[nodiscard]] std::string queryOnly(std::string_view target);
[[nodiscard]] std::optional<std::string> queryValue(std::string_view query, std::string_view name);
[[nodiscard]] bool wantsJson(const ForwardRequest& request);
[[nodiscard]] bool isPublicDiscoveryPath(std::string_view method, std::string_view path);

[[nodiscard]] GatewayResponse operatorError(int status, std::string error, std::string hint);
[[nodiscard]] GatewayResponse corsPreflight();
void addOperatorHeaders(GatewayResponse& response, std::string_view request_id);

[[nodiscard]] nlohmann::json buildStatusDocument(const OperatorSnapshot& snapshot);
[[nodiscard]] nlohmann::json buildQuoteDocument(const OperatorSnapshot& snapshot, std::string_view path);
[[nodiscard]] nlohmann::json buildOpenApiDocument(const OperatorSnapshot& snapshot);
[[nodiscard]] nlohmann::json buildLandingDocument(const OperatorSnapshot& snapshot);
[[nodiscard]] std::string buildLandingHtml(const OperatorSnapshot& snapshot);

[[nodiscard]] GatewayResponse handleOperatorRequest(const OperatorSnapshot& snapshot, const ForwardRequest& request);

}  // namespace gateway::core
