#include "gateway/blockchain/hex.h"
#include "gateway/blockchain/request_signature.h"
#include "gateway/core/filter_chain.h"
#include "gateway/core/GatewayRouter.h"

#include "../support/fake_chain.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <sstream>
#include <thread>

namespace {

struct KnownAgent {
    std::string key;
    std::string address;
};

KnownAgent makeAgent(unsigned index) {
    std::ostringstream key;
    key << "0x" << std::hex << std::setfill('0') << std::setw(64) << index;
    KnownAgent agent;
    agent.key = key.str();
    agent.address = gateway::blockchain::addressFromPrivateKey(agent.key).value_or("");
    return agent;
}

const KnownAgent& knownAgent(unsigned index) {
    static const KnownAgent agents[] = {makeAgent(1), makeAgent(2), makeAgent(3), makeAgent(4)};
    return agents[index - 1];
}

const std::string& kWallet = knownAgent(1).address;
const std::string kTreasury = "0x1111111111111111111111111111111111111111";

class ScriptedBackend final : public gateway::core::BackendClient {
public:
    gateway::core::ForwardResult next{};
    gateway::core::ForwardRequest last{};
    int calls = 0;
    std::chrono::milliseconds delay{0};

    ScriptedBackend() {
        next.kind = gateway::core::ForwardResult::Kind::Ok;
        next.status = 200;
        next.body = "ok";
        next.headers.push_back({"Content-Type", "text/plain"});
    }

    gateway::core::ForwardResult forward(const std::string&,
                                        const gateway::core::ForwardRequest& request,
                                        std::chrono::milliseconds,
                                        std::chrono::milliseconds) override {
        ++calls;
        last = request;
        if (delay.count() > 0) {
            std::this_thread::sleep_for(delay);
        }
        return next;
    }

    std::size_t poolCapacity(const std::string&) const override { return 10; }
    std::uint64_t reusedConnections() const override { return 0; }
};

gateway::core::EndpointConfig endpoint(const std::string& path, double price, std::uint32_t limit, double trust,
                                       bool allow_new) {
    gateway::core::EndpointConfig value;
    value.path_pattern = path;
    value.price_usdc = price;
    value.trust_threshold = trust;
    value.backend_url = "http://127.0.0.1:9";
    value.backend_timeout = std::chrono::seconds{5};
    value.rate_limit_per_minute = limit;
    value.new_agents_allowed = allow_new;
    return value;
}

std::shared_ptr<gateway::core::Configuration> makeConfig() {
    auto config = std::make_shared<gateway::core::Configuration>();
    config->server.listen_address = "127.0.0.1";
    config->server.listen_port = 8080;
    config->server.monitoring_port = 9090;
    config->server.thread_pool_size = 2;
    config->security.bloom_filter_size_mb = 1;
    config->monitoring.log_level = "error";
    config->endpoints.push_back(endpoint("/api/free", 0.0, 1000, 0.0, true));
    config->endpoints.push_back(endpoint("/api/paid", 0.001, 1000, 0.5, true));
    config->endpoints.push_back(endpoint("/api/limited", 0.0, 1, 0.0, true));
    config->endpoints.push_back(endpoint("/api/strict", 0.0, 1000, 0.99, false));
    config->default_endpoint = endpoint("/default", 0.0, 1000, 0.0, true);
    gateway::core::BlockchainNetworkConfig network;
    network.network = gateway::core::Network::BASE;
    network.rpc_url = "http://127.0.0.1:1";
    network.identity_registry = "0x0000000000000000000000000000000000000000";
    network.reputation_registry = "0x0000000000000000000000000000000000000000";
    network.validation_registry = "0x0000000000000000000000000000000000000000";
    network.gas_limit = 100000;
    network.enabled = true;
    config->networks.push_back(network);
    return config;
}

void prime(gateway::test::FakeChain& chain) {
    chain.wallet = "0x1111111111111111111111111111111111111111";
    chain.identity.status = gateway::blockchain::LookupStatus::Found;
    gateway::blockchain::IdentityNFT nft;
    nft.token_id = "7";
    nft.owner_address = kWallet;
    nft.identity_type = "agent";
    nft.registration_timestamp = 10;
    chain.identity.nft = nft;
    chain.reputation.status = gateway::blockchain::LookupStatus::Found;
    gateway::blockchain::ReputationData reputation;
    reputation.wallet_address = kWallet;
    reputation.success_rate = 1.0;
    reputation.avg_response_time_ms = 10.0;
    reputation.feedback_score = 1.0;
    reputation.total_requests = 4;
    chain.reputation.reputation = reputation;
    chain.proof.valid = true;
    chain.healthy = true;
    chain.optimal = gateway::core::Network::BASE;
    gateway::blockchain::Transaction tx;
    tx.hash = "0xpaid";
    tx.from_address = kWallet;
    tx.to_address = chain.wallet;
    tx.value_wei = "1000";
    tx.block_number = 3;
    tx.is_finalized = true;
    tx.execution_succeeded = true;
    chain.transaction.status = gateway::blockchain::TxStatus::Found;
    chain.transaction.transaction = tx;
}

std::string keyFor(const std::string& wallet) {
    for (unsigned index = 1; index <= 4; ++index) {
        if (gateway::blockchain::normalizeAddress(knownAgent(index).address) ==
            gateway::blockchain::normalizeAddress(wallet)) {
            return knownAgent(index).key;
        }
    }
    return knownAgent(1).key;
}

gateway::core::ForwardRequest call(const std::string& method, const std::string& path, const std::string& wallet,
                                   const std::string& tx = {}, const std::string& quote = {},
                                   std::uint64_t expiry = 0) {
    gateway::blockchain::AgentRequest signed_request;
    signed_request.method = method;
    signed_request.path = path;
    signed_request.wallet = wallet;
    signed_request.quote_reference = quote;
    signed_request.expiry_unix = expiry;
    signed_request.chain_id = gateway::blockchain::chainIdOf(gateway::core::Network::BASE);
    signed_request.verifying_contract = kTreasury;
    const auto signature = gateway::blockchain::signAgentRequest(keyFor(wallet), signed_request);

    gateway::core::ForwardRequest request;
    request.method = method;
    request.target = path;
    request.headers.push_back({"Accept", "application/json"});
    request.headers.push_back({"X-Agent-Signature", signature.value_or("")});
    request.headers.push_back({"X-Agent-Wallet", wallet});
    request.headers.push_back({"X-Payment-Tx", tx});
    if (!quote.empty()) {
        request.headers.push_back({"X-Payment-Reference", quote});
    }
    request.headers.push_back({"X-Request-Id", "trace\r\nX-Evil: 1"});
    return request;
}

}  // namespace

TEST(GatewayRouterTest, RejectsMissingSignatureWalletAndEnforcesThePipeline) {
    gateway::monitoring::Logger::initialize("off");
    auto chain = std::make_shared<gateway::test::FakeChain>();
    prime(*chain);
    auto config = makeConfig();
    const auto state = std::filesystem::temp_directory_path() / "agentgw-router-state.json";
    std::filesystem::remove(state);
    auto payment = std::make_shared<gateway::core::PaymentProcessor>(chain, config, state);
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(chain);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(chain, config);
    auto backend = std::make_shared<ScriptedBackend>();
    gateway::core::GatewayRouter router(config, payment, identity, reputation, chain, backend);

    auto missing_signature = call("GET", "/api/free", kWallet);
    missing_signature.headers.erase(missing_signature.headers.begin() + 1);
    EXPECT_EQ(router.handle(missing_signature).status, 401);

    auto missing_wallet = call("GET", "/api/free", kWallet);
    missing_wallet.headers.erase(missing_wallet.headers.begin() + 2);
    EXPECT_EQ(router.handle(missing_wallet).status, 401);

    const auto health = router.handle(gateway::core::ForwardRequest{"GET", "/health", {}, {}});
    EXPECT_EQ(health.status, 200);

    const auto landing = router.handle(gateway::core::ForwardRequest{"GET", "/", {}, {}});
    EXPECT_EQ(landing.status, 200);
    EXPECT_NE(landing.body.find("Pay-per-call gateway"), std::string::npos);
    bool landing_request_id = false;
    for (const auto& header : landing.headers) {
        landing_request_id = landing_request_id || header.name == "X-Request-Id";
    }
    EXPECT_TRUE(landing_request_id);

    const auto preview = router.handle(gateway::core::ForwardRequest{"GET", "/v1/quote?path=/api/paid", {}, {}});
    EXPECT_EQ(preview.status, 200);
    EXPECT_NE(preview.body.find("0.001"), std::string::npos);

    const auto status = router.handle(gateway::core::ForwardRequest{"GET", "/v1/status", {}, {}});
    EXPECT_EQ(status.status, 200);
    EXPECT_NE(status.body.find("payment_wallet"), std::string::npos);

    const auto openapi = router.handle(gateway::core::ForwardRequest{"GET", "/openapi.json", {}, {}});
    EXPECT_EQ(openapi.status, 200);
    EXPECT_NE(openapi.body.find("3.0.3"), std::string::npos);

    const auto preflight = router.handle(gateway::core::ForwardRequest{"OPTIONS", "/api/paid", {}, {}});
    EXPECT_EQ(preflight.status, 204);

    auto unsigned_call = gateway::core::ForwardRequest{"GET", "/api/free", {}, {}};
    const auto denied = router.handle(unsigned_call);
    EXPECT_EQ(denied.status, 401);
    EXPECT_NE(denied.body.find("hint"), std::string::npos);

    const auto free_call = router.handle(call("GET", "/api/free", kWallet));
    EXPECT_EQ(free_call.status, 200);
    EXPECT_EQ(free_call.body, "ok");
    bool saw_payment = false;
    bool saw_reputation = false;
    bool saw_request_id = false;
    for (const auto& header : backend->last.headers) {
        saw_payment = saw_payment || header.name == "X-Payment-Tx";
        saw_reputation = saw_reputation || header.name == "X-Agent-Reputation";
        if (header.name == "X-Request-Id") {
            saw_request_id = header.value.find('\n') == std::string::npos && header.value.find("trace") != std::string::npos;
        }
    }
    EXPECT_FALSE(saw_payment);
    EXPECT_TRUE(saw_reputation);
    EXPECT_TRUE(saw_request_id);
    bool billing = false;
    for (const auto& header : free_call.headers) {
        if (header.name == "X-Payment-Amount") {
            billing = true;
        }
    }
    EXPECT_TRUE(billing);

    chain->identity.status = gateway::blockchain::LookupStatus::NotFound;
    chain->identity.nft.reset();
    const auto unpaid_without_identity = router.handle(call("GET", "/api/paid", knownAgent(2).address));
    EXPECT_EQ(unpaid_without_identity.status, 403);
    chain->identity.status = gateway::blockchain::LookupStatus::Found;
    gateway::blockchain::IdentityNFT restored_nft;
    restored_nft.token_id = "7";
    restored_nft.owner_address = kWallet;
    restored_nft.identity_type = "agent";
    restored_nft.registration_timestamp = 10;
    chain->identity.nft = restored_nft;

    const auto unpaid = router.handle(call("GET", "/api/paid", kWallet));
    EXPECT_EQ(unpaid.status, 402);
    EXPECT_NE(unpaid.body.find("0.001"), std::string::npos);
    const auto quote = nlohmann::json::parse(unpaid.body);
    const std::string reference = quote.at("transaction_reference").get<std::string>();
    EXPECT_GT(quote.at("expires_at_unix").get<std::uint64_t>(), 0u);

    const auto expiry = quote.at("expires_at_unix").get<std::uint64_t>();
    const auto paid = router.handle(call("POST", "/api/paid", kWallet, "0xpaid", reference, expiry));
    EXPECT_EQ(paid.status, 200);

    auto clock = std::make_shared<std::chrono::steady_clock::time_point>(std::chrono::steady_clock::now());
    const auto quoted_at = *clock;
    router.setTimeSource([clock] { return *clock; });
    *clock += std::chrono::hours{25};
    const auto replay = router.handle(call("POST", "/api/paid", kWallet, "0xpaid", reference, expiry));
    EXPECT_EQ(replay.status, 409);
    *clock = quoted_at;

    chain->identity.status = gateway::blockchain::LookupStatus::NotFound;
    chain->identity.nft.reset();
    const auto no_identity = router.handle(call("GET", "/api/free", knownAgent(2).address));
    EXPECT_EQ(no_identity.status, 403);
    chain->identity.status = gateway::blockchain::LookupStatus::Found;
    gateway::blockchain::IdentityNFT nft;
    nft.token_id = "7";
    nft.owner_address = kWallet;
    nft.identity_type = "agent";
    nft.registration_timestamp = 10;
    chain->identity.nft = nft;

    chain->reputation.reputation->success_rate = 0.0;
    chain->reputation.reputation->feedback_score = 0.0;
    const auto low_trust = router.handle(call("GET", "/api/strict", knownAgent(3).address));
    EXPECT_EQ(low_trust.status, 403);

    const std::string limited_wallet = knownAgent(4).address;
    const auto first_limited = router.handle(call("GET", "/api/limited", limited_wallet));
    const auto second_limited = router.handle(call("GET", "/api/limited", limited_wallet));
    EXPECT_EQ(first_limited.status, 200);
    EXPECT_EQ(second_limited.status, 429);
    bool retry = false;
    for (const auto& header : second_limited.headers) {
        retry = retry || header.name == "Retry-After";
    }
    EXPECT_TRUE(retry);

    backend->next.kind = gateway::core::ForwardResult::Kind::ConnectionFailed;
    const auto bad_gateway = router.handle(call("POST", "/api/paid", kWallet, "0xdown", reference, expiry));
    EXPECT_EQ(bad_gateway.status, 502);
    ASSERT_TRUE(payment->findRefund("0xdown").has_value());
    EXPECT_EQ(payment->findRefund("0xdown")->network, gateway::core::Network::BASE);

    backend->next.kind = gateway::core::ForwardResult::Kind::Timeout;
    const auto timeout = router.handle(call("POST", "/api/paid", kWallet, "0xtimeout", reference, expiry));
    EXPECT_EQ(timeout.status, 504);
    EXPECT_TRUE(payment->findRefund("0xtimeout").has_value());

    backend->next.kind = gateway::core::ForwardResult::Kind::Ok;
    backend->next.status = 503;
    backend->next.body = "down";
    const auto upstream = router.handle(call("POST", "/api/paid", kWallet, "0xupstream", reference, expiry));
    EXPECT_EQ(upstream.status, 503);
    EXPECT_TRUE(payment->findRefund("0xupstream").has_value());

    auto raised = makeConfig();
    raised->endpoints[1].price_usdc = 0.5;
    router.applyConfiguration(raised);
    const auto requoted = router.handle(call("GET", "/api/paid", kWallet));
    EXPECT_EQ(requoted.status, 402);
    EXPECT_NE(requoted.body.find("0.5"), std::string::npos);

    backend->delay = std::chrono::milliseconds{200};
    backend->next.status = 200;
    backend->next.kind = gateway::core::ForwardResult::Kind::Ok;
    std::thread in_flight([&] {
        const auto response = router.handle(call("GET", "/api/free", kWallet));
        EXPECT_TRUE(response.status == 200 || response.status == 503);
    });
    for (int attempt = 0; attempt < 50 && router.inFlight() == 0; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    router.shutdown(std::chrono::seconds{2});
    in_flight.join();
    EXPECT_EQ(router.inFlight(), 0u);
    EXPECT_FALSE(router.isAccepting());
    const auto rejected = router.handle(call("GET", "/api/free", kWallet));
    EXPECT_EQ(rejected.status, 503);

    gateway::core::PaymentProcessor restored(chain, config, state);
    const auto pending = restored.pendingVerifications();
    EXPECT_FALSE(pending.empty());
    std::filesystem::remove(state);
}

namespace {

class DenyBeforePayment final : public gateway::core::GatewayFilter {
public:
    std::string_view name() const override { return "deny-before-payment"; }

    gateway::core::FilterResult apply(gateway::core::FilterContext& context) override {
        if (context.phase == gateway::core::FilterPhase::BeforePayment) {
            return gateway::core::FilterResult{false, 403, R"({"error":"filter denied"})"};
        }
        return {};
    }
};

}  // namespace

TEST(GatewayRouterTest, EdgeAuthMcpAndFiltersStayOnTheDecisionPath) {
    gateway::monitoring::Logger::initialize("off");
    auto chain = std::make_shared<gateway::test::FakeChain>();
    prime(*chain);
    auto config = makeConfig();
    const auto state = std::filesystem::temp_directory_path() / "agentgw-edge-state.json";
    std::filesystem::remove(state);
    auto payment = std::make_shared<gateway::core::PaymentProcessor>(chain, config, state);
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(chain);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(chain, config);
    auto backend = std::make_shared<ScriptedBackend>();
    gateway::core::GatewayRouter router(config, payment, identity, reputation, chain, backend);

    const auto catalog = router.handle(gateway::core::ForwardRequest{"GET", "/mcp", {}, {}});
    EXPECT_EQ(catalog.status, 200);
    EXPECT_NE(catalog.body.find("/api/free"), std::string::npos);
    EXPECT_NE(catalog.body.find("payment_wallet"), std::string::npos);

    auto original = call("GET", "/api/free", kWallet);
    gateway::core::ForwardRequest auth;
    auth.method = "GET";
    auth.target = "/v1/auth";
    auth.headers = original.headers;
    auth.headers.push_back({"X-Forwarded-Method", "GET"});
    auth.headers.push_back({"X-Forwarded-Uri", "/api/free"});
    const auto allowed = router.handle(auth);
    EXPECT_EQ(allowed.status, 200);
    EXPECT_NE(allowed.body.find("allowed"), std::string::npos);
    EXPECT_EQ(backend->calls, 0);
    bool identity_header = false;
    for (const auto& header : allowed.headers) {
        identity_header = identity_header || header.name == "X-Agent-Wallet";
    }
    EXPECT_TRUE(identity_header);

    router.addFilter(std::make_shared<DenyBeforePayment>());
    const auto denied = router.handle(call("GET", "/api/free", kWallet));
    EXPECT_EQ(denied.status, 403);
    EXPECT_EQ(backend->calls, 0);
    std::filesystem::remove(state);
}

TEST(GatewayRouterTest, QuoteNetworkAndRefundsFollowARejectedPaidRetry) {
    gateway::monitoring::Logger::initialize("off");
    auto chain = std::make_shared<gateway::test::FakeChain>();
    prime(*chain);
    auto config = makeConfig();
    const auto state = std::filesystem::temp_directory_path() / "agentgw-quote-network-state.json";
    std::filesystem::remove(state);
    auto payment = std::make_shared<gateway::core::PaymentProcessor>(chain, config, state);
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(chain);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(chain, config);
    auto backend = std::make_shared<ScriptedBackend>();
    gateway::core::GatewayRouter router(config, payment, identity, reputation, chain, backend);

    chain->optimal = gateway::core::Network::ARBITRUM;
    gateway::core::PaymentRequest issued;
    issued.endpoint_path = "/api/paid";
    issued.wallet_address = knownAgent(2).address;
    const auto quote = payment->requestPayment(issued);
    ASSERT_TRUE(quote.transaction_reference);
    ASSERT_TRUE(quote.expires_at_unix);
    EXPECT_EQ(quote.preferred_network.value_or(""), "arbitrum");

    chain->optimal = gateway::core::Network::BASE;
    gateway::blockchain::AgentRequest signed_request;
    signed_request.method = "POST";
    signed_request.path = "/api/paid";
    signed_request.wallet = knownAgent(2).address;
    signed_request.quote_reference = *quote.transaction_reference;
    signed_request.expiry_unix = *quote.expires_at_unix;
    signed_request.chain_id = gateway::blockchain::chainIdOf(gateway::core::Network::ARBITRUM);
    signed_request.verifying_contract = kTreasury;
    const auto signature = gateway::blockchain::signAgentRequest(knownAgent(2).key, signed_request);
    gateway::core::ForwardRequest paid_request;
    paid_request.method = "POST";
    paid_request.target = "/api/paid";
    paid_request.headers.push_back({"X-Agent-Signature", signature.value_or("")});
    paid_request.headers.push_back({"X-Agent-Wallet", knownAgent(2).address});
    paid_request.headers.push_back({"X-Payment-Tx", "0xpaid"});
    paid_request.headers.push_back({"X-Payment-Reference", *quote.transaction_reference});
    const auto paid = router.handle(paid_request);
    EXPECT_EQ(paid.status, 200);
    ASSERT_TRUE(chain->last_identity_network.has_value());
    ASSERT_TRUE(chain->last_reputation_network.has_value());
    ASSERT_TRUE(chain->last_payment_network.has_value());
    EXPECT_EQ(*chain->last_identity_network, gateway::core::Network::ARBITRUM);
    EXPECT_EQ(*chain->last_reputation_network, gateway::core::Network::ARBITRUM);
    EXPECT_EQ(*chain->last_payment_network, gateway::core::Network::ARBITRUM);

    gateway::core::PaymentRequest rejected;
    rejected.endpoint_path = "/api/paid";
    rejected.wallet_address = knownAgent(3).address;
    const auto rejected_quote = payment->requestPayment(rejected);
    ASSERT_TRUE(rejected_quote.transaction_reference);
    ASSERT_TRUE(rejected_quote.expires_at_unix);
    chain->identity.status = gateway::blockchain::LookupStatus::NotFound;
    chain->identity.nft.reset();
    const auto forbidden = router.handle(call("POST", "/api/paid", knownAgent(3).address, "0xidentity",
                                              *rejected_quote.transaction_reference, *rejected_quote.expires_at_unix));
    EXPECT_EQ(forbidden.status, 403);
    const auto refund = payment->findRefund("0xidentity");
    ASSERT_TRUE(refund);
    EXPECT_EQ(refund->reason, "identity_verification_failed");
    EXPECT_EQ(refund->network, gateway::core::Network::BASE);
    std::filesystem::remove(state);
}

TEST(GatewayRouterTest, AgentCardAndX402ChallengeStayPublicAndCompatible) {
    gateway::monitoring::Logger::initialize("off");
    auto chain = std::make_shared<gateway::test::FakeChain>();
    prime(*chain);
    auto config = makeConfig();
    auto payment = std::make_shared<gateway::core::PaymentProcessor>(chain, config, std::filesystem::path{});
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(chain);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(chain, config);
    auto backend = std::make_shared<ScriptedBackend>();
    gateway::core::GatewayRouter router(config, payment, identity, reputation, chain, backend);

    gateway::core::ForwardRequest card;
    card.method = "GET";
    card.target = "/.well-known/agent-card.json";
    const auto published = router.handle(card);
    EXPECT_EQ(published.status, 200);
    const auto body = nlohmann::json::parse(published.body);
    EXPECT_EQ(body.at("name").get<std::string>(), "SynapseGateway");
    EXPECT_TRUE(body.at("x402Support").get<bool>());
    EXPECT_EQ(body.at("payment_wallet").get<std::string>(), kTreasury);

    const auto unpaid = router.handle(call("GET", "/api/paid", kWallet));
    EXPECT_EQ(unpaid.status, 402);
    const auto quote = nlohmann::json::parse(unpaid.body);
    EXPECT_EQ(quote.at("protocol").get<std::string>(), "x402");
    EXPECT_EQ(quote.at("asset").get<std::string>(), "USDC");
    EXPECT_EQ(quote.at("payTo").get<std::string>(), quote.at("payment_wallet").get<std::string>());
    EXPECT_EQ(quote.at("amount").get<std::string>(), "1000");
    bool required = false;
    for (const auto& header : unpaid.headers) {
        required = required || header.name == "PAYMENT-REQUIRED";
    }
    EXPECT_TRUE(required);

    chain->transaction.status = gateway::blockchain::TxStatus::Found;
    gateway::blockchain::Transaction tx;
    tx.to_address = kTreasury;
    tx.from_address = kWallet;
    tx.value_wei = "1000";
    tx.is_finalized = true;
    chain->transaction.transaction = tx;
    auto paid = call("POST", "/api/paid", kWallet, {}, quote.at("transaction_reference").get<std::string>(),
                     quote.at("expires_at_unix").get<std::uint64_t>());
    paid.headers.erase(std::remove_if(paid.headers.begin(), paid.headers.end(),
                                      [](const gateway::core::HttpHeader& header) { return header.name == "X-Payment-Tx"; }),
                       paid.headers.end());
    paid.headers.push_back({"x-402-payment", "0xpaid402"});
    const auto accepted = router.handle(paid);
    EXPECT_EQ(accepted.status, 200) << accepted.body;
}
