#include <iostream>
#include <stdexcept>

#include "agentgw/base64.hpp"
#include "agentgw/x402/protocol.hpp"

int run_agent_card_tests();

int run_x402_tests() {
  agentgw::GatewayConfig cfg;
  cfg.pay_to = "0x1111111111111111111111111111111111111111";
  const auto challenge = agentgw::x402::challenge_from_config(cfg, "/v1/query");
  const auto header = agentgw::x402::encode_payment_required_header(challenge);
  const auto decoded = agentgw::base64_decode(header);
  if (decoded.find("\"x402Version\":2") == std::string::npos) {
    throw std::runtime_error("encoded challenge missing x402Version");
  }

  const auto payload_json = nlohmann::json{
      {"x402Version", 2},
      {"scheme", "exact"},
      {"network", "eip155:8453"},
      {"payload", {{"signature", "0xdead"}, {"authorization", nlohmann::json::object()}}},
  };
  std::string err;
  if (!agentgw::x402::payload_structurally_valid(payload_json, err)) {
    throw std::runtime_error(err);
  }
  std::cout << "x402 challenge ok (" << header.size() << " bytes header)\n";
  return 0;
}

int main() {
  try {
    run_agent_card_tests();
    run_x402_tests();
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "FAIL: " << ex.what() << "\n";
    return 1;
  }
}
