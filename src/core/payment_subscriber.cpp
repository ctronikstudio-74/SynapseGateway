#include "gateway/core/payment_subscriber.h"

#include "gateway/blockchain/hex.h"
#include "gateway/monitoring/MetricsCollector.h"

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <nlohmann/json.hpp>
#include <openssl/ssl.h>

#include <cctype>
#include <chrono>
#include <thread>
#include <utility>

namespace gateway::core {
namespace {

std::string cacheKey(std::string_view hash) {
    std::string key(hash);
    for (char& character : key) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return key;
}

std::string websocketUrl(std::string rpc_url) {
    if (rpc_url.rfind("https://", 0) == 0) {
        rpc_url.replace(0, 5, "wss");
    } else if (rpc_url.rfind("http://", 0) == 0) {
        rpc_url.replace(0, 4, "ws");
    }
    return rpc_url;
}

}  // namespace

CachingChain::CachingChain(std::shared_ptr<gateway::blockchain::BlockchainQuery> inner) : inner_(std::move(inner)) {}

void CachingChain::remember(const std::string& tx_hash, gateway::blockchain::TxLookup lookup) {
    std::lock_guard lock(mutex_);
    cache_[cacheKey(tx_hash)] = std::move(lookup);
}

gateway::blockchain::TxLookup CachingChain::getTransaction(const std::string& tx_hash, gateway::core::Network network) {
    {
        std::lock_guard lock(mutex_);
        const auto found = cache_.find(cacheKey(tx_hash));
        if (found != cache_.end()) {
            return found->second;
        }
    }
    return inner_->getTransaction(tx_hash, network);
}

gateway::blockchain::TxLookup CachingChain::getPaymentTransfer(const std::string& tx_hash,
                                                              gateway::core::Network network,
                                                              std::string_view payer) {
    {
        std::lock_guard lock(mutex_);
        const auto found = cache_.find(cacheKey(tx_hash));
        if (found != cache_.end()) {
            return found->second;
        }
    }
    auto lookup = inner_->getPaymentTransfer(tx_hash, network, payer);
    if (lookup.status == gateway::blockchain::TxStatus::Found && lookup.transaction && lookup.transaction->is_finalized) {
        remember(tx_hash, lookup);
    }
    return lookup;
}

gateway::blockchain::IdentityLookup CachingChain::getIdentityNFT(const std::string& wallet_address,
                                                                gateway::core::Network network,
                                                                std::string_view agent_id) {
    return inner_->getIdentityNFT(wallet_address, network, agent_id);
}

gateway::blockchain::ReputationLookup CachingChain::getReputationData(const std::string& wallet_address,
                                                                     gateway::core::Network network,
                                                                     std::string_view agent_id) {
    return inner_->getReputationData(wallet_address, network, agent_id);
}

gateway::blockchain::ProofResult CachingChain::verifyProofOfWork(const std::string& wallet_address,
                                                                gateway::core::ProofType proof_type,
                                                                gateway::core::Network network,
                                                                const std::string& proof_hex,
                                                                std::uint64_t min_stake,
                                                                std::uint64_t now_unix) {
    return inner_->verifyProofOfWork(wallet_address, proof_type, network, proof_hex, min_stake, now_unix);
}

double CachingChain::getGasFeeEstimate(gateway::core::Network network) const {
    return inner_->getGasFeeEstimate(network);
}

bool CachingChain::isNetworkHealthy(gateway::core::Network network) const {
    return inner_->isNetworkHealthy(network);
}

bool CachingChain::supportsNetwork(gateway::core::Network network) const {
    return inner_->supportsNetwork(network);
}

std::optional<gateway::core::Network> CachingChain::selectOptimalNetwork() const {
    return inner_->selectOptimalNetwork();
}

std::string CachingChain::paymentWallet() const {
    return inner_->paymentWallet();
}

void CachingChain::closeConnections() {
    inner_->closeConnections();
}

bool CachingChain::isValidContractSignature(const std::string& wallet,
                                            const std::string& digest_hex,
                                            const std::string& signature_hex,
                                            gateway::core::Network network) {
    return inner_->isValidContractSignature(wallet, digest_hex, signature_hex, network);
}

gateway::blockchain::Broadcast CachingChain::submitTransferAuthorization(
    gateway::core::Network network, const gateway::blockchain::TransferAuthorization& authorization) {
    return inner_->submitTransferAuthorization(network, authorization);
}

gateway::blockchain::Broadcast CachingChain::submitErc20Transfer(gateway::core::Network network,
                                                                std::string_view token,
                                                                std::string_view recipient,
                                                                std::string_view value_units) {
    return inner_->submitErc20Transfer(network, token, recipient, value_units);
}

PaymentSubscriber::PaymentSubscriber(std::shared_ptr<CachingChain> chain,
                                     std::shared_ptr<PaymentProcessor> payment,
                                     std::shared_ptr<Configuration> config,
                                     std::shared_ptr<gateway::blockchain::RpcClient> rpc)
    : chain_(std::move(chain))
    , payment_(std::move(payment))
    , config_(std::move(config))
    , rpc_(std::move(rpc)) {}

PaymentSubscriber::~PaymentSubscriber() {
    stop();
}

void PaymentSubscriber::start() {
    if (thread_.joinable()) {
        return;
    }
    stop_.store(false);
    thread_ = std::thread([this] { run(); });
}

void PaymentSubscriber::stop() {
    stop_.store(true);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void PaymentSubscriber::updateConfiguration(std::shared_ptr<Configuration> config) {
    config_ = std::move(config);
}

bool PaymentSubscriber::trySubscribe(const std::string& rpc_url) {
    const std::string url = websocketUrl(rpc_url);
    try {
        namespace beast = boost::beast;
        namespace net = boost::asio;
        using tcp = net::ip::tcp;
        const auto scheme_end = url.find("://");
        if (scheme_end == std::string::npos) {
            return false;
        }
        const std::string scheme = url.substr(0, scheme_end);
        std::string rest = url.substr(scheme_end + 3);
        const auto slash = rest.find('/');
        std::string host_port = slash == std::string::npos ? rest : rest.substr(0, slash);
        const std::string target = slash == std::string::npos ? "/" : rest.substr(slash);
        std::string host = host_port;
        std::string port = scheme == "wss" ? "443" : "80";
        const auto colon = host_port.rfind(':');
        if (colon != std::string::npos) {
            host = host_port.substr(0, colon);
            port = host_port.substr(colon + 1);
        }
        net::io_context ioc;
        tcp::resolver resolver(ioc);
        const auto endpoints = resolver.resolve(host, port);
        const std::string payload =
            nlohmann::json{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "eth_subscribe"}, {"params", {"newHeads"}}}.dump();
        auto read_once = [&](auto& ws) {
            ws.set_option(beast::websocket::stream_base::timeout::suggested(beast::role_type::client));
            ws.handshake(host, target);
            ws.write(net::buffer(payload));
            beast::flat_buffer buffer;
            ws.read(buffer);
            const auto parsed = nlohmann::json::parse(beast::buffers_to_string(buffer.data()), nullptr, false);
            return parsed.is_object() && parsed.contains("result");
        };
        if (scheme == "wss") {
            net::ssl::context ssl_context{net::ssl::context::tls_client};
            ssl_context.set_default_verify_paths();
            beast::websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws(ioc, ssl_context);
            if (!SSL_set_tlsext_host_name(ws.next_layer().native_handle(), host.c_str())) {
                return false;
            }
            beast::get_lowest_layer(ws).expires_after(std::chrono::seconds(3));
            beast::get_lowest_layer(ws).connect(endpoints);
            ws.next_layer().handshake(net::ssl::stream_base::client);
            return read_once(ws);
        }
        beast::websocket::stream<beast::tcp_stream> ws(ioc);
        beast::get_lowest_layer(ws).expires_after(std::chrono::seconds(3));
        beast::get_lowest_layer(ws).connect(endpoints);
        return read_once(ws);
    } catch (const std::exception&) {
        return false;
    }
}

void PaymentSubscriber::refreshPending() {
    if (!payment_ || !chain_) {
        return;
    }
    for (const PendingVerification& pending : payment_->pendingVerifications()) {
        if (pending.tx_hash.empty() || pending.status == "verified") {
            continue;
        }
        Network network = Network::BASE;
        if (const auto quote_network = chain_->selectOptimalNetwork()) {
            network = *quote_network;
        }
        const auto lookup = chain_->inner()->getPaymentTransfer(pending.tx_hash, network, pending.wallet_address);
        if (lookup.status == gateway::blockchain::TxStatus::Found) {
            chain_->remember(pending.tx_hash, lookup);
        }
    }
}

void PaymentSubscriber::run() {
    while (!stop_.load()) {
        const auto config = config_;
        const bool enabled = config && config->subscriptions.enabled;
        if (enabled && config) {
            bool any = false;
            for (const auto& network : config->networks) {
                if (network.enabled && trySubscribe(network.rpc_url)) {
                    any = true;
                }
            }
            subscribed_.store(any);
            if (!any && !logged_fallback_) {
                gateway::monitoring::Logger::debug("eth_subscribe unavailable; polling payment receipts");
                logged_fallback_ = true;
            }
        }
        if (enabled) {
            refreshPending();
        }
        for (int step = 0; step < 10 && !stop_.load(); ++step) {
            std::this_thread::sleep_for(std::chrono::milliseconds{200});
        }
    }
}

}  // namespace gateway::core
