#pragma once

#include "gateway/blockchain/blockchain_query.h"
#include "gateway/core/Configuration.h"

#include <memory>
#include <string>

namespace gateway::blockchain {

/**
 * @brief Local identity, reputation, and payment answers for lab.enabled.
 *
 * The inner query still supplies the collection wallet and network list.
 * Lookups do not call a registry. Any 0x-prefixed 32-byte hash settles as a
 * finalized USDC transfer from the paying wallet.
 */
class LabChain final : public BlockchainQuery {
public:
    LabChain(std::shared_ptr<BlockchainQuery> inner, std::shared_ptr<gateway::core::Configuration> config);

    [[nodiscard]] std::shared_ptr<BlockchainQuery> inner() const { return inner_; }
    void updateConfiguration(std::shared_ptr<gateway::core::Configuration> config);

    TxLookup getTransaction(const std::string& tx_hash, gateway::core::Network network) override;
    TxLookup getPaymentTransfer(const std::string& tx_hash,
                                gateway::core::Network network,
                                std::string_view payer) override;
    IdentityLookup getIdentityNFT(const std::string& wallet_address,
                                  gateway::core::Network network,
                                  std::string_view agent_id = {}) override;
    ReputationLookup getReputationData(const std::string& wallet_address,
                                       gateway::core::Network network,
                                       std::string_view agent_id = {}) override;
    ProofResult verifyProofOfWork(const std::string& wallet_address,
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
    Broadcast submitErc20Transfer(gateway::core::Network network,
                                  std::string_view token,
                                  std::string_view recipient,
                                  std::string_view value_units) override;

private:
    [[nodiscard]] TxLookup settled(const std::string& tx_hash,
                                   gateway::core::Network network,
                                   std::string_view payer) const;
    [[nodiscard]] std::string usdcContract(gateway::core::Network network) const;

    std::shared_ptr<BlockchainQuery> inner_;
    std::shared_ptr<gateway::core::Configuration> config_;
};

}  // namespace gateway::blockchain
