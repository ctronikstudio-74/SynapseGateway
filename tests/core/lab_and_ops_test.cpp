#include "gateway/blockchain/lab_chain.h"
#include "gateway/core/GatewayRouter.h"
#include "gateway/core/admin_policy.h"
#include "gateway/core/openapi_catalog.h"
#include "gateway/platform/resource_monitor.h"

#include "../support/fake_chain.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

class ScriptedBackend final : public gateway::core::BackendClient {
public:
    std::vector<std::string> urls;
    gateway::core::ForwardResult next{};

    ScriptedBackend() {
        next.kind = gateway::core::ForwardResult::Kind::Ok;
        next.status = 200;
        next.body = "ok";
    }

    gateway::core::ForwardResult forward(const std::string& backend_url,
                                        const gateway::core::ForwardRequest&,
                                        std::chrono::milliseconds,
                                        std::chrono::milliseconds) override {
        urls.push_back(backend_url);
        if (backend_url.find("127.0.0.1:9") != std::string::npos) {
            gateway::core::ForwardResult failed;
            failed.kind = gateway::core::ForwardResult::Kind::ConnectionFailed;
            return failed;
        }
        return next;
    }

    std::size_t poolCapacity(const std::string&) const override { return 10; }
    std::uint64_t reusedConnections() const override { return 0; }
};

std::shared_ptr<gateway::core::Configuration> labConfig() {
    auto config = std::make_shared<gateway::core::Configuration>();
    config->server.listen_address = "127.0.0.1";
    config->server.listen_port = 8080;
    config->server.monitoring_port = 9090;
    config->server.thread_pool_size = 2;
    config->server.max_header_bytes = 16384;
    config->server.max_body_bytes = 64;
    config->security.bloom_filter_size_mb = 1;
    config->monitoring.log_level = "error";
    config->lab.enabled = true;
    config->admin.token = "lab-admin";
    gateway::core::EndpointConfig endpoint;
    endpoint.path_pattern = "/api/.*";
    endpoint.price_usdc = 0.0;
    endpoint.trust_threshold = 0.0;
    endpoint.backend_url = "http://127.0.0.1:9";
    endpoint.backend_urls = {"http://127.0.0.1:3000"};
    endpoint.backend_timeout = std::chrono::seconds{5};
    endpoint.rate_limit_per_minute = 1000;
    endpoint.new_agents_allowed = true;
    config->endpoints.push_back(endpoint);
    config->default_endpoint = endpoint;
    gateway::core::BlockchainNetworkConfig network;
    network.network = gateway::core::Network::BASE;
    network.rpc_url = "http://127.0.0.1:1";
    network.identity_registry = "0x0000000000000000000000000000000000000000";
    network.reputation_registry = "0x0000000000000000000000000000000000000000";
    network.validation_registry = "0x0000000000000000000000000000000000000000";
    network.usdc_contract = "0x036CbD53842c5426634e7929541eC2318f3dCF7e";
    network.usdc_decimals = 6;
    network.gas_limit = 100000;
    network.enabled = true;
    config->networks.push_back(network);
    return config;
}

}  // namespace

TEST(LabChainTest, SettlesWellFormedHashesAndLocalIdentity) {
    auto inner = std::make_shared<gateway::test::FakeChain>();
    inner->wallet = "0x1111111111111111111111111111111111111111";
    auto config = labConfig();
    gateway::blockchain::LabChain lab(inner, config);
    const auto identity = lab.getIdentityNFT("0x2222222222222222222222222222222222222222", gateway::core::Network::BASE);
    ASSERT_EQ(identity.status, gateway::blockchain::LookupStatus::Found);
    const auto payment = lab.getPaymentTransfer(
        "0xaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", gateway::core::Network::BASE,
        "0x2222222222222222222222222222222222222222");
    ASSERT_EQ(payment.status, gateway::blockchain::TxStatus::Found);
    ASSERT_TRUE(payment.transaction);
    EXPECT_EQ(payment.transaction->token_contract, config->networks.front().usdc_contract);
    EXPECT_TRUE(lab.isNetworkHealthy(gateway::core::Network::BASE));
}

TEST(OpsRouterTest, LiveReadyLedgerLimitsFailoverAndAdmin) {
    gateway::monitoring::Logger::initialize("off");
    auto inner = std::make_shared<gateway::test::FakeChain>();
    inner->wallet = "0x1111111111111111111111111111111111111111";
    inner->healthy = false;
    auto config = labConfig();
    auto lab = std::make_shared<gateway::blockchain::LabChain>(inner, config);
    const auto state = std::filesystem::temp_directory_path() / "agentgw-lab-ops-state.json";
    std::filesystem::remove(state);
    auto payment = std::make_shared<gateway::core::PaymentProcessor>(lab, config, state);
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(lab);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(lab, config);
    auto backend = std::make_shared<ScriptedBackend>();
    gateway::core::GatewayRouter router(config, payment, identity, reputation, lab, backend);

    EXPECT_EQ(router.handle(gateway::core::ForwardRequest{"GET", "/live", {}, {}}).status, 200);
    EXPECT_EQ(router.handle(gateway::core::ForwardRequest{"GET", "/ready", {}, {}}).status, 200);
    EXPECT_EQ(router.handle(gateway::core::ForwardRequest{"GET", "/v1/ledger", {}, {}}).status, 200);

    gateway::core::ForwardRequest huge{"POST", "/api/hello", std::string(128, 'x'), {}};
    EXPECT_EQ(router.handle(huge).status, 413);

    gateway::core::ForwardRequest admin{"GET", "/v1/admin/policy", {}, {}};
    EXPECT_EQ(router.handle(admin).status, 401);
    admin.headers.push_back({"X-Admin-Token", "lab-admin"});
    EXPECT_EQ(router.handle(admin).status, 200);

    EXPECT_EQ(gateway::core::endpointBackends(config->endpoints.front()).size(), 2u);
    const auto sample = gateway::platform::sampleResources();
    EXPECT_TRUE(sample.available || sample.cpu_percent >= 0.0);
}

TEST(OpenApiCatalogTest, ImportsPathsAndPrintsToml) {
    const auto path = std::filesystem::temp_directory_path() / "synapse-demo-openapi.json";
    {
        std::ofstream output(path);
        output << R"({"openapi":"3.0.3","paths":{"/api/hello":{"get":{"operationId":"get_hello","summary":"hello"}}}})";
    }
    const auto catalog = gateway::core::loadOpenApiCatalog(path.string());
    ASSERT_TRUE(catalog.error.empty()) << catalog.error;
    ASSERT_EQ(catalog.operations.size(), 1u);
    gateway::core::EndpointConfig templ;
    templ.backend_url = "http://localhost:3000";
    templ.backend_timeout = std::chrono::seconds{5};
    templ.rate_limit_per_minute = 10;
    templ.new_agents_allowed = true;
    gateway::core::OpenApiConfig defaults;
    const auto endpoints = gateway::core::endpointsFromCatalog(catalog, defaults, templ);
    ASSERT_EQ(endpoints.size(), 1u);
    EXPECT_NE(endpoints.front().path_pattern.find("/api/hello"), std::string::npos);
    EXPECT_NE(gateway::core::catalogToToml(endpoints).find("[[endpoints]]"), std::string::npos);
}
