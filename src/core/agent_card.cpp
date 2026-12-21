#include "gateway/core/agent_card.h"

namespace gateway::core {

nlohmann::json buildAgentCard(const Configuration& config, const std::string& payment_wallet) {
    nlohmann::json services = nlohmann::json::array();
    nlohmann::json prices = nlohmann::json::array();
    for (const EndpointConfig& endpoint : config.endpoints) {
        services.push_back({{"name", endpoint.path_pattern},
                            {"endpoint", endpoint.path_pattern},
                            {"price_usdc", endpoint.price_usdc},
                            {"trust_threshold", endpoint.trust_threshold}});
        prices.push_back({{"path", endpoint.path_pattern}, {"price_usdc", endpoint.price_usdc}});
    }
    services.push_back({{"name", "mcp"}, {"endpoint", "/mcp"}, {"mcpTools", nlohmann::json::array({"tools/list"})}});

    nlohmann::json networks = nlohmann::json::array();
    nlohmann::json registrations = nlohmann::json::array();
    for (const BlockchainNetworkConfig& network : config.networks) {
        if (!network.enabled) {
            continue;
        }
        networks.push_back({{"network", NetworkToString(network.network)},
                            {"usdc_contract", network.usdc_contract},
                            {"identity_registry", network.identity_registry},
                            {"reputation_registry", network.reputation_registry}});
        registrations.push_back({{"agentRegistry", network.identity_registry},
                                 {"network", NetworkToString(network.network)}});
    }

    return nlohmann::json{{"type", "https://eips.ethereum.org/EIPS/eip-8004#registration-v1"},
                          {"name", "SynapseGateway"},
                          {"description", "x402 reverse proxy with ERC-8004 identity and reputation checks"},
                          {"image", ""},
                          {"services", std::move(services)},
                          {"x402Support", true},
                          {"active", true},
                          {"registrations", std::move(registrations)},
                          {"supportedTrust", nlohmann::json::array({"reputation", "crypto-economic"})},
                          {"payment_wallet", payment_wallet},
                          {"payment_methods", nlohmann::json::array({"x402", "X-Payment-Tx", "X-Payment-Authorization"})},
                          {"prices", std::move(prices)},
                          {"networks", std::move(networks)},
                          {"erc8004_abi", config.erc8004_abi}};
}

}  // namespace gateway::core
