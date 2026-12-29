#pragma once

#include "gateway/blockchain/blockchain_query.h"
#include "gateway/core/IdentityVerifier.h"
#include "gateway/core/PaymentProcessor.h"
#include "gateway/core/ReputationChecker.h"
#include "gateway/core/admin_policy.h"
#include "gateway/core/backend_client.h"
#include "gateway/core/openapi_catalog.h"
#include "gateway/core/webhook.h"
#include "gateway/monitoring/MetricsCollector.h"
#include "gateway/core/filter_chain.h"
#include "gateway/monitoring/otlp_span.h"
#include "gateway/utils/rate_limiter.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace gateway::core {

struct GatewayResponse {
    int status = 500;
    std::string body;
    std::string content_type = "application/json";
    std::vector<HttpHeader> headers;
};

class GatewayRouter {
public:
    GatewayRouter(std::shared_ptr<Configuration> config,
                  std::shared_ptr<PaymentProcessor> payment,
                  std::shared_ptr<IdentityVerifier> identity,
                  std::shared_ptr<ReputationChecker> reputation,
                  std::shared_ptr<gateway::blockchain::BlockchainQuery> blockchain,
                  std::shared_ptr<BackendClient> backend,
                  std::shared_ptr<gateway::monitoring::MetricsCollector> metrics = nullptr);

    [[nodiscard]] GatewayResponse handle(const ForwardRequest& request);

    void applyConfiguration(std::shared_ptr<Configuration> config);
    void addFilter(std::shared_ptr<GatewayFilter> filter);
    void setSpanExporter(std::shared_ptr<gateway::monitoring::SpanExporter> exporter);
    void setWebhook(std::shared_ptr<WebhookDispatcher> webhook);
    void setAdminStore(std::filesystem::path path);
    void shutdown(std::chrono::seconds drain_timeout);
    void setTimeSource(std::function<std::chrono::steady_clock::time_point()> clock);

    [[nodiscard]] std::uint64_t inFlight() const;
    [[nodiscard]] bool isAccepting() const;

private:
    [[nodiscard]] std::shared_ptr<Configuration> configuration() const;
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;
    [[nodiscard]] GatewayResponse json(int status, std::string body) const;

    std::shared_ptr<Configuration> config_;
    std::shared_ptr<PaymentProcessor> payment_;
    std::shared_ptr<IdentityVerifier> identity_;
    std::shared_ptr<ReputationChecker> reputation_;
    std::shared_ptr<gateway::blockchain::BlockchainQuery> blockchain_;
    std::shared_ptr<BackendClient> backend_;
    std::shared_ptr<gateway::monitoring::MetricsCollector> metrics_;
    FilterChain filters_;
    std::shared_ptr<gateway::monitoring::SpanExporter> span_exporter_;
    std::shared_ptr<WebhookDispatcher> webhook_;
    std::filesystem::path admin_store_;
    OpenApiCatalog openapi_catalog_;
    gateway::utils::RateLimiter rate_limiter_;
    mutable std::mutex config_mutex_;
    std::function<std::chrono::steady_clock::time_point()> clock_;
    std::chrono::system_clock::time_point started_at_{std::chrono::system_clock::now()};
    std::atomic<bool> accepting_{true};
    std::atomic<std::uint64_t> in_flight_{0};
    std::atomic<std::uint64_t> request_ids_{0};
};

}  // namespace gateway::core
