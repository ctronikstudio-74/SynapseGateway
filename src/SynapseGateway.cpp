#include "gateway/SynapseGateway.h"

#include "gateway/blockchain/BlockchainConnector.h"
#include "gateway/blockchain/network_monitor.h"
#include "gateway/blockchain/rpc_client.h"
#include "gateway/cli.h"
#include "gateway/core/ConfigurationManager.h"
#include "gateway/core/GatewayRouter.h"
#include "gateway/core/IdentityVerifier.h"
#include "gateway/core/PaymentProcessor.h"
#include "gateway/core/ReputationChecker.h"
#include "gateway/core/backend_client.h"
#include "gateway/http/HttpServer.h"
#include "gateway/http/health_probe.h"
#include "gateway/monitoring/MetricsCollector.h"
#include "gateway/monitoring/otlp_span.h"
#include "gateway/version.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>

namespace {

std::filesystem::path statePath() {
    return std::filesystem::path("data") / "payment-state.json";
}

int loadValidated(const std::filesystem::path& config_path, gateway::core::Configuration& configuration) {
    auto loaded = gateway::core::ConfigurationManager::loadFromFile(config_path);
    if (!loaded) {
        std::cerr << loaded.error() << "\nRun SynapseGateway --help for usage.\n";
        return 1;
    }
    gateway::core::ConfigurationManager::applyRuntimeEnvironment(loaded.value());
    const auto errors = gateway::core::ConfigurationManager::validate(loaded.value());
    if (!errors.empty()) {
        for (const auto& error : errors) {
            std::cerr << error << '\n';
        }
        return 1;
    }
    configuration = loaded.value();
    return 0;
}

int printRoutes(const std::filesystem::path& config_path) {
    gateway::core::Configuration configuration;
    if (loadValidated(config_path, configuration) != 0) {
        return 1;
    }
    std::cout << gateway::kProductName << ' ' << gateway::kVersion << " routes from " << config_path.string() << "\n\n";
    std::cout << std::left << std::setw(28) << "PATH" << std::setw(12) << "PRICE" << std::setw(10) << "TRUST"
              << "BACKEND\n";
    auto print_row = [](const gateway::core::EndpointConfig& endpoint, std::string_view label) {
        std::ostringstream price;
        price << std::fixed << std::setprecision(4) << endpoint.price_usdc;
        std::ostringstream trust;
        trust << std::fixed << std::setprecision(2) << endpoint.trust_threshold;
        std::cout << std::left << std::setw(28) << std::string(label) << std::setw(12) << price.str() << std::setw(10)
                  << trust.str() << endpoint.backend_url << '\n';
    };
    for (const auto& endpoint : configuration.endpoints) {
        print_row(endpoint, endpoint.path_pattern);
    }
    print_row(configuration.default_endpoint, "(default)");
    std::cout << "\nPublic URLs after start: /  /health  /v1/status  /v1/quote?path=/  /openapi.json  /mcp\n";
    return 0;
}

void printStartup(const gateway::core::Configuration& configuration, const std::string& wallet,
                  const std::filesystem::path& config_path) {
    const std::string host = configuration.server.listen_address == "0.0.0.0" ? "127.0.0.1"
                                                                              : configuration.server.listen_address;
    std::cout << gateway::kProductName << ' ' << gateway::kVersion << " listening\n"
              << "  config     " << config_path.string() << '\n'
              << "  proxy      http://" << host << ':' << configuration.server.listen_port << '\n'
              << "  landing    http://" << host << ':' << configuration.server.listen_port << "/\n"
              << "  health     http://" << host << ':' << configuration.server.listen_port << "/health\n"
              << "  status     http://" << host << ':' << configuration.server.listen_port << "/v1/status\n"
              << "  wallet     " << wallet << '\n';
    if (configuration.monitoring.prometheus_enabled && configuration.server.monitoring_port != 0) {
        std::cout << "  metrics    http://" << host << ':' << configuration.server.monitoring_port << "/metrics\n";
    }
    std::cout << "  stop       Ctrl+C\n"
              << "Protected paths need X-Agent-Signature and X-Agent-Wallet. Open the landing page for the route list.\n";
}

}  // namespace

int gateway::SynapseGateway::run(int argc, char** argv) {
    const CliOptions cli = parseCli(argc, argv);
    if (cli.command == CliCommand::Help) {
        std::cout << cliHelpText();
        return 0;
    }
    if (cli.command == CliCommand::Version) {
        std::cout << cliVersionText();
        return 0;
    }
    if (cli.command == CliCommand::Error) {
        std::cerr << cli.error << '\n';
        return 1;
    }
    if (cli.command == CliCommand::Healthcheck) {
        return gateway::http::probeLocalHealth(cli.health_port);
    }
    if (cli.command == CliCommand::Check) {
        bool valid = false;
        const std::string report = gateway::core::ConfigurationManager::checkFile(cli.config_path, valid);
        if (valid) {
            std::cout << report;
            return 0;
        }
        std::cerr << report << std::endl;
        return 1;
    }
    if (cli.command == CliCommand::Routes) {
        return printRoutes(cli.config_path);
    }

    gateway::core::Configuration loaded;
    if (loadValidated(cli.config_path, loaded) != 0) {
        return 1;
    }

    auto configuration = std::make_shared<gateway::core::Configuration>(loaded);
    gateway::monitoring::Logger::initialize(configuration->monitoring.log_level);

    auto rpc = std::make_shared<gateway::blockchain::HttpRpcClient>();
    auto connector = std::make_shared<gateway::blockchain::BlockchainConnector>(
        configuration->networks, configuration->payment_wallet_seed, rpc, configuration->treasury_private_key,
        configuration->erc8004_abi);
    connector->setPaymentWalletOverride(configuration->payment_wallet_override);
    connector->initialize();
    gateway::blockchain::NetworkMonitor monitor(connector, std::chrono::seconds{10}, std::chrono::seconds{60});

    auto payment = std::make_shared<gateway::core::PaymentProcessor>(connector, configuration, statePath());
    auto identity = std::make_shared<gateway::core::IdentityVerifier>(connector);
    auto reputation = std::make_shared<gateway::core::ReputationChecker>(connector, configuration);
    auto metrics = std::make_shared<gateway::monitoring::MetricsCollector>();
    if (configuration->monitoring.prometheus_enabled && configuration->server.monitoring_port != 0) {
        metrics->initialize(configuration->server.monitoring_port);
    }
    auto backend = std::make_shared<gateway::core::BackendConnectionPool>();
    gateway::core::GatewayRouter router(configuration, payment, identity, reputation, connector, backend, metrics);
    if (configuration->monitoring.opentelemetry_enabled && !configuration->monitoring.otlp_endpoint.empty()) {
        router.setSpanExporter(std::make_shared<gateway::monitoring::OtlpHttpExporter>(backend, configuration->monitoring.otlp_endpoint));
    } else if (configuration->monitoring.opentelemetry_enabled) {
        gateway::monitoring::Logger::warn("opentelemetry_enabled is set and otlp_endpoint is empty; spans stay local");
    }

    auto watcher = gateway::core::ConfigurationManager::watchForChanges(
        cli.config_path, [&](gateway::core::Configuration updated) {
            gateway::core::ConfigurationManager::applyRuntimeEnvironment(updated);
            auto next = std::make_shared<gateway::core::Configuration>(std::move(updated));
            router.applyConfiguration(std::move(next));
        });

    printStartup(*configuration, connector->paymentWallet(), cli.config_path);
    gateway::monitoring::Logger::info("SynapseGateway listening, payment wallet " + connector->paymentWallet());
    gateway::http::HttpServer server(router, configuration->server.listen_address, configuration->server.listen_port,
                                     configuration->server.thread_pool_size);
    server.run();
    return 0;
}

int main(int argc, char** argv) {
    return gateway::SynapseGateway::run(argc, argv);
}
