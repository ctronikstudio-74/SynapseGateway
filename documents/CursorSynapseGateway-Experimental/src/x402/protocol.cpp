#include "agentgw/x402/protocol.hpp"

#include "agentgw/base64.hpp"

namespace agentgw::x402 {

PaymentRequired challenge_from_config(const GatewayConfig& cfg, std::string_view request_url) {
  PaymentRequired req;
  req.resource_url = std::string(request_url);
  req.resource_description = cfg.resource_description;
  req.service_name = cfg.service_name;
  req.accepts.push_back(PaymentAccept{
      .scheme = "exact",
      .network = cfg.network,
      .amount = cfg.amount,
      .asset = cfg.asset,
      .pay_to = cfg.pay_to,
      .max_timeout_seconds = cfg.max_timeout_seconds,
      .extra_name = cfg.asset_name,
      .extra_version = cfg.asset_version,
  });
  return req;
}

std::string encode_payment_required_header(const PaymentRequired& req) {
  nlohmann::json accepts = nlohmann::json::array();
  for (const auto& a : req.accepts) {
    accepts.push_back({
        {"scheme", a.scheme},
        {"network", a.network},
        {"amount", a.amount},
        {"asset", a.asset},
        {"payTo", a.pay_to},
        {"maxTimeoutSeconds", a.max_timeout_seconds},
        {"extra", {{"name", a.extra_name}, {"version", a.extra_version}}},
    });
  }
  const nlohmann::json body = {
      {"x402Version", req.x402_version},
      {"error", req.error},
      {"resource",
       {{"url", req.resource_url},
        {"description", req.resource_description},
        {"mimeType", req.mime_type},
        {"serviceName", req.service_name}}},
      {"accepts", accepts},
      {"extensions", nlohmann::json::object()},
  };
  return base64_encode(body.dump());
}

std::optional<nlohmann::json> decode_payment_signature(std::string_view header) {
  try {
    const auto decoded = base64_decode(header);
    auto j = nlohmann::json::parse(decoded);
    return j;
  } catch (...) {
    try {
      return nlohmann::json::parse(header);
    } catch (...) {
      return std::nullopt;
    }
  }
}

bool payload_structurally_valid(const nlohmann::json& payload, std::string& error) {
  if (!payload.is_object()) {
    error = "PAYMENT-SIGNATURE must be a JSON object";
    return false;
  }
  if (!payload.contains("x402Version")) {
    error = "missing x402Version";
    return false;
  }
  if (!payload.contains("payload") && !payload.contains("authorization")) {
    error = "missing payload/authorization (EIP-3009)";
    return false;
  }
  return true;
}

}  // namespace agentgw::x402
