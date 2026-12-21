#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>
#include <memory>
#include <string>

namespace gateway::blockchain {

class RpcClient {
public:
    virtual ~RpcClient() = default;

    /**
     * @brief Execute one JSON-RPC call and return the `result` value.
     *
     * Throws std::runtime_error when the URL is invalid, the node returns an
     * error object, or the transport fails. Timeout is 5 seconds with one retry.
     */
    virtual nlohmann::json call(const std::string& rpc_url,
                                const std::string& method,
                                const nlohmann::json& params) = 0;

    virtual void close() {}
};

class HttpRpcClient final : public RpcClient {
public:
    explicit HttpRpcClient(std::size_t pool_size = 8);
    ~HttpRpcClient() override;

    HttpRpcClient(const HttpRpcClient&) = delete;
    HttpRpcClient& operator=(const HttpRpcClient&) = delete;

    nlohmann::json call(const std::string& rpc_url,
                        const std::string& method,
                        const nlohmann::json& params) override;
    void close() override;

private:
    struct Impl;
    std::size_t pool_size_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace gateway::blockchain
