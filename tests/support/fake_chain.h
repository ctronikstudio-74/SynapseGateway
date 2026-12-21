#pragma once

#include "gateway/blockchain/blockchain_query.h"

#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace gateway::test {

class FakeChain final : public gateway::blockchain::BlockchainQuery {
public:
    std::string wallet = "0x1111111111111111111111111111111111111111";
    bool supported = true;
    bool healthy = true;
    double gas_fee = 1.0;
    std::optional<gateway::core::Network> optimal = gateway::core::Network::BASE;
    gateway::blockchain::TxLookup transaction{};
    gateway::blockchain::IdentityLookup identity{};
    gateway::blockchain::ReputationLookup reputation{};
    gateway::blockchain::ProofResult proof{};
    int transaction_queries = 0;
    int identity_queries = 0;
    int reputation_queries = 0;
    std::optional<gateway::core::Network> last_identity_network;
    std::optional<gateway::core::Network> last_reputation_network;
    std::optional<gateway::core::Network> last_payment_network;
    std::string last_agent_id;
    mutable std::mutex mutex_;

    gateway::blockchain::TxLookup getTransaction(const std::string&, gateway::core::Network network) override {
        std::lock_guard lock(mutex_);
        ++transaction_queries;
        last_payment_network = network;
        return transaction;
    }

    gateway::blockchain::TxLookup getPaymentTransfer(const std::string& tx_hash,
                                                    gateway::core::Network network,
                                                    std::string_view payer) override {
        (void)tx_hash;
        (void)payer;
        std::lock_guard lock(mutex_);
        ++transaction_queries;
        last_payment_network = network;
        return transaction;
    }

    gateway::blockchain::IdentityLookup getIdentityNFT(const std::string&,
                                                      gateway::core::Network network,
                                                      std::string_view agent_id = {}) override {
        std::lock_guard lock(mutex_);
        ++identity_queries;
        last_identity_network = network;
        last_agent_id = std::string(agent_id);
        return identity;
    }

    gateway::blockchain::ReputationLookup getReputationData(const std::string&,
                                                           gateway::core::Network network,
                                                           std::string_view agent_id = {}) override {
        std::lock_guard lock(mutex_);
        ++reputation_queries;
        last_reputation_network = network;
        last_agent_id = std::string(agent_id);
        return reputation;
    }

    gateway::blockchain::ProofResult verifyProofOfWork(const std::string&,
                                                       gateway::core::ProofType,
                                                       gateway::core::Network,
                                                       const std::string&,
                                                       std::uint64_t,
                                                       std::uint64_t) override {
        return proof;
    }

    double getGasFeeEstimate(gateway::core::Network) const override { return gas_fee; }
    bool isNetworkHealthy(gateway::core::Network) const override { return healthy; }
    bool supportsNetwork(gateway::core::Network) const override { return supported; }
    std::optional<gateway::core::Network> selectOptimalNetwork() const override { return optimal; }
    std::string paymentWallet() const override { return wallet; }

    gateway::blockchain::Broadcast authorization_broadcast{};
    gateway::blockchain::Broadcast transfer_broadcast{};
    gateway::blockchain::TxLookup token_transfer{};
    bool script_token_transfer = false;

    gateway::blockchain::Broadcast submitTransferAuthorization(
        gateway::core::Network,
        const gateway::blockchain::TransferAuthorization&) override {
        return authorization_broadcast;
    }

    gateway::blockchain::Broadcast submitErc20Transfer(gateway::core::Network,
                                                      std::string_view,
                                                      std::string_view,
                                                      std::string_view) override {
        return transfer_broadcast;
    }

    gateway::blockchain::TxLookup getTokenTransfer(const std::string&,
                                                  gateway::core::Network,
                                                  std::string_view,
                                                  std::string_view,
                                                  std::string_view) override {
        if (script_token_transfer) {
            return token_transfer;
        }
        return gateway::blockchain::BlockchainQuery::getTokenTransfer({}, {}, {}, {}, {});
    }
};

}  // namespace gateway::test
