#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "agentgw/config.hpp"

namespace agentgw::x402 {

struct PaymentAccept {
  std::string scheme{"exact"};
  std::string network;
  std::string amount;
  std::string asset;
  std::string pay_to;
  int max_timeout_seconds{60};
  std::string extra_name{"USDC"};
  std::string extra_version{"2"};
};

struct PaymentRequired {
  int x402_version{2};
  std::string error{"PAYMENT-SIGNATURE header is required"};
  std::string resource_url;
  std::string resource_description;
  std::string mime_type{"application/json"};
  std::string service_name;
  std::vector<PaymentAccept> accepts;
};

[[nodiscard]] PaymentRequired challenge_from_config(const GatewayConfig& cfg,
                                                    std::string_view request_url);
[[nodiscard]] std::string encode_payment_required_header(const PaymentRequired& req);
[[nodiscard]] std::optional<nlohmann::json> decode_payment_signature(std::string_view header);

/// Dev-mode settlement: require a well-formed JSON payload (scheme, network, payload).
/// Production settlement must verify EIP-3009 TransferWithAuthorization on-chain.
[[nodiscard]] bool payload_structurally_valid(const nlohmann::json& payload, std::string& error);

}  // namespace agentgw::x402
