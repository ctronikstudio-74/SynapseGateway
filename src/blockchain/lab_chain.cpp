#include "gateway/blockchain/lab_chain.h"

#include <cctype>
#include <string_view>
#include <utility>

namespace gateway::blockchain {
namespace {

bool isTxHash(std::string_view hash) {
    if (hash.size() != 66 || hash[0] != '0' || (hash[1] != 'x' && hash[1] != 'X')) {
        return false;
    }
    for (std::size_t index = 2; index < hash.size(); ++index) {
        if (std::isxdigit(static_cast<unsigned char>(hash[index])) == 0) {
            return false;
        }
    }
    return true;
}

}  // namespace

LabChain::LabChain(std::shared_ptr<BlockchainQuery> inner, std::shared_ptr<gateway::core::Configuration> config)
    : inner_(std::move(inner)), config_(std::move(config)) {}

void LabChain::updateConfiguration(std::shared_ptr<gateway::core::Configuration> config) {
    config_ = std::move(config);
}

std::string LabChain::usdcContract(gateway::core::Network network) const {
    if (!config_) {
        return {};
    }
    for (const auto& item : config_->networks) {
        if (item.network == network) {
            return item.usdc_contract;
        }
    }
    return config_->networks.empty() ? std::string{} : config_->networks.front().usdc_contract;
}

TxLookup LabChain::settled(const std::string& tx_hash, gateway::core::Network network, std::string_view payer) const {
    TxLookup lookup;
    if (!isTxHash(tx_hash)) {
        lookup.status = TxStatus::NotFound;
        return lookup;
    }
    Transaction tx;
    tx.hash = tx_hash;
    tx.from_address = std::string(payer);
    tx.to_address = paymentWallet();
    tx.token_contract = usdcContract(network);
    tx.value_wei = "1000000000000";
    tx.block_number = 1;
    tx.is_finalized = true;
    tx.execution_succeeded = true;
    lookup.status = TxStatus::Found;
    lookup.transaction = std::move(tx);
    return lookup;
}

TxLookup LabChain::getTransaction(const std::string& tx_hash, gateway::core::Network network) {
    return settled(tx_hash, network, "");
}

TxLookup LabChain::getPaymentTransfer(const std::string& tx_hash, gateway::core::Network network, std::string_view payer) {
    return settled(tx_hash, network, payer);
}

IdentityLookup LabChain::getIdentityNFT(const std::string& wallet_address, gateway::core::Network, std::string_view) {
    IdentityLookup lookup;
    IdentityNFT nft;
    nft.token_id = "1";
    nft.owner_address = wallet_address;
    nft.identity_type = "lab-agent";
    nft.registration_timestamp = 1;
    lookup.status = LookupStatus::Found;
    lookup.nft = std::move(nft);
    return lookup;
}

ReputationLookup LabChain::getReputationData(const std::string& wallet_address, gateway::core::Network, std::string_view) {
    ReputationLookup lookup;
    ReputationData data;
    data.wallet_address = wallet_address;
    data.success_rate = 1.0;
    data.avg_response_time_ms = 10.0;
    data.feedback_score = 1.0;
    data.total_requests = 10;
    lookup.status = LookupStatus::Found;
    lookup.reputation = std::move(data);
    return lookup;
}

ProofResult LabChain::verifyProofOfWork(const std::string&,
                                        gateway::core::ProofType,
                                        gateway::core::Network,
                                        const std::string&,
                                        std::uint64_t,
                                        std::uint64_t) {
    ProofResult result;
    result.valid = true;
    result.detail = "lab proof accepted";
    return result;
}

double LabChain::getGasFeeEstimate(gateway::core::Network) const {
    return 0.01;
}

bool LabChain::isNetworkHealthy(gateway::core::Network) const {
    return true;
}

bool LabChain::supportsNetwork(gateway::core::Network network) const {
    return inner_ ? inner_->supportsNetwork(network) : true;
}

std::optional<gateway::core::Network> LabChain::selectOptimalNetwork() const {
    if (inner_) {
        if (const auto selected = inner_->selectOptimalNetwork()) {
            return selected;
        }
    }
    return gateway::core::Network::BASE;
}

std::string LabChain::paymentWallet() const {
    return inner_ ? inner_->paymentWallet() : std::string{};
}

void LabChain::closeConnections() {
    if (inner_) {
        inner_->closeConnections();
    }
}

bool LabChain::isValidContractSignature(const std::string& wallet,
                                        const std::string& digest_hex,
                                        const std::string& signature_hex,
                                        gateway::core::Network network) {
    return inner_ && inner_->isValidContractSignature(wallet, digest_hex, signature_hex, network);
}

Broadcast LabChain::submitErc20Transfer(gateway::core::Network, std::string_view, std::string_view, std::string_view) {
    Broadcast broadcast;
    broadcast.status = Broadcast::Status::NotConfigured;
    broadcast.detail = "lab refunds settle locally";
    return broadcast;
}

}  // namespace gateway::blockchain
