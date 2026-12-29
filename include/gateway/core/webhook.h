#pragma once

#include "gateway/core/Configuration.h"
#include "gateway/core/backend_client.h"

#include <memory>
#include <string>

namespace gateway::core {

class WebhookDispatcher {
public:
    WebhookDispatcher(std::shared_ptr<BackendClient> backend, std::shared_ptr<Configuration> config);

    void updateConfiguration(std::shared_ptr<Configuration> config);
    void emit(const std::string& event, const std::string& tx_hash, const std::string& wallet, double amount_usdc,
              const std::string& detail);

private:
    std::shared_ptr<BackendClient> backend_;
    std::shared_ptr<Configuration> config_;
};

}  // namespace gateway::core
