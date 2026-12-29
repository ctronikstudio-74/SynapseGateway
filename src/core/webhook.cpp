#include "gateway/core/webhook.h"

#include "gateway/monitoring/MetricsCollector.h"

#include <nlohmann/json.hpp>
#include <openssl/hmac.h>

#include <chrono>
#include <iomanip>
#include <sstream>
#include <utility>

namespace gateway::core {
namespace {

std::string hmacSha256(const std::string& secret, const std::string& body) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    HMAC(EVP_sha256(), secret.data(), static_cast<int>(secret.size()),
         reinterpret_cast<const unsigned char*>(body.data()), body.size(), digest, &length);
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (unsigned int index = 0; index < length; ++index) {
        out << std::setw(2) << static_cast<int>(digest[index]);
    }
    return out.str();
}

}  // namespace

WebhookDispatcher::WebhookDispatcher(std::shared_ptr<BackendClient> backend, std::shared_ptr<Configuration> config)
    : backend_(std::move(backend)), config_(std::move(config)) {}

void WebhookDispatcher::updateConfiguration(std::shared_ptr<Configuration> config) {
    config_ = std::move(config);
}

void WebhookDispatcher::emit(const std::string& event, const std::string& tx_hash, const std::string& wallet,
                             double amount_usdc, const std::string& detail) {
    if (!backend_ || !config_ || config_->webhooks.url.empty()) {
        return;
    }
    nlohmann::json payload = {{"event", event},
                              {"tx_hash", tx_hash},
                              {"wallet", wallet},
                              {"amount_usdc", amount_usdc},
                              {"detail", detail}};
    ForwardRequest request;
    request.method = "POST";
    request.target = "/";
    request.body = payload.dump();
    request.headers.push_back(HttpHeader{"Content-Type", "application/json"});
    if (!config_->webhooks.secret.empty()) {
        request.headers.push_back(HttpHeader{"X-Synapse-Signature", hmacSha256(config_->webhooks.secret, request.body)});
    }
    try {
        const ForwardResult result =
            backend_->forward(config_->webhooks.url, request, std::chrono::seconds{2}, std::chrono::seconds{5});
        if (result.kind != ForwardResult::Kind::Ok || result.status >= 400) {
            gateway::monitoring::Logger::warn("webhook delivery failed for " + event);
        }
    } catch (const std::exception&) {
        gateway::monitoring::Logger::warn("webhook delivery failed for " + event);
    }
}

}  // namespace gateway::core
