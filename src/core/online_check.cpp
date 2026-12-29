#include "gateway/core/online_check.h"

#include "gateway/blockchain/rpc_client.h"
#include "gateway/core/backend_client.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <sstream>

namespace gateway::core {

std::string onlineCheckReport(const Configuration& config, bool& ok) {
    ok = true;
    std::ostringstream out;
    auto rpc = std::make_shared<gateway::blockchain::HttpRpcClient>();
    BackendConnectionPool backend;
    for (const BlockchainNetworkConfig& network : config.networks) {
        if (!network.enabled) {
            continue;
        }
        const std::string name = NetworkToString(network.network);
        try {
            const auto block = rpc->call(network.rpc_url, "eth_blockNumber", nlohmann::json::array());
            out << "rpc " << name << " ok " << block.dump() << '\n';
        } catch (const std::exception& error) {
            ok = false;
            out << "rpc " << name << " failed " << error.what() << '\n';
        }
        if (!config.lab.enabled) {
            try {
                rpc->call(network.rpc_url, "eth_chainId", nlohmann::json::array());
                out << "registry " << name << " reachable via RPC\n";
            } catch (const std::exception& error) {
                ok = false;
                out << "registry " << name << " failed " << error.what() << '\n';
            }
        } else {
            out << "lab mode skips live identity registries\n";
        }
    }
    auto probe = [&](const std::string& url) {
        ForwardRequest request;
        request.method = "GET";
        request.target = "/";
        const ForwardResult result = backend.forward(url, request, std::chrono::seconds{2}, std::chrono::seconds{3});
        if (result.kind == ForwardResult::Kind::Ok) {
            out << "backend " << url << " status " << result.status << '\n';
        } else {
            ok = false;
            out << "backend " << url << " unreachable\n";
        }
    };
    for (const EndpointConfig& endpoint : config.endpoints) {
        for (const std::string& url : endpointBackends(endpoint)) {
            probe(url);
        }
    }
    for (const std::string& url : endpointBackends(config.default_endpoint)) {
        probe(url);
    }
    rpc->close();
    return out.str();
}

}  // namespace gateway::core
