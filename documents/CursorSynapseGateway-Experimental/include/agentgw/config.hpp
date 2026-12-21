#pragma once

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

namespace agentgw {

struct GatewayConfig {
  std::string listen_host{"0.0.0.0"};
  int listen_port{4020};
  std::string upstream{"http://127.0.0.1:8080"};
  std::string pay_to{"0x0000000000000000000000000000000000000000"};
  std::string network{"eip155:8453"};  // Base mainnet CAIP-2
  std::string asset{"0x833589fCD6eDb6E08f4c7C32D4f71b54bdA02913"};  // USDC on Base
  std::string amount{"10000"};  // 0.01 USDC (6 decimals)
  std::string asset_name{"USDC"};
  std::string asset_version{"2"};
  int max_timeout_seconds{60};
  double min_reputation{0.0};
  bool require_registered_agent{false};
  bool dev_mode{true};
  std::string service_name{"AgentGW protected API"};
  std::string resource_description{"Pay-per-invocation API for autonomous agents"};
};

void to_json(nlohmann::json& j, const GatewayConfig& c);
void from_json(const nlohmann::json& j, GatewayConfig& c);

[[nodiscard]] GatewayConfig load_config(const std::string& path);
[[nodiscard]] GatewayConfig default_config();

}  // namespace agentgw
