#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace gateway::core {

/**
 * @brief Blockchain network identifiers for multi-chain support
 * 
 * Represents supported blockchain networks for payment processing and
 * smart contract interaction.
 */
enum class Network {
    ETHEREUM_MAINNET,
    BASE,
    ARBITRUM,
    POLYGON,
    BNB_CHAIN
};

/**
 * @brief Proof-of-work validation types for agent authorization
 * 
 * Different types of cryptographic proofs that can be required for
 * endpoint access.
 */
enum class ProofType {
    NONE,           // No proof required
    ZK_ML,          // Zero-knowledge machine learning proof
    TEE_ATTESTATION, // Trusted Execution Environment attestation
    STAKING         // Minimum stake requirement
};

/**
 * @brief Configuration for individual API endpoints
 * 
 * Defines payment pricing, trust requirements, backend routing, and
 * rate limiting for each protected endpoint.
 * 
 * Requirements: 8.1-8.7
 */
struct EndpointConfig {
    std::string path_pattern;           ///< Regex pattern for endpoint matching (e.g., "/api/v1/.*")
    double price_usdc;                  ///< Price per request in USDC (decimal precision)
    double gas_budget_usdc = 0.0;       ///< When this exceeds price_usdc, calls debit prepaid credit instead
    double trust_threshold;             ///< Minimum reputation score (0.0 - 1.0) for authorization
    std::vector<ProofType> required_proofs; ///< Required proof-of-work types (combinations allowed)
    std::vector<std::string> allowlist; ///< Empty accepts every wallet; otherwise the wallet must be listed
    std::string backend_url;            ///< Target backend API URL
    std::vector<std::string> backend_urls; ///< Optional failover URLs, tried after backend_url
    std::chrono::seconds backend_timeout{5}; ///< Backend connection timeout
    uint32_t rate_limit_per_minute;     ///< Maximum requests per minute per wallet address
    bool new_agents_allowed;            ///< Allow agents without reputation data

    /**
     * @brief Equality comparison for configuration validation
     */
    bool operator==(const EndpointConfig& other) const = default;
};

/**
 * @brief Blockchain network connection configuration
 * 
 * Defines RPC endpoints and smart contract addresses for each
 * supported blockchain network.
 * 
 * Requirements: 3.1, 3.3, 14.4
 */
/**
 * @brief Extra stablecoin accepted at the same numeric price as USDC.
 *
 * USDC stays the default settlement token. These contracts are accepted on
 * hash payments and credit deposits. Refunds and EIP-3009 collection stay on USDC.
 */
struct StablecoinConfig {
    std::string symbol;
    std::string contract;
    uint32_t decimals = 6;

    bool operator==(const StablecoinConfig& other) const = default;
};

struct BlockchainNetworkConfig {
    Network network;                    ///< Network identifier
    std::string rpc_url;                ///< JSON-RPC endpoint URL (HTTP or WebSocket)
    std::string identity_registry;      ///< ERC-721 identity registry contract address
    std::string reputation_registry;    ///< Reputation registry contract address
    std::string validation_registry;    ///< Validation registry contract address (zkML, TEE, staking)
    std::string usdc_contract;          ///< ERC-20 USDC contract; only its Transfer logs settle a payment
    uint32_t usdc_decimals = 6;         ///< Base-unit decimals of that USDC contract
    std::string usdc_eip712_name = "USD Coin"; ///< EIP-3009 domain name
    std::string usdc_eip712_version = "2";     ///< EIP-3009 domain version
    std::vector<StablecoinConfig> stablecoins; ///< Additional accepted tokens, each with its own decimals
    uint64_t gas_limit;                 ///< Maximum gas limit for transactions
    bool enabled;                       ///< Network availability flag

    /**
     * @brief Equality comparison for configuration validation
     */
    bool operator==(const BlockchainNetworkConfig& other) const = default;
};

/**
 * @brief Server configuration settings
 */
struct ServerConfig {
    std::string listen_address;         ///< HTTP server bind address (e.g., "0.0.0.0")
    uint16_t listen_port;               ///< HTTP server port (default: 8080)
    uint16_t monitoring_port;           ///< Prometheus metrics port (default: 9090)
    uint32_t thread_pool_size;          ///< Number of worker threads for request handling
    std::string tls_cert;               ///< PEM certificate. Empty keeps plain HTTP
    std::string tls_key;                ///< PEM private key for tls_cert
    uint32_t max_header_bytes = 16384;  ///< Combined request header size limit
    uint32_t max_body_bytes = 1048576;  ///< Request body size limit

    /**
     * @brief Equality comparison for configuration validation
     */
    bool operator==(const ServerConfig& other) const = default;
};

/**
 * @brief Cache configuration settings
 */
struct CacheConfig {
    size_t max_size_mb;                 ///< Maximum cache size in megabytes
    std::chrono::seconds default_ttl{300}; ///< Default time-to-live for cached entries

    /**
     * @brief Equality comparison for configuration validation
     */
    bool operator==(const CacheConfig& other) const = default;
};

/**
 * @brief Wallet admission rules reloaded with the TOML file.
 */
struct WalletPolicy {
    std::vector<std::string> denylist;          ///< Wallets rejected before payment, refunds, and credits
    uint64_t minimum_nft_age_seconds = 0;       ///< Zero disables the age check

    bool operator==(const WalletPolicy& other) const = default;
};

struct SecurityConfig {
    uint32_t bloom_filter_size_mb;      ///< Bloom filter size for replay attack prevention
    std::chrono::hours bloom_filter_retention{720}; ///< Transaction hash retention period (30 days)

    /**
     * @brief Equality comparison for configuration validation
     */
    bool operator==(const SecurityConfig& other) const = default;
};

/**
 * @brief Monitoring and observability configuration
 */
struct MonitoringConfig {
    bool prometheus_enabled;            ///< Enable Prometheus metrics exposition
    bool opentelemetry_enabled = false; ///< Export one OTLP HTTP span per request when an endpoint is set
    std::string otlp_endpoint;          ///< OTLP HTTP JSON endpoint. Empty keeps tracing off
    std::string log_level;              ///< Logging level: "trace", "debug", "info", "warn", "error"
    bool resource_warnings = true;      ///< Log when CPU or memory crosses 80 percent

    bool operator==(const MonitoringConfig& other) const = default;
};

struct LabConfig {
    bool enabled = false;               ///< Local identity, reputation, and payment without a live registry

    bool operator==(const LabConfig& other) const = default;
};

struct AdminConfig {
    std::string token;                  ///< Empty disables the admin API

    bool operator==(const AdminConfig& other) const = default;
};

struct WebhookConfig {
    std::string url;                    ///< Empty disables payment webhooks
    std::string secret;                 ///< Optional HMAC-SHA256 secret sent as X-Synapse-Signature

    bool operator==(const WebhookConfig& other) const = default;
};

struct OpenApiConfig {
    std::string backend_document;       ///< OpenAPI URL or file used for MCP tools and endpoint import
    double default_price_usdc = 0.0;    ///< Price applied to imported operations
    double default_trust_threshold = 0.0;

    bool operator==(const OpenApiConfig& other) const = default;
};

struct SubscriptionConfig {
    bool enabled = true;                ///< Prefer eth_subscribe, fall back to receipt polling

    bool operator==(const SubscriptionConfig& other) const = default;
};

/**
 * @brief Complete SynapseGateway configuration
 * 
 * Aggregates all configuration sections for the gateway system.
 * Supports loading from TOML files and hot-reload during runtime.
 * 
 * Requirements: 8.1-8.8, 14.1-14.5
 */
struct Configuration {
    // Server configuration
    ServerConfig server;

    // Blockchain configuration
    std::vector<BlockchainNetworkConfig> networks;
    std::string payment_wallet_seed;    ///< Seed for deterministic wallet generation (CREATE2)
    std::string treasury_private_key;   ///< Hot key that pays gas and sends refunds. It is not the CREATE2 seed.
    std::string payment_wallet_override; ///< When set, collection address used instead of CREATE2
    std::string erc8004_abi = "mock";   ///< "mock" keeps the lab ABI; "standard" uses ERC-721 and getSummary
    WalletPolicy wallet_policy;

    // Endpoint configuration
    std::vector<EndpointConfig> endpoints;
    EndpointConfig default_endpoint;    ///< Fallback configuration for undefined endpoints

    // Cache configuration
    CacheConfig cache;

    // Security configuration
    SecurityConfig security;

    // Monitoring configuration
    MonitoringConfig monitoring;
    LabConfig lab;
    AdminConfig admin;
    WebhookConfig webhooks;
    OpenApiConfig openapi;
    SubscriptionConfig subscriptions;

    /**
     * @brief Equality comparison for round-trip testing (Requirement 14.7)
     */
    bool operator==(const Configuration& other) const = default;
};

[[nodiscard]] std::vector<std::string> endpointBackends(const EndpointConfig& endpoint);

// Utility functions for enum conversion

/**
 * @brief Convert string to Network enum
 * @param str Network name string (case-insensitive)
 * @return Network enum value
 * @throws std::invalid_argument if string is not a valid network name
 */
Network NetworkFromString(const std::string& str);

/**
 * @brief Convert Network enum to string
 * @param network Network enum value
 * @return Network name string
 */
std::string NetworkToString(Network network);

/**
 * @brief Convert string to ProofType enum
 * @param str Proof type string (case-insensitive)
 * @return ProofType enum value
 * @throws std::invalid_argument if string is not a valid proof type
 */
ProofType ProofTypeFromString(const std::string& str);

/**
 * @brief Convert ProofType enum to string
 * @param proof_type ProofType enum value
 * @return Proof type string
 */
std::string ProofTypeToString(ProofType proof_type);

} // namespace gateway::core
