#include "gateway/core/admin_policy.h"

#include "gateway/blockchain/hex.h"
#include "gateway/core/validation_rules.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>

namespace gateway::core {
namespace {

bool listed(const std::vector<std::string>& wallets, const std::string& wallet) {
    const std::string needle = gateway::blockchain::normalizeAddress(wallet);
    for (const std::string& item : wallets) {
        if (gateway::blockchain::normalizeAddress(item) == needle) {
            return true;
        }
    }
    return false;
}

}  // namespace

void loadAdminOverlay(Configuration& config, const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        return;
    }
    nlohmann::json body = nlohmann::json::parse(input, nullptr, false);
    if (!body.is_object()) {
        return;
    }
    if (body.contains("denylist") && body["denylist"].is_array()) {
        for (const auto& item : body["denylist"]) {
            if (item.is_string() && isValidAddress(item.get<std::string>()) &&
                !listed(config.wallet_policy.denylist, item.get<std::string>())) {
                config.wallet_policy.denylist.push_back(item.get<std::string>());
            }
        }
    }
    if (body.contains("allowlists") && body["allowlists"].is_object()) {
        for (EndpointConfig& endpoint : config.endpoints) {
            if (!body["allowlists"].contains(endpoint.path_pattern)) {
                continue;
            }
            for (const auto& item : body["allowlists"][endpoint.path_pattern]) {
                if (item.is_string() && isValidAddress(item.get<std::string>()) &&
                    !listed(endpoint.allowlist, item.get<std::string>())) {
                    endpoint.allowlist.push_back(item.get<std::string>());
                }
            }
        }
    }
}

void saveAdminOverlay(const Configuration& config, const std::filesystem::path& path) {
    nlohmann::json body;
    body["denylist"] = config.wallet_policy.denylist;
    nlohmann::json allowlists = nlohmann::json::object();
    for (const EndpointConfig& endpoint : config.endpoints) {
        if (!endpoint.allowlist.empty()) {
            allowlists[endpoint.path_pattern] = endpoint.allowlist;
        }
    }
    body["allowlists"] = std::move(allowlists);
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path);
    output << body.dump(2);
}

bool addDenylistWallet(Configuration& config, const std::string& wallet) {
    if (!isValidAddress(wallet) || listed(config.wallet_policy.denylist, wallet)) {
        return isValidAddress(wallet);
    }
    config.wallet_policy.denylist.push_back(wallet);
    return true;
}

bool removeDenylistWallet(Configuration& config, const std::string& wallet) {
    const std::string needle = gateway::blockchain::normalizeAddress(wallet);
    auto& list = config.wallet_policy.denylist;
    const auto before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const std::string& item) {
                                  return gateway::blockchain::normalizeAddress(item) == needle;
                              }),
               list.end());
    return list.size() != before;
}

bool addAllowlistWallet(Configuration& config, const std::string& path_pattern, const std::string& wallet) {
    if (!isValidAddress(wallet)) {
        return false;
    }
    for (EndpointConfig& endpoint : config.endpoints) {
        if (endpoint.path_pattern == path_pattern) {
            if (!listed(endpoint.allowlist, wallet)) {
                endpoint.allowlist.push_back(wallet);
            }
            return true;
        }
    }
    return false;
}

}  // namespace gateway::core
