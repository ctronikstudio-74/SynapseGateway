#pragma once

#include "gateway/core/Configuration.h"
#include "gateway/core/header_policy.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gateway::core {

struct PresentedPayment {
    std::optional<std::string> tx_hash;
    std::optional<std::string> authorization_json;
};

struct PaymentChallenge {
    double price_usdc = 0.0;
    std::string payment_wallet;
    std::string network;
    std::string transaction_reference;
    std::uint64_t expires_at_unix = 0;
    std::string asset = "USDC";
    std::string asset_contract;
    std::uint32_t asset_decimals = 6;
    std::string resource;
};

[[nodiscard]] PresentedPayment readPresentedPayment(const std::vector<HttpHeader>& headers);
[[nodiscard]] std::string amountBaseUnits(double price_usdc, std::uint32_t decimals);
[[nodiscard]] nlohmann::json paymentRequiredBody(const PaymentChallenge& challenge);
[[nodiscard]] std::string paymentRequiredHeader(const PaymentChallenge& challenge);
[[nodiscard]] std::string encodeBase64(std::string_view bytes);
[[nodiscard]] std::optional<std::string> decodeBase64(std::string_view text);

}  // namespace gateway::core
