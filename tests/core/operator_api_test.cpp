#include "gateway/core/operator_api.h"
#include "gateway/version.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

namespace {

gateway::core::Configuration sampleConfig() {
    gateway::core::Configuration config;
    config.server.listen_address = "127.0.0.1";
    config.server.listen_port = 8080;
    config.server.monitoring_port = 9090;
    gateway::core::EndpointConfig endpoint;
    endpoint.path_pattern = "/api/.*";
    endpoint.price_usdc = 0.001;
    endpoint.trust_threshold = 0.7;
    endpoint.backend_url = "http://localhost:3000";
    endpoint.rate_limit_per_minute = 100;
    endpoint.new_agents_allowed = true;
    config.endpoints.push_back(endpoint);
    config.default_endpoint = endpoint;
    gateway::core::BlockchainNetworkConfig network;
    network.network = gateway::core::Network::BASE;
    network.rpc_url = "http://127.0.0.1:1";
    network.identity_registry = "0x0000000000000000000000000000000000000000";
    network.reputation_registry = "0x0000000000000000000000000000000000000000";
    network.validation_registry = "0x0000000000000000000000000000000000000000";
    network.usdc_contract = "0x036CbD53842c5426634e7929541eC2318f3dCF7e";
    network.enabled = true;
    config.networks.push_back(network);
    return config;
}

gateway::core::OperatorSnapshot sampleSnapshot(const gateway::core::Configuration& config) {
    gateway::core::OperatorSnapshot snapshot;
    snapshot.config = &config;
    snapshot.payment_wallet = "0x1111111111111111111111111111111111111111";
    snapshot.accepting = true;
    snapshot.in_flight = 2;
    snapshot.uptime_seconds = 9;
    snapshot.network_healthy = [](gateway::core::Network) { return true; };
    snapshot.preferred_network = gateway::core::Network::BASE;
    return snapshot;
}

}  // namespace

TEST(OperatorApiTest, QueryAndPublicPaths) {
    EXPECT_EQ(gateway::core::pathOnly("/v1/quote?path=/api/hello"), "/v1/quote");
    EXPECT_EQ(gateway::core::queryValue("path=%2Fapi%2Fhello", "path").value_or(""), "/api/hello");
    EXPECT_TRUE(gateway::core::isPublicDiscoveryPath("GET", "/"));
    EXPECT_TRUE(gateway::core::isPublicDiscoveryPath("GET", "/v1/status"));
    EXPECT_FALSE(gateway::core::isPublicDiscoveryPath("GET", "/api/hello"));
}

TEST(OperatorApiTest, LandingStatusQuoteAndOpenApi) {
    const auto config = sampleConfig();
    const auto snapshot = sampleSnapshot(config);

    gateway::core::ForwardRequest landing;
    landing.method = "GET";
    landing.target = "/";
    const auto html = gateway::core::handleOperatorRequest(snapshot, landing);
    EXPECT_EQ(html.status, 200);
    EXPECT_NE(html.content_type.find("text/html"), std::string::npos);
    EXPECT_NE(html.body.find("Pay-per-call gateway"), std::string::npos);
    EXPECT_NE(html.body.find(snapshot.payment_wallet), std::string::npos);

    landing.headers.push_back({"Accept", "application/json"});
    const auto json_landing = gateway::core::handleOperatorRequest(snapshot, landing);
    EXPECT_EQ(json_landing.status, 200);
    const auto landing_body = nlohmann::json::parse(json_landing.body);
    EXPECT_EQ(landing_body.at("service").get<std::string>(), gateway::kProductName);

    gateway::core::ForwardRequest status;
    status.method = "GET";
    status.target = "/v1/status";
    const auto status_response = gateway::core::handleOperatorRequest(snapshot, status);
    const auto status_body = nlohmann::json::parse(status_response.body);
    EXPECT_EQ(status_body.at("in_flight").get<std::uint64_t>(), 2u);
    EXPECT_EQ(status_body.at("payment_wallet").get<std::string>(), snapshot.payment_wallet);
    EXPECT_TRUE(status_body.at("networks").at(0).at("healthy").get<bool>());

    gateway::core::ForwardRequest quote;
    quote.method = "GET";
    quote.target = "/v1/quote?path=/api/hello";
    const auto quote_response = gateway::core::handleOperatorRequest(snapshot, quote);
    EXPECT_EQ(quote_response.status, 200);
    const auto quote_body = nlohmann::json::parse(quote_response.body);
    EXPECT_EQ(quote_body.at("price_usdc").get<double>(), 0.001);
    EXPECT_TRUE(quote_body.at("payment_required").get<bool>());

    gateway::core::ForwardRequest missing;
    missing.method = "GET";
    missing.target = "/v1/quote";
    EXPECT_EQ(gateway::core::handleOperatorRequest(snapshot, missing).status, 400);

    gateway::core::ForwardRequest openapi;
    openapi.method = "GET";
    openapi.target = "/openapi.json";
    const auto openapi_body = nlohmann::json::parse(gateway::core::handleOperatorRequest(snapshot, openapi).body);
    EXPECT_EQ(openapi_body.at("openapi").get<std::string>(), "3.0.3");
    EXPECT_TRUE(openapi_body.at("paths").contains("/v1/status"));
}

TEST(OperatorApiTest, CorsAndRequestIdHeaders) {
    gateway::core::GatewayResponse response;
    response.status = 200;
    gateway::core::addOperatorHeaders(response, "req-9");
    bool cors = false;
    bool request_id = false;
    bool version = false;
    for (const auto& header : response.headers) {
        cors = cors || header.name == "Access-Control-Allow-Origin";
        request_id = request_id || (header.name == "X-Request-Id" && header.value == "req-9");
        version = version || header.name == "X-SynapseGateway-Version";
    }
    EXPECT_TRUE(cors);
    EXPECT_TRUE(request_id);
    EXPECT_TRUE(version);
    EXPECT_EQ(gateway::core::corsPreflight().status, 204);
}
