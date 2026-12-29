#pragma once

#include "gateway/blockchain/blockchain_query.h"
#include "gateway/blockchain/rpc_client.h"
#include "gateway/core/Configuration.h"
#include "gateway/core/PaymentProcessor.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace gateway::core {

/**
 * @brief Caches payment lookups filled by eth_subscribe, with receipt polling as fallback.
 */
class CachingChain final : public gateway::blockchain::BlockchainQuery {
public:
    explicit CachingChain(std::shared_ptr<gateway::blockchain::BlockchainQuery> inner);

    void remember(const std::string& tx_hash, gateway::blockchain::TxLookup lookup);

    gateway::blockchain::TxLookup getTransaction(const std::string& tx_hash, gateway::core::Network network) override;
    gateway::blockchain::TxLookup getPaymentTransfer(const std::string& tx_hash,
                                                     gateway::core::Network network,
                                                     std::string_view payer) override;
    gateway::blockchain::IdentityLookup getIdentityNFT(const std::string& wallet_address,
                                                       gateway::core::Network network,
                                                       std::string_view agent_id = {}) override;
    gateway::blockchain::ReputationLookup getReputationData(const std::string& wallet_address,
                                                            gateway::core::Network network,
                                                            std::string_view agent_id = {}) override;
    gateway::blockchain::ProofResult verifyProofOfWork(const std::string& wallet_address,
                                                       gateway::core::ProofType proof_type,
                                                       gateway::core::Network network,
                                                       const std::string& proof_hex,
                                                       std::uint64_t min_stake,
                                                       std::uint64_t now_unix) override;
    double getGasFeeEstimate(gateway::core::Network network) const override;
    bool isNetworkHealthy(gateway::core::Network network) const override;
    bool supportsNetwork(gateway::core::Network network) const override;
    std::optional<gateway::core::Network> selectOptimalNetwork() const override;
    std::string paymentWallet() const override;
    void closeConnections() override;
    bool isValidContractSignature(const std::string& wallet,
                                  const std::string& digest_hex,
                                  const std::string& signature_hex,
                                  gateway::core::Network network) override;
    gateway::blockchain::Broadcast submitTransferAuthorization(
        gateway::core::Network network, const gateway::blockchain::TransferAuthorization& authorization) override;
    gateway::blockchain::Broadcast submitErc20Transfer(gateway::core::Network network,
                                                      std::string_view token,
                                                      std::string_view recipient,
                                                      std::string_view value_units) override;

    [[nodiscard]] std::shared_ptr<gateway::blockchain::BlockchainQuery> inner() const { return inner_; }

private:
    std::shared_ptr<gateway::blockchain::BlockchainQuery> inner_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, gateway::blockchain::TxLookup> cache_;
};

class PaymentSubscriber {
public:
    PaymentSubscriber(std::shared_ptr<CachingChain> chain,
                      std::shared_ptr<PaymentProcessor> payment,
                      std::shared_ptr<Configuration> config,
                      std::shared_ptr<gateway::blockchain::RpcClient> rpc);
    ~PaymentSubscriber();

    PaymentSubscriber(const PaymentSubscriber&) = delete;
    PaymentSubscriber& operator=(const PaymentSubscriber&) = delete;

    void start();
    void stop();
    void updateConfiguration(std::shared_ptr<Configuration> config);
    [[nodiscard]] bool usingSubscribe() const { return subscribed_.load(); }

private:
    void run();
    bool trySubscribe(const std::string& rpc_url);
    void refreshPending();

    std::shared_ptr<CachingChain> chain_;
    std::shared_ptr<PaymentProcessor> payment_;
    std::shared_ptr<Configuration> config_;
    std::shared_ptr<gateway::blockchain::RpcClient> rpc_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> subscribed_{false};
    bool logged_fallback_ = false;
    std::thread thread_;
};

}  // namespace gateway::core
